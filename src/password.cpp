#include "password.h"
#include "win32.h"

namespace mxchacha {

SecurePassword password_from_utf16(const wchar_t* text, size_t length) {
    if (length > MAX_PASSWORD_UNITS)
        throw LocalizedError(Message::password_length,
            "Password is too long (maximum 4094 UTF-16 code units)");
    if (length == 0)
        throw LocalizedError(Message::password_empty, "Password cannot be empty");

    const int units = static_cast<int>(length);
    const int needed = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, text, units, nullptr, 0, nullptr, nullptr);
    if (needed <= 0)
        throw LocalizedError(Message::password_invalid, "Password contains invalid UTF-16");

    SecureMemory utf8(static_cast<size_t>(needed) + 1);
    const int converted = WideCharToMultiByte(
        CP_UTF8, WC_ERR_INVALID_CHARS, text, units,
        reinterpret_cast<char*>(utf8.data()), needed, nullptr, nullptr);
    if (converted != needed)
        throw LocalizedError(Message::password_invalid, "Password UTF-8 conversion failed");

    return SecurePassword(std::move(utf8), static_cast<size_t>(needed));
}

} // namespace mxchacha
