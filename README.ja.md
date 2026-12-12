# xchacha v5

[English](README.md) · [简体中文](README.zh-CN.md) · **日本語**

xchacha は、XCH2 ファイルを暗号化・復号する Windows 用ツールです。
グラフィカル画面とコマンドラインに対応しています。鍵導出には libsodium の Argon2id、
ファイルの処理には XChaCha20-Poly1305 Secretstream を使用します。
XCH2 ファイルは v4.1 と互換性があります。

## ソース構成

| ファイル | 役割 |
| --- | --- |
| `xchacha_v5.cpp` | グラフィカル画面とコマンドラインの起動処理 |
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
のヘッダーと静的ライブラリが含まれています。ほかのアーキテクチャやツールチェーンでは、
対応する libsodium を使用してください。バージョンを更新する際は、
ヘッダー、静的ライブラリ、[ISC ライセンス](libsodium/LICENSE)を一緒に更新してください。

リポジトリのルートで PowerShell を開き、次を実行します。

```powershell
.\build.ps1
```

## Windows 版の配布

[GitHub Releases](https://github.com/morld-han/My_xchacha/releases) から
`xchacha-windows-x64.zip` をダウンロードして展開します。ZIP には 2 種類の EXE、
プロジェクトの [MIT ライセンス](LICENSE)、
[libsodium の ISC ライセンス](libsodium/LICENSE)が含まれます。
libsodium は静的にリンクされているため、別途 DLL をインストールする必要はありません。

ローカルで ZIP を作成するには `.\build.ps1 -Package` を実行します。
`v5.1.0` のようなバージョンタグをプッシュすると、
[リリース用ワークフロー](.github/workflows/release.yml)がタグのソースをビルドし、
GitHub Release の下書きに ZIP を添付します。

## グラフィカル画面

1. `xchacha_v5.exe` をダブルクリックして入力ファイルを選ぶか、ファイルを一つ EXE に
   ドラッグ＆ドロップします。どちらの方法でも直接ウィンドウが開きます。
2. **暗号化**または**復号**を選びます。拡張子が `.xch2` の場合は、最初に復号が選ばれます。
3. 提案された出力先を使うか、**名前を付けて保存**でフォルダーとファイル名を指定します。
   既存のファイルは上書きできません。
4. パスワードを入力します。暗号化では確認のために再入力し、**開始**をクリックします。

**Language / 语言 / 言語** で表示言語を切り替えられます。起動時は Windows の表示言語が
中国語または日本語の場合にその言語を使用し、それ以外では英語を使用します。
ファイル選択ダイアログのタイトルと操作ボタンは設定に従い、ほかのシステム表示は Windows が提供します。

## コマンドライン

```powershell
.\xchacha_cli.exe "input.txt" "encrypted.xch2" /e
.\xchacha_cli.exe "encrypted.xch2" "restored.txt" /d
.\xchacha_cli.exe --help
```

シェルやスクリプトでは `xchacha_cli.exe` を使用すると、処理の終了を待って終了コードを
取得できます。グラフィカル版も `/e` と `/d` を受け付け、親プロセスのコンソールに
接続できます。パスワードは Windows の対話コンソールで入力し、伏字で表示されます。
暗号化では 2 回、復号では 1 回入力します。標準出力と標準エラーはリダイレクトできます。

## 動作確認

同じパスワードで `input.txt` を暗号化してから `restored.txt` に復号し、
両方の SHA-256 が一致することを確認します。

```powershell
Get-FileHash -Algorithm SHA256 -Path 'input.txt', 'restored.txt'
```

同じ出力先を使うと、ファイルが既に存在するというエラーになります。
別の出力先で誤ったパスワードを入力すると、復号に失敗し、出力ファイルは作成されません。
