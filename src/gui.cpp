#include "gui.h"
#include "file_operation.h"
#include "gui_resources.h"
#include "localization.h"
#include "password.h"

#include <chrono>
#include <future>
#include <memory>

#include <shobjidl.h>
#include <shlobj.h>

namespace mxchacha {

namespace fs = std::filesystem;

namespace {

constexpr UINT_PTR WORK_TIMER = 1;

void show_error(HWND window, Language language, const std::exception& error) {
    const auto* localized = dynamic_cast<const LocalizedError*>(&error);
    const Message message = localized ? localized->message : Message::failed;
    MessageBoxW(window, translated(language, message),
                translated(language, Message::title), MB_OK | MB_ICONERROR);
}

void check_result(HRESULT result) {
    if (FAILED(result))
        throw LocalizedError(Message::file_dialog);
}

struct ComApartment {
    ComApartment() {
        check_result(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    }
    ~ComApartment() { CoUninitialize(); }
};

struct ComRelease {
    void operator()(IUnknown* object) const { object->Release(); }
};

fs::path choose_file(HWND owner, bool saving, const fs::path& initial, Language language) {
    IFileDialog* raw = nullptr;
    check_result(CoCreateInstance(saving ? CLSID_FileSaveDialog : CLSID_FileOpenDialog,
                                  nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&raw)));
    std::unique_ptr<IFileDialog, ComRelease> dialog(raw);

    FILEOPENDIALOGOPTIONS options{};
    check_result(dialog->GetOptions(&options));
    options |= FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT;
    if (saving) {
        // The shared file operation rejects existing destinations.
        options &= ~FOS_OVERWRITEPROMPT;
        options |= FOS_NOTESTFILECREATE;
    } else {
        options |= FOS_FILEMUSTEXIST;
    }
    check_result(dialog->SetOptions(options));
    check_result(dialog->SetTitle(translated(language, saving ? Message::save_title
                                                             : Message::open_title)));
    check_result(dialog->SetOkButtonLabel(translated(language, saving ? Message::save_file
                                                                    : Message::open)));
    check_result(dialog->SetFileNameLabel(translated(language, Message::file_name)));

    if (!initial.empty()) {
        IShellItem* raw_folder = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(
                initial.parent_path().c_str(), nullptr, IID_PPV_ARGS(&raw_folder)))) {
            std::unique_ptr<IShellItem, ComRelease> folder(raw_folder);
            dialog->SetFolder(folder.get());
        }
        dialog->SetFileName(initial.filename().c_str());
    }

    const HRESULT shown = dialog->Show(owner);
    if (shown == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return {};
    check_result(shown);

    IShellItem* raw_item = nullptr;
    check_result(dialog->GetResult(&raw_item));
    std::unique_ptr<IShellItem, ComRelease> item(raw_item);
    PWSTR raw_path = nullptr;
    check_result(item->GetDisplayName(SIGDN_FILESYSPATH, &raw_path));
    const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> path(raw_path, CoTaskMemFree);
    return fs::path(path.get());
}

bool has_xch2_extension(const fs::path& path) {
    return CompareStringOrdinal(path.extension().c_str(), -1, L".xch2", -1, TRUE)
           == CSTR_EQUAL;
}

fs::path suggest_output(const fs::path& input, Mode mode) {
    fs::path output = input;
    if (mode == Mode::encrypt)
        return output += L".xch2";

    if (has_xch2_extension(input))
        output.replace_extension();
    std::error_code error;
    if (output != input &&
        fs::symlink_status(output, error).type() == fs::file_type::not_found) {
        return output;
    }
    return output += L".decrypted";
}

void clear_password(HWND window, int field) {
    const HWND edit = GetDlgItem(window, field);
    SetWindowTextW(edit, L"");
    SendMessageW(edit, EM_EMPTYUNDOBUFFER, 0, 0);
}

SecurePassword read_password(HWND window, int field) {
    const HWND edit = GetDlgItem(window, field);
    const int length = GetWindowTextLengthW(edit);
    if (length == 0)
        throw LocalizedError(Message::password_empty);
    if (length > static_cast<int>(MAX_PASSWORD_UNITS))
        throw LocalizedError(Message::password_length);

    SecureMemory wide((static_cast<size_t>(length) + 1) * sizeof(wchar_t));
    auto* text = reinterpret_cast<wchar_t*>(wide.data());
    if (GetWindowTextW(edit, text, length + 1) != length)
        throw LocalizedError(Message::password_read);
    return password_from_utf16(text, static_cast<size_t>(length));
}

struct Dialog {
    fs::path input;
    fs::path output;
    Language language = windows_language();
    Message status = Message::empty;
    Mode mode = Mode::encrypt;
    bool custom_output = false;
    std::future<void> work;

