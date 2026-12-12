// XCH2 file encryptor / decryptor for Windows (libsodium).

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
            mxchacha::win32_error("Cannot parse the command line", GetLastError()));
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
    using namespace mxchacha;

    try {
        // Read UTF-16 arguments to preserve Unicode paths.
        const std::vector<std::wstring> args = get_arguments();
        bool help = args.size() == 2 && args[1] == L"--help";
#ifdef MXCHACHA_CONSOLE_ONLY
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
                "  mxchacha.exe [input]      Open the graphical window\r\n"
                "  mxchacha_cli.exe input output /e\r\n"
                "  mxchacha_cli.exe input output /d\r\n");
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
            // Confirm the password before encrypting and release the second copy.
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
