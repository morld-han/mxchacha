// XCH2 file encryptor / decryptor for Windows (libsodium).
//
// v5: behavioural fixes and hardening derived from xchacha_v4_1.cpp.
// The XCH2 container format, the Argon2id parameters and the Secretstream
// usage are unchanged, so files written by v4.1 remain readable and v4.1 can
// still read files written here. See CHANGES.md in this directory for the
// first review, and SECURITY-FIXES.md for the orphan-cleanup ownership checks,
// the short-read handling and the Unicode backspace fix. The container format,
// Argon2id parameters, AAD and record semantics are unchanged.

#include "src/console.h"
#include "src/file_operation.h"
#include "src/gui.h"

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <shellapi.h>

namespace fs = std::filesystem;

namespace {

std::vector<std::wstring> get_arguments() {
    int count = 0;
    LPWSTR* raw = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw) {
        throw std::runtime_error(
            xchacha::win32_error("Cannot parse the command line", GetLastError()));
    }
    std::vector<std::wstring> args;
    try {
        args.reserve(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i)
            args.emplace_back(raw[i]);
    } catch (...) {
        LocalFree(raw);
        throw;
    }
    LocalFree(raw);
    return args;
}

void write_cli(DWORD channel, std::string_view message) {
    const HANDLE output = GetStdHandle(channel);
    if (!output || output == INVALID_HANDLE_VALUE)
        return;
    DWORD written{};
    WriteFile(output, message.data(), static_cast<DWORD>(message.size()), &written, nullptr);
}

} // namespace

int main() {
    using namespace xchacha;

    try {
        // A1: take the arguments as UTF-16 from the command line. The C runtime
        // argv[] is encoded in the ANSI code page, so non-ASCII names were
        // mis-decoded by fs::u8path().
        const std::vector<std::wstring> args = get_arguments();
        bool help = args.size() == 2 && args[1] == L"--help";
#ifdef XCHACHA_CONSOLE_ONLY
        help = help || args.size() == 1;
#else
        if (args.size() <= 2 && !help)
            return run_gui(args.size() == 2 ? fs::path(args[1]) : fs::path{});

        // Only explicit command-line use may attach to an existing console.
        if (GetConsoleCP() == 0)
            AttachConsole(ATTACH_PARENT_PROCESS);
#endif

        if (args.size() != 4 || help) {
            write_cli(help ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE,
                "Usage:\r\n"
                "  xchacha_v5.exe [input]      Open the graphical window\r\n"
                "  xchacha_cli.exe input output /e\r\n"
                "  xchacha_cli.exe input output /d\r\n");
            return help ? 0 : 1;
        }

        const std::wstring& mode = args[3];
        if (mode != L"/e" && mode != L"/d")
            throw std::runtime_error("Mode must be /e or /d");

        if (sodium_init() < 0)
            throw std::runtime_error("libsodium initialization failed");

        const fs::path input_path(args[1]);
        const fs::path output_path(args[2]);

        const bool encrypt = mode == L"/e";
        FileOperation operation(input_path, output_path,
                                encrypt ? Mode::encrypt : Mode::decrypt);

        SecurePassword password = get_password(L"Password: ");

        if (encrypt) {
            // A2: a typo on a single prompt would produce a file nobody can
            // decrypt. The second copy is compared and released immediately.
            SecurePassword confirmation =
                get_password(L"Confirm password: ");
            if (!passwords_equal(password, confirmation))
                throw std::runtime_error("Passwords do not match");
            confirmation.clear();
        }

        operation.run(password);
        write_cli(STD_OUTPUT_HANDLE, encrypt ? "Encryption successful.\r\n"
                                            : "Decryption successful.\r\n");

        return 0;
    } catch (const std::exception& e) {
        write_cli(STD_ERROR_HANDLE, std::string("Error: ") + e.what() + "\r\n");
        return 1;
    }
}
