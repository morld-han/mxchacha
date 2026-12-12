#include "console.h"
#include "password.h"
#include "win32.h"

#include <algorithm>
#include <atomic>
#include <cwchar>
#include <iostream>

namespace mxchacha {

namespace {

class ConsoleInputMode {
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    DWORD old_mode_ = 0;
    bool changed_ = false;

public:
    explicit ConsoleInputMode(HANDLE handle) : handle_(handle) {
        if (!GetConsoleMode(handle_, &old_mode_))
            throw std::runtime_error(
                win32_error("Password input requires an interactive console",
                            GetLastError()));

        // Character-at-a-time mode: no line editing and no echo. Cooked line
        // input caps the password at the console buffer size (silently
        // truncating it) and may record the line in the console's command
        // history. ENABLE_PROCESSED_INPUT stays enabled, so Ctrl+C still
        // raises CTRL_C_EVENT instead of becoming password input.
        const DWORD new_mode =
            old_mode_ & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT);
        if (!SetConsoleMode(handle_, new_mode)) {
            throw std::runtime_error(
                win32_error("Cannot switch the console to password mode",
                            GetLastError()));
        }
        changed_ = true;

        g_saved_console.store(handle_);
        g_saved_mode.store(old_mode_);
        g_saved_mode_valid.store(true);

        if (!g_control_handler_installed.exchange(true)) {
            if (!SetConsoleCtrlHandler(console_control_handler, TRUE)) {
                g_control_handler_installed.store(false);
                // Not fatal: restoring echo on Ctrl+C is best effort.
            }
        }
    }

    ConsoleInputMode(const ConsoleInputMode&) = delete;
    ConsoleInputMode& operator=(const ConsoleInputMode&) = delete;

    ~ConsoleInputMode() {
        g_saved_mode_valid.store(false);
        if (changed_)
            SetConsoleMode(handle_, old_mode_);
    }

private:
    static std::atomic<HANDLE> g_saved_console;
    static std::atomic<DWORD> g_saved_mode;
    static std::atomic<bool> g_saved_mode_valid;
    static std::atomic<bool> g_control_handler_installed;

    static BOOL WINAPI console_control_handler(DWORD type) {
        const bool terminating =
            type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT ||
            type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT ||
            type == CTRL_SHUTDOWN_EVENT;
        if (terminating && g_saved_mode_valid.exchange(false)) {
            const HANDLE console = g_saved_console.load();
            if (console != INVALID_HANDLE_VALUE)
                SetConsoleMode(console, g_saved_mode.load());
        }
        // FALSE = let the default handler terminate the process.
        return FALSE;
    }
};

std::atomic<HANDLE> ConsoleInputMode::g_saved_console{INVALID_HANDLE_VALUE};
std::atomic<DWORD> ConsoleInputMode::g_saved_mode{0};
std::atomic<bool> ConsoleInputMode::g_saved_mode_valid{false};
std::atomic<bool> ConsoleInputMode::g_control_handler_installed{false};

class ConsoleHandle {
    HANDLE handle_ = INVALID_HANDLE_VALUE;

public:
    ConsoleHandle() {
        handle_ = CreateFileW(
            L"CONIN$",
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);
        if (handle_ == INVALID_HANDLE_VALUE)
            throw std::runtime_error(
                win32_error("Cannot open Windows console input",
                            GetLastError()));
    }

    ConsoleHandle(const ConsoleHandle&) = delete;
    ConsoleHandle& operator=(const ConsoleHandle&) = delete;

    ~ConsoleHandle() {
        if (handle_ != INVALID_HANDLE_VALUE)
            CloseHandle(handle_);
    }

    HANDLE get() const noexcept { return handle_; }
};

// Prompts and masking are written to the console screen buffer, not to stdout,
// so redirecting output does not pollute files with the password prompt.
// When no console output exists, the prompt falls back to stderr.
class ConsoleOutput {
    HANDLE handle_ = INVALID_HANDLE_VALUE;

public:
    ConsoleOutput() {
        handle_ = CreateFileW(
            L"CONOUT$",
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr);
    }

    ConsoleOutput(const ConsoleOutput&) = delete;
    ConsoleOutput& operator=(const ConsoleOutput&) = delete;

