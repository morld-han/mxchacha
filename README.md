# xchacha v5

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

Windows desktop and command-line tool for encrypting and decrypting XCH2 files. It uses
libsodium for Argon2id key derivation and XChaCha20-Poly1305 Secretstream.
XCH2 files are compatible with v4.1.

## Source layout

| File | Responsibility |
| --- | --- |
| `xchacha_v5.cpp` | Graphical and command-line entry points |
| `src/gui.cpp`, `src/gui.rc` | Windows dialog, file pickers and background processing |
| `src/localization.cpp`, `src/messages.h` | English, Simplified Chinese and Japanese interface text and errors |
| `src/file_operation.cpp`, `src/file_operation.h` | Shared preparation and execution for both entry points |
| `src/xch2.cpp`, `src/xch2.h` | XCH2 header and records, key derivation, encryption and decryption |
| `src/file_io.cpp`, `src/file_io.h` | Path validation, Win32 input, temporary output, atomic commit and orphan cleanup |
| `src/console.cpp`, `src/console.h` | Masked password entry and UTF-16 to UTF-8 conversion |
| `src/password.cpp`, `src/password.h` | Shared password validation and UTF-16 to UTF-8 conversion |
| `src/secure_memory.h` | Locked allocations, password storage and memory wiping |
| `src/win32.h` | Shared Win32 declarations and error formatting |
| `build.ps1` | Builds the two executables and optionally creates the release ZIP |

## Build

Use a Windows x64 MinGW-w64 toolchain with C++17 support and `windres`.
The repository bundles the headers and static archive from the
[libsodium 1.0.22 MinGW release](https://download.libsodium.org/libsodium/releases/libsodium-1.0.22-mingw.tar.gz).
This lets a fresh clone build with the same dependency version without a
separate libsodium installation. To build for a different architecture or
toolchain, use a matching libsodium build. Update the headers, archive, and
[ISC license](libsodium/LICENSE) together when changing the bundled version.

From the repository root, run this in PowerShell.

```powershell
.\build.ps1
```

## Windows release

Download and extract `xchacha-windows-x64.zip` from
[GitHub Releases](https://github.com/morld-han/My_xchacha/releases). It contains
both executables, the project's [MIT license](LICENSE), and
[libsodium's ISC license](libsodium/LICENSE). Both executables run without a
separate libsodium DLL.

To create the ZIP locally, run `.\build.ps1 -Package`. When a version tag
such as `v5.1.0` is pushed, the [release workflow](.github/workflows/release.yml)
builds the tagged source and attaches the ZIP to a GitHub Release draft.

## Graphical window

1. Double-click `xchacha_v5.exe` to open the window and choose an input file, or
   drag one file onto the EXE in File Explorer to fill in the input path. Both
   open directly without a console window.
2. Choose **Encrypt** or **Decrypt**. A file ending in `.xch2` selects
   decryption initially. You can change the selection.
3. Use the suggested output path or select **Save As** to choose a folder and
   filename. The program refuses to overwrite an existing file.
4. Enter your password and, for encryption, enter it again to confirm.
   Select **Start**. The window reports success or displays the error.

Use the **Language / 语言 / 言語** menu to switch between English (`en`),
Simplified Chinese (`zh`) and Japanese (`ja`). Each launch follows the Windows
display language for Chinese or Japanese and starts in English otherwise.
The file pickers use translated titles and action buttons. Windows supplies
their remaining system text.

## Command line

```powershell
.\xchacha_cli.exe "input.txt" "encrypted.xch2" /e
.\xchacha_cli.exe "encrypted.xch2" "restored.txt" /d
.\xchacha_cli.exe --help
```

Use `xchacha_cli.exe` in shells and scripts so the shell waits for it and
receives its exit code. The graphical EXE also accepts the existing `/e` and
`/d` arguments and can attach to a parent console.

Enter the password twice for encryption and once for decryption. Password input
requires an interactive Windows console and is masked with `*`. Standard output
and standard error can be redirected. Use an existing destination directory and
a new output filename. The program refuses to overwrite existing files.

## Smoke test

Encrypt and decrypt a sample `input.txt` to `restored.txt` with the same
password, using either the graphical window or the command line. Both
operations should report success, and the SHA-256 hashes should match.

```powershell
Get-FileHash -Algorithm SHA256 -Path 'input.txt', 'restored.txt'
```

Rerun the decryption command with the same output path to check that the program
reports `Output file already exists`. To check authentication, use a fresh output
path and enter an incorrect password. The command should fail and leave no
output file.
