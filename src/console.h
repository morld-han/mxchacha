#pragma once

#include "secure_memory.h"

namespace xchacha {

SecurePassword get_password(const wchar_t* prompt);

} // namespace xchacha
