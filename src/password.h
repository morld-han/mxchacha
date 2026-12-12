#pragma once

#include "secure_memory.h"

namespace mxchacha {

inline constexpr size_t MAX_PASSWORD_UNITS = 4094;

SecurePassword password_from_utf16(const wchar_t* text, size_t length);

} // namespace mxchacha