    void set_status(HWND window, Message message) {
        status = message;
        SetDlgItemTextW(window, IDC_STATUS, translated(language, status));
    }

    void set_language(HWND window, Language chosen) {
        language = chosen;
        SetWindowTextW(window, translated(language, Message::title));
        constexpr std::pair<int, Message> captions[] = {
            {IDC_LANGUAGE_LABEL, Message::language}, {IDC_INPUT_LABEL, Message::input},
            {IDC_OUTPUT_LABEL, Message::output}, {IDC_OPEN, Message::browse},
            {IDC_EXPORT, Message::save}, {IDC_OPERATION_LABEL, Message::operation},
            {IDC_ENCRYPT, Message::encrypt}, {IDC_DECRYPT, Message::decrypt},
            {IDC_PASSWORD_LABEL, Message::password}, {IDC_CONFIRM_LABEL, Message::confirm},
            {IDOK, Message::start}, {IDCANCEL, Message::close},
        };
        for (const auto& [field, message] : captions)
            SetDlgItemTextW(window, field, translated(language, message));
        set_status(window, status);
    }

    void show_output(HWND window) {
        SetDlgItemTextW(window, IDC_OUTPUT, output.c_str());
        EnableWindow(GetDlgItem(window, IDOK), !input.empty() && !output.empty());
    }

    void set_mode(HWND window, Mode requested) {
        mode = requested;
        const bool encrypt = mode == Mode::encrypt;
        CheckRadioButton(window, IDC_ENCRYPT, IDC_DECRYPT,
                         encrypt ? IDC_ENCRYPT : IDC_DECRYPT);
        EnableWindow(GetDlgItem(window, IDC_CONFIRM_LABEL), encrypt);
        EnableWindow(GetDlgItem(window, IDC_CONFIRM), encrypt);
        if (!encrypt)
            clear_password(window, IDC_CONFIRM);
        if (!custom_output && !input.empty())
            output = suggest_output(input, mode);
        show_output(window);
        set_status(window, Message::empty);
    }

    void set_input(HWND window, const fs::path& path) {
        input = fs::absolute(path);
        input.make_preferred();
        SetDlgItemTextW(window, IDC_INPUT, input.c_str());
        custom_output = false;
        clear_password(window, IDC_PASSWORD);
        clear_password(window, IDC_CONFIRM);
        set_mode(window, has_xch2_extension(input) ? Mode::decrypt : Mode::encrypt);
    }

    void set_busy(HWND window, bool busy) const {
        for (int field : {IDC_LANGUAGE, IDC_OPEN, IDC_EXPORT, IDC_ENCRYPT, IDC_DECRYPT,
                          IDC_PASSWORD, IDCANCEL, IDOK}) {
            EnableWindow(GetDlgItem(window, field), !busy);
        }
        EnableWindow(GetDlgItem(window, IDC_CONFIRM), !busy && mode == Mode::encrypt);
        EnableWindow(GetDlgItem(window, IDC_CONFIRM_LABEL),
                     !busy && mode == Mode::encrypt);
        EnableMenuItem(GetSystemMenu(window, FALSE), SC_CLOSE,
                       MF_BYCOMMAND | (busy ? MF_GRAYED : MF_ENABLED));
        DrawMenuBar(window);
    }

    void start(HWND window) {
        SecurePassword password = read_password(window, IDC_PASSWORD);
        if (mode == Mode::encrypt) {
            SecurePassword confirmation = read_password(window, IDC_CONFIRM);
            if (!passwords_equal(password, confirmation))
                throw LocalizedError(Message::password_mismatch);
        }
        if (!SetTimer(window, WORK_TIMER, 100, nullptr))
            throw LocalizedError(Message::start_failed);

        try {
            work = std::async(std::launch::async,
                [source = input, destination = output, mode = mode,
                 password = std::move(password)]() mutable {
                    SecurePassword secret = std::move(password);
                    FileOperation operation(source, destination, mode);
                    operation.run(secret);
                });
        } catch (...) {
            KillTimer(window, WORK_TIMER);
            throw;
        }
        set_busy(window, true);
        set_status(window, Message::working);
    }

