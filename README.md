# mxchacha

**English** · [简体中文](README.zh-CN.md) · [日本語](README.ja.md)

Windows desktop and command-line tool for encrypting and decrypting XCH2 files. It uses
libsodium for Argon2id key derivation and XChaCha20-Poly1305 Secretstream.

## Source layout

| File | Responsibility |
| --- | --- |
| `mxchacha.cpp` | Graphical and command-line entry points |
| `src/gui.cpp`, `src/gui.rc` | Windows dialog, file pickers and background processing |
| `src/localization.cpp`, `src/messages.h` | English, Simplified Chinese and Japanese interface text and errors |
| `src/file_operation.cpp`, `src/file_operation.h` | Shared preparation and execution for both entry points |
| `src/xch2.cpp`, `src/xch2.h` | XCH2 header and records, key derivation, encryption and decryption |
| `src/file_io.cpp`, `src/file_io.h` | Path validation, Win32 input, temporary output, atomic commit and orphan cleanup |
| `src/console.cpp`, `src/console.h` | Masked password entry in the Windows console |
| `src/password.cpp`, `src/password.h` | Shared password validation and UTF-16 to UTF-8 conversion |
| `src/secure_memory.h` | Locked allocations, password storage and memory wiping |
| `src/win32.h` | Shared Win32 declarations and error formatting |
| `build.ps1` | Builds the two executables and optionally creates the release ZIP |

## Build

Use a Windows x64 MinGW-w64 toolchain with C++17 support. Both `g++` and
`windres` must be on PATH. The build uses the bundled headers and static library from the
[libsodium 1.0.22 MinGW release](https://download.libsodium.org/libsodium/releases/libsodium-1.0.22-mingw.tar.gz).

From the repository root, run this in PowerShell.

```powershell
.\build.ps1
```

## Windows release

Published versions are available on
[GitHub Releases](https://github.com/morld-han/mxchacha/releases)
as `mxchacha-windows-x64.zip`. The ZIP contains
both executables, the project's [MIT license](LICENSE), and
[libsodium's ISC license](libsodium/LICENSE). Both executables run without a
separate libsodium DLL.

To create the ZIP locally, run `.\build.ps1 -Package`. Pushing a version tag
matching `v[0-9]*` triggers the [release workflow](.github/workflows/release.yml).
It builds the tagged source and creates a draft with the ZIP if no release
exists for that tag.
Publish the draft on GitHub to make it available to readers.

## Graphical window

1. Double-click `mxchacha.exe` to open the window and choose an input file, or
   drag one file onto the EXE in File Explorer to fill in the input path. Both
   open directly without a console window.
2. Choose **Encrypt** or **Decrypt**. A file ending in `.xch2` selects
   decryption initially. You can change the selection.
3. Use the suggested output path or select **Save As** to choose a folder and
   filename. The program refuses to overwrite an existing file.
4. Enter your password and, for encryption, enter it again to confirm.
   Select **Start**. The window reports success or displays the error.

Use the **Language / 语言 / 言語** menu to switch between English, Simplified
Chinese and Japanese. At startup, a Chinese Windows display language selects
Simplified Chinese, a Japanese display language selects Japanese, and all
other languages select English.

## Command line

```powershell
.\mxchacha_cli.exe "input.txt" "encrypted.xch2" /e
.\mxchacha_cli.exe "encrypted.xch2" "restored.txt" /d
.\mxchacha_cli.exe --help
```

Enter the password twice for encryption and once for decryption. Password input
requires an interactive Windows console and is masked with `*`. Standard output
and standard error can be redirected. Use an existing destination directory and
a new output filename.

## Smoke test

Encrypt and decrypt a sample `input.txt` to `restored.txt` with the same
password, using either the graphical window or the command line. Both
operations should report success, and the SHA-256 hashes should match.

```powershell
Get-FileHash -Algorithm SHA256 -Path 'input.txt', 'restored.txt'
```

To check authentication, decrypt to a fresh output path with an incorrect
password. Decryption should fail and leave no output file.
