#pragma once

#include "messages.h"

namespace mxchacha {

enum class Language { en, zh, ja, count };

Language windows_language();
const wchar_t* language_name(Language language);
const wchar_t* translated(Language language, Message message);

} // namespace mxchacha
