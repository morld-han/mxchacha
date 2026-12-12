#pragma once

#include "secure_memory.h"

namespace mxchacha {

SecurePassword get_password(const wchar_t* prompt);

} // namespace mxchacha
