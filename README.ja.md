# mxchacha

[English](README.md) · [简体中文](README.zh-CN.md) · **日本語**

mxchacha は、XCH2 ファイルを暗号化・復号する Windows 用ツールです。
グラフィカル画面とコマンドラインに対応しています。鍵導出には libsodium の Argon2id、
ファイルの処理には XChaCha20-Poly1305 Secretstream を使用します。

## ソース構成

| ファイル | 役割 |
| --- | --- |
| `mxchacha.cpp` | グラフィカル画面とコマンドラインの起動処理 |
| `src/gui.cpp`、`src/gui.rc` | ウィンドウ、ファイル選択、バックグラウンド処理 |
| `src/localization.cpp`、`src/messages.h` | 英語、簡体字中国語、日本語の画面表示とエラーメッセージ |
| `src/file_operation.cpp`、`src/file_operation.h` | 両方の起動方法で使用する共通のファイル処理 |
| `src/xch2.cpp`、`src/xch2.h` | XCH2 ヘッダーとレコード、鍵導出、暗号化・復号 |
| `src/file_io.cpp`、`src/file_io.h` | パスの検証、ファイル入出力、出力の確定、一時ファイルの削除 |
| `src/console.cpp`、`src/console.h` | コンソールでのパスワード入力と伏字表示 |
| `src/password.cpp`、`src/password.h` | パスワードの検証と UTF-16 から UTF-8 への変換 |
| `src/secure_memory.h` | メモリのロック、パスワードの格納、メモリの消去 |
| `src/win32.h` | 共通の Win32 宣言とエラーの整形 |
| `build.ps1` | 2 種類の EXE のビルドと配布用 ZIP の作成 |

## ビルド

C++17 に対応した Windows x64 用の MinGW-w64 を使用し、`g++` と
`windres` に PATH を通してください。リポジトリには
[libsodium 1.0.22 の MinGW 版](https://download.libsodium.org/libsodium/releases/libsodium-1.0.22-mingw.tar.gz)
のヘッダーと静的ライブラリが含まれており、ビルドスクリプトが使用します。

リポジトリのルートで PowerShell を開き、次を実行します。

```powershell
.\build.ps1
```

## Windows 版の配布

公開済みのバージョンは [GitHub Releases](https://github.com/morld-han/mxchacha/releases)
から `mxchacha-windows-x64.zip` としてダウンロードできます。ZIP には 2 種類の EXE、
プロジェクトの [MIT ライセンス](LICENSE)、
[libsodium の ISC ライセンス](libsodium/LICENSE)が含まれます。
libsodium は静的にリンクされているため、別途 DLL をインストールする必要はありません。

ローカルで ZIP を作成するには `.\build.ps1 -Package` を実行します。
`v[0-9]*` に一致するタグをプッシュすると、[リリース用ワークフロー](.github/workflows/release.yml)が
タグのソースをビルドします。そのタグのリリースが存在しない場合は、ZIP を添付した下書きを作成します。
ダウンロードを提供するには、GitHub で下書きを公開します。

## グラフィカル画面

1. `mxchacha.exe` をダブルクリックして入力ファイルを選ぶか、ファイルを一つ EXE に
   ドラッグ＆ドロップします。どちらの方法でも直接ウィンドウが開きます。
2. **暗号化**または**復号**を選びます。拡張子が `.xch2` の場合は、最初に復号が選ばれます。
3. 提案された出力先を使うか、**名前を付けて保存**でフォルダーとファイル名を指定します。
   既存のファイルは上書きできません。
4. パスワードを入力します。暗号化では確認のために再入力し、**開始**をクリックします。

**Language / 语言 / 言語** で英語、簡体字中国語、日本語を切り替えられます。
起動時は Windows の表示言語が中国語なら簡体字中国語、日本語なら日本語、
それ以外なら英語を使用します。

## コマンドライン

```powershell
.\mxchacha_cli.exe "input.txt" "encrypted.xch2" /e
.\mxchacha_cli.exe "encrypted.xch2" "restored.txt" /d
.\mxchacha_cli.exe --help
```

パスワードは Windows の対話コンソールで入力し、伏字で表示されます。
暗号化では 2 回、復号では 1 回入力します。標準出力と標準エラーはリダイレクトできます。
出力先には既存のフォルダーと未使用のファイル名を指定してください。

## 動作確認

同じパスワードで `input.txt` を暗号化してから `restored.txt` に復号し、
両方の SHA-256 が一致することを確認します。

```powershell
Get-FileHash -Algorithm SHA256 -Path 'input.txt', 'restored.txt'
```

パスワードの検証には、新しい出力先を指定して誤ったパスワードを入力します。
復号は失敗し、出力ファイルは作成されません。