    ~ConsoleOutput() {
        if (handle_ != INVALID_HANDLE_VALUE)
            CloseHandle(handle_);
    }

    void puts(const wchar_t* text) {
        const size_t length = std::wcslen(text);
        if (length == 0)
            return;

        size_t done = 0;
        if (handle_ != INVALID_HANDLE_VALUE) {
            while (done < length) {
                const DWORD part = static_cast<DWORD>(
                    (std::min)(length - done, static_cast<size_t>(4096)));
                DWORD written = 0;
                if (!WriteConsoleW(handle_, text + done, part, &written,
                                   nullptr) ||
                    written == 0) {
                    break;
                }
                done += written;
            }
        }
        if (done == length)
            return;
        if (done != 0)
            return; // partially written to the console; do not duplicate it

        for (size_t i = 0; i < length; ++i) {
            std::cerr.put(text[i] < 0x80 ? static_cast<char>(text[i]) : '?');
        }
        std::cerr.flush();
    }
};

bool is_high_surrogate(wchar_t value) noexcept {
    return value >= 0xD800 && value <= 0xDBFF;
}

bool is_low_surrogate(wchar_t value) noexcept {
    return value >= 0xDC00 && value <= 0xDFFF;
}

// Erases one visible character from the password line. A UTF-16 surrogate pair
// is removed as a unit, so a half pair cannot be left behind (that would make
// the buffer invalid UTF-16 and fail the strict conversion later). One mask
// character was printed per code unit, so the same number of two-cell erasures
// is emitted.
void erase_last_character(
    wchar_t* buffer,
    size_t& length,
    ConsoleOutput& out
) {
    if (length == 0)
        return;

    size_t removed = 1;
    if (length >= 2 &&
        is_low_surrogate(buffer[length - 1]) &&
        is_high_surrogate(buffer[length - 2])) {
        removed = 2;
    }

    length -= removed;
    for (size_t i = 0; i < removed; ++i)
        out.puts(L"\b \b");
}

} // namespace

// Reads the password one character at a time so the length limit is enforced
// exactly, over-long input is rejected instead of silently truncated, and the
// console never performs line editing or history recording.
SecurePassword get_password(const wchar_t* prompt) {
    constexpr size_t WIDE_CAPACITY = MAX_PASSWORD_UNITS + 2;

    SecureMemory wide(WIDE_CAPACITY * sizeof(wchar_t));
    auto* wide_chars = reinterpret_cast<wchar_t*>(wide.data());

    ConsoleHandle console;
    ConsoleInputMode mode(console.get());
    ConsoleOutput out;

    out.puts(prompt);

    size_t length = 0;
    bool overflow = false;
    bool finished = false;

    while (!finished) {
        wchar_t ch = 0;
        DWORD received = 0;

        if (!ReadConsoleW(console.get(), &ch, 1, &received, nullptr)) {
            const DWORD err = GetLastError();
            out.puts(L"\r\n");
            if (err == ERROR_OPERATION_ABORTED)
                throw std::runtime_error("Password entry was cancelled");
            throw std::runtime_error(
                win32_error("Cannot read password from console", err));
        }
        if (received == 0)
            continue;

        if (ch == L'\r' || ch == L'\n') {
            finished = true;
        } else if (ch == L'\b' || ch == 0x7f) {
            erase_last_character(wide_chars, length, out);
        } else if (ch == 0x15) { // Ctrl+U: erase the whole line
            while (length != 0)
                erase_last_character(wide_chars, length, out);
        } else if (overflow) {
            // Keep draining so the tail of an over-long line cannot leak into
            // a later prompt; the run is rejected below.
            continue;
        } else if (length == MAX_PASSWORD_UNITS) {
            overflow = true;
        } else {
            wide_chars[length++] = ch;
            // One mask character per UTF-16 code unit; Backspace removes a
            // surrogate pair as a unit and erases both cells.
            out.puts(L"*");
        }
    }

    out.puts(L"\r\n");

    // Discard anything typed ahead (for example the LF of a pasted CRLF).
    // Failure is not fatal: the password has already been read.
    FlushConsoleInputBuffer(console.get());

    if (overflow) {
        throw std::runtime_error(
            "Password is too long (maximum 4094 UTF-16 code units)");
    }
    return password_from_utf16(wide_chars, length);
}

} // namespace mxchacha
