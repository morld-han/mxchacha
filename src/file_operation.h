#pragma once

#include "file_io.h"
#include "xch2.h"

namespace mxchacha {

enum class Mode { encrypt, decrypt };

class FileOperation {
public:
    FileOperation(const std::filesystem::path& input,
                  const std::filesystem::path& output, Mode mode);

    void run(SecurePassword& password);

private:
    std::filesystem::path output_;
    Mode mode_;
    InputFile input_;
    FileHeader header_;
    TempFile temp_;
};

} // namespace mxchacha