    void finish_when_ready(HWND window) {
        if (!work.valid() ||
            work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        KillTimer(window, WORK_TIMER);
        set_busy(window, false);
        work.get();
        set_status(window, mode == Mode::encrypt ? Message::encrypted : Message::decrypted);
    }
};

INT_PTR CALLBACK dialog_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* dialog = reinterpret_cast<Dialog*>(GetWindowLongPtrW(window, DWLP_USER));
    try {
        switch (message) {
        case WM_INITDIALOG:
            dialog = reinterpret_cast<Dialog*>(lparam);
            SetWindowLongPtrW(window, DWLP_USER, lparam);
            for (int i = 0; i < static_cast<int>(Language::count); ++i) {
                SendDlgItemMessageW(window, IDC_LANGUAGE, CB_ADDSTRING, 0,
                    reinterpret_cast<LPARAM>(language_name(static_cast<Language>(i))));
            }
            SendDlgItemMessageW(window, IDC_LANGUAGE, CB_SETCURSEL,
                                static_cast<WPARAM>(dialog->language), 0);
            dialog->set_language(window, dialog->language);
            for (int field : {IDC_PASSWORD, IDC_CONFIRM})
                SendDlgItemMessageW(window, field, EM_LIMITTEXT, MAX_PASSWORD_UNITS + 1, 0);
            if (dialog->input.empty()) {
                dialog->set_mode(window, Mode::encrypt);
                SetFocus(GetDlgItem(window, IDC_OPEN));
            } else {
                dialog->set_input(window, dialog->input);
                SetFocus(GetDlgItem(window, IDC_PASSWORD));
            }
            return FALSE;

        case WM_COMMAND:
            if (!dialog || dialog->work.valid())
                return TRUE;
            switch (LOWORD(wparam)) {
            case IDC_LANGUAGE:
                if (HIWORD(wparam) == CBN_SELCHANGE) {
                    const LRESULT index = SendDlgItemMessageW(
                        window, IDC_LANGUAGE, CB_GETCURSEL, 0, 0);
                    if (index >= 0 && index < static_cast<int>(Language::count))
                        dialog->set_language(window, static_cast<Language>(index));
                }
                return TRUE;
            case IDC_OPEN: {
                const fs::path selected = choose_file(window, false, dialog->input, dialog->language);
                if (!selected.empty())
                    dialog->set_input(window, selected);
                return TRUE;
            }
            case IDC_EXPORT: {
                const fs::path selected = choose_file(window, true, dialog->output, dialog->language);
                if (!selected.empty()) {
                    dialog->output = selected;
                    dialog->custom_output = true;
                    dialog->show_output(window);
                    dialog->set_status(window, Message::empty);
                }
                return TRUE;
            }
            case IDC_ENCRYPT:
            case IDC_DECRYPT:
                dialog->set_mode(window, LOWORD(wparam) == IDC_ENCRYPT
                                        ? Mode::encrypt : Mode::decrypt);
                return TRUE;
            case IDOK:
                if (!dialog->input.empty() && !dialog->output.empty()) {
                    dialog->start(window);
                    clear_password(window, IDC_PASSWORD);
                    clear_password(window, IDC_CONFIRM);
                }
                return TRUE;
            case IDCANCEL:
                EndDialog(window, 0);
                return TRUE;
            }
            break;

        case WM_TIMER:
            if (wparam == WORK_TIMER && dialog)
                dialog->finish_when_ready(window);
            return TRUE;
        }
    } catch (const std::exception& error) {
        const Language language = dialog ? dialog->language : windows_language();
        if (message == WM_INITDIALOG) {
            show_error(window, language, error);
            EndDialog(window, 1);
            return FALSE;
        }
        if (message == WM_TIMER || (message == WM_COMMAND && LOWORD(wparam) == IDOK)) {
            clear_password(window, IDC_PASSWORD);
            clear_password(window, IDC_CONFIRM);
            dialog->set_status(window, Message::failed);
        }
        show_error(window, language, error);
        return TRUE;
    }
    return FALSE;
}

} // namespace

int run_gui(const fs::path& initial_input) {
    try {
        if (sodium_init() < 0)
            throw LocalizedError(Message::sodium);
        const ComApartment com;
        Dialog dialog;
        dialog.input = initial_input;
        const INT_PTR result = DialogBoxParamW(
            GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MAIN), nullptr,
            dialog_proc, reinterpret_cast<LPARAM>(&dialog));
        if (result == -1)
            throw LocalizedError(Message::window);
        return static_cast<int>(result);
    } catch (const std::exception& error) {
        show_error(nullptr, windows_language(), error);
        return 1;
    }
}

} // namespace mxchacha
