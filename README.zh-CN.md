# mxchacha

[English](README.md) · **简体中文** · [日本語](README.ja.md)

mxchacha 是一款 Windows XCH2 文件加解密工具，提供图形界面和命令行。
它使用 libsodium 的 Argon2id 派生密钥，并通过 XChaCha20-Poly1305
Secretstream 加解密。

## 源码结构

| 文件 | 职责 |
| --- | --- |
| `mxchacha.cpp` | 图形和命令行入口 |
| `src/gui.cpp`、`src/gui.rc` | 窗口、文件选择和后台处理 |
| `src/localization.cpp`、`src/messages.h` | 英文、简体中文和日文界面文本及错误提示 |
| `src/file_operation.cpp`、`src/file_operation.h` | 两种入口共用的文件处理流程 |
| `src/xch2.cpp`、`src/xch2.h` | XCH2 文件头、记录、密钥派生和加解密 |
| `src/file_io.cpp`、`src/file_io.h` | 路径校验、文件读写、原子写入和临时文件清理 |
| `src/console.cpp`、`src/console.h` | 命令行密码输入和遮蔽显示 |
| `src/password.cpp`、`src/password.h` | 密码校验和 UTF-16 到 UTF-8 转换 |
| `src/secure_memory.h` | 内存锁定、密码存储和内存擦除 |
| `src/win32.h` | 共用的 Win32 声明和错误格式化 |
| `build.ps1` | 构建两个 EXE，可选生成发布 ZIP |

## 构建

使用支持 C++17 的 Windows x64 MinGW-w64 工具链，并确保 `g++` 和
`windres` 在 PATH 中。仓库已包含
[libsodium 1.0.22 MinGW 发布版](https://download.libsodium.org/libsodium/releases/libsodium-1.0.22-mingw.tar.gz)
的头文件和静态库，构建脚本会直接使用这些文件。

在仓库根目录打开 PowerShell 并运行：

```powershell
.\build.ps1
```

## Windows 发布

已发布的版本可在 [GitHub Releases](https://github.com/morld-han/mxchacha/releases)
下载，文件名为 `mxchacha-windows-x64.zip`。压缩包包含两个 EXE、项目的
[MIT 许可证](LICENSE)和 [libsodium 的 ISC 许可证](libsodium/LICENSE)。
两个 EXE 都静态链接了 libsodium，运行时无需单独安装 DLL。

运行 `.\build.ps1 -Package` 可在本地生成 ZIP。推送符合 `v[0-9]*` 的版本标签会触发
[发布工作流](.github/workflows/release.yml)。工作流构建标签对应的源码，
并在该标签尚无 Release 时创建带 ZIP 的草稿。草稿在 GitHub 上发布后才可供读者下载。

## 图形界面

1. 双击 `mxchacha.exe` 后选择输入文件，也可以把单个文件拖到 EXE 上。
   两种方式都会直接打开窗口。
2. 选择**加密**或**解密**。输入文件名以 `.xch2` 结尾时，窗口初始选中解密。
3. 使用建议的导出路径，或点击**另存为**指定目录和文件名。程序会拒绝覆盖已有文件。
4. 输入密码。加密时还要确认密码。点击**开始**，窗口会提示结果。

用 **Language / 语言 / 言語** 下拉框切换英语、简体中文和日语。启动时，Windows
显示语言为中文则使用简体中文，为日语则使用日语，其余语言默认使用英语。

## 命令行

```powershell
.\mxchacha_cli.exe "input.txt" "encrypted.xch2" /e
.\mxchacha_cli.exe "encrypted.xch2" "restored.txt" /d
.\mxchacha_cli.exe --help
```

密码通过交互式 Windows 控制台输入，以星号遮蔽。加密输入两次，
解密输入一次。标准输出和标准错误可重定向。请使用已存在的导出目录和未使用的文件名。

## 验证

用同一密码加密示例文件 `input.txt`，再解密为 `restored.txt`，
两者的 SHA-256 应相同。

```powershell
Get-FileHash -Algorithm SHA256 -Path 'input.txt', 'restored.txt'
```

要验证密码校验，请使用新的导出路径并输入错误密码。解密应失败，且不会生成导出文件。
