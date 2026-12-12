#include "localization.h"
#include "win32.h"

#include <cstddef>
#include <iterator>

namespace mxchacha {

namespace {

constexpr const wchar_t* names[] = {L"English", L"简体中文", L"日本語"};

// English, Simplified Chinese and Japanese, in Message order.
constexpr const wchar_t* strings[][std::size(names)] = {
    {L"", L"", L""},
    {L"mxchacha - XCH2 File Encryption", L"mxchacha - XCH2 文件加密", L"mxchacha - XCH2 ファイル暗号化"},
    {L"&Language", L"语言(&L)", L"言語(&L)"},
    {L"&Input file", L"输入文件(&I)", L"入力ファイル(&I)"},
    {L"O&utput file", L"导出文件(&U)", L"出力ファイル(&U)"},
    {L"Br&owse…", L"选择(&O)…", L"参照(&O)…"},
    {L"&Save As…", L"另存为(&S)…", L"名前を付けて保存(&S)…"},
    {L"Operation", L"操作", L"操作"},
    {L"&Encrypt", L"加密(&E)", L"暗号化(&E)"},
    {L"&Decrypt", L"解密(&D)", L"復号(&D)"},
    {L"&Password", L"密码(&P)", L"パスワード(&P)"},
    {L"&Confirm password", L"确认密码(&C)", L"パスワードの確認(&C)"},
    {L"Start", L"开始", L"開始"},
    {L"Close", L"关闭", L"閉じる"},
    {L"Processing file…", L"正在处理文件…", L"ファイルを処理しています…"},
    {L"Encryption complete.", L"加密完成。", L"暗号化が完了しました。"},
    {L"Decryption complete.", L"解密完成。", L"復号が完了しました。"},
    {L"The operation failed.", L"操作失败。", L"操作に失敗しました。"},
    {L"Choose an input file", L"选择输入文件", L"入力ファイルを選択"},
    {L"Save the output file", L"保存导出文件", L"出力ファイルを保存"},
    {L"File name", L"文件名", L"ファイル名"},
    {L"Open", L"打开", L"開く"},
    {L"Save", L"保存", L"保存"},
    {L"Cannot use the Windows file dialog.", L"无法使用 Windows 文件对话框。", L"Windows のファイルダイアログを使用できません。"},
    {L"Cannot open the mxchacha window.", L"无法打开 mxchacha 窗口。", L"mxchacha のウィンドウを開けません。"},
    {L"Cannot initialize the encryption library.", L"无法初始化加密库。", L"暗号化ライブラリを初期化できません。"},
    {L"Enter a password.", L"请输入密码。", L"パスワードを入力してください。"},
    {L"Use at most 4094 UTF-16 code units in the password.", L"密码最多允许 4094 个 UTF-16 代码单元。", L"パスワードは UTF-16 コード単位で 4094 以下にしてください。"},
    {L"The password contains invalid Unicode text.", L"密码包含无效的 Unicode 文本。", L"パスワードに無効な Unicode 文字列が含まれています。"},
    {L"Cannot read the password.", L"无法读取密码。", L"パスワードを読み取れません。"},
    {L"The passwords do not match.", L"两次输入的密码不一致。", L"パスワードが一致しません。"},
    {L"Cannot start processing the file.", L"无法启动文件处理。", L"ファイルの処理を開始できません。"},
    {L"Cannot allocate protected memory.", L"无法分配受保护的内存。", L"保護されたメモリを確保できません。"},
    {L"Cannot access the input path.", L"无法访问输入路径。", L"入力パスにアクセスできません。"},
    {L"The input file does not exist.", L"输入文件不存在。", L"入力ファイルが見つかりません。"},
    {L"Select a regular file as input.", L"请选择普通文件作为输入。", L"入力には通常のファイルを選択してください。"},
    {L"Cannot read the input file.", L"无法读取输入文件。", L"入力ファイルを読み取れません。"},
    {L"The output path is invalid or inaccessible.", L"导出路径无效或无法访问。", L"出力パスが無効か、アクセスできません。"},
    {L"The output file already exists.", L"导出文件已存在。", L"出力ファイルは既に存在します。"},
    {L"The output folder does not exist.", L"导出目录不存在。", L"出力先のフォルダーが見つかりません。"},
    {L"Cannot write the output file.", L"无法写入导出文件。", L"出力ファイルに書き込めません。"},
    {L"The XCH2 header is invalid.", L"XCH2 文件头无效。", L"XCH2 ヘッダーが無効です。"},
    {L"The encrypted file is incomplete.", L"加密文件不完整。", L"暗号化ファイルが途中で途切れています。"},
    {L"The encrypted file has an invalid format.", L"加密文件格式无效。", L"暗号化ファイルの形式が無効です。"},
    {L"Wrong password or damaged file.", L"密码错误或文件已损坏。", L"パスワードが間違っているか、ファイルが破損しています。"},
    {L"The encryption library could not process the file.", L"加密库无法处理此文件。", L"暗号化ライブラリでファイルを処理できませんでした。"},
};

static_assert(std::size(names) == static_cast<size_t>(Language::count));
static_assert(std::size(strings) == static_cast<size_t>(Message::count));

} // namespace

Language windows_language() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_CHINESE: return Language::zh;
    case LANG_JAPANESE: return Language::ja;
    default: return Language::en;
    }
}

const wchar_t* language_name(Language language) {
    return names[static_cast<size_t>(language)];
}

const wchar_t* translated(Language language, Message message) {
    return strings[static_cast<size_t>(message)][static_cast<size_t>(language)];
}

} // namespace mxchacha
