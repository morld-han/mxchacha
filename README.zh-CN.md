# xchacha v5

[English](README.md) · **简体中文** · [日本語](README.ja.md)

xchacha 是一款 Windows XCH2 文件加解密工具，提供图形界面和命令行。
它使用 libsodium 的 Argon2id 派生密钥，并通过 XChaCha20-Poly1305
Secretstream 加解密。XCH2 文件与 v4.1 兼容。

## 源码结构

| 文件 | 职责 |
| --- | --- |
| `xchacha_v5.cpp` | 图形和命令行入口 |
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
的头文件和静态库。使用其他架构或工具链时，请选用对应版本的 libsodium。
升级库时同步更新头文件、静态库和 [ISC 许可证](libsodium/LICENSE)。

在仓库根目录打开 PowerShell 并运行：

```powershell
.\build.ps1
```

## Windows 发布

从 [GitHub Releases](https://github.com/morld-han/My_xchacha/releases)
下载并解压 `xchacha-windows-x64.zip`。压缩包包含两个 EXE、项目的
[MIT 许可证](LICENSE)和 [libsodium 的 ISC 许可证](libsodium/LICENSE)。
两个 EXE 都静态链接了 libsodium，运行时无需单独安装 DLL。

运行 `.\build.ps1 -Package` 可在本地生成 ZIP。推送 `v5.1.0` 这类版本标签后，
[发布工作流](.github/workflows/release.yml)会构建该标签对应的源码，
并将 ZIP 附到 GitHub Release 草稿。

## 图形界面

1. 双击 `xchacha_v5.exe` 后选择输入文件，也可以把单个文件拖到 EXE 上。
   两种方式都会直接打开窗口。
2. 选择**加密**或**解密**。输入文件名以 `.xch2` 结尾时，窗口初始选中解密。
3. 使用建议的导出路径，或点击**另存为**指定目录和文件名。程序会拒绝覆盖已有文件。
4. 输入密码。加密时还要确认密码。点击**开始**，窗口会提示结果。

用 **Language / 语言 / 言語** 下拉框切换界面语言。启动时跟随 Windows
显示语言，其他语言环境默认显示英文。文件选择窗口的标题和操作按钮随界面语言
切换，其余系统文字由 Windows 提供。

## 命令行

```powershell
.\xchacha_cli.exe "input.txt" "encrypted.xch2" /e
.\xchacha_cli.exe "encrypted.xch2" "restored.txt" /d
.\xchacha_cli.exe --help
```

在终端或脚本中使用 `xchacha_cli.exe`，调用方会等待程序结束并接收退出码。
图形版也接受 `/e` 和 `/d` 参数，可连接父进程的控制台。
密码通过交互式 Windows 控制台输入，以星号遮蔽。加密输入两次，
解密输入一次。标准输出和标准错误可重定向。

## 验证

用同一密码加密示例文件 `input.txt`，再解密为 `restored.txt`，
两者的 SHA-256 应相同。

```powershell
Get-FileHash -Algorithm SHA256 -Path 'input.txt', 'restored.txt'
```

再次使用相同的导出路径，应收到文件已存在提示。改用新的导出路径并输入错误密码，
解密应失败，且不会生成导出文件。
