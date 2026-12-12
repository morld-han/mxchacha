#include "file_operation.h"

namespace mxchacha {

namespace fs = std::filesystem;

namespace {

InputFile prepare_input(const fs::path& input, const fs::path& output) {
    validate_paths(input, output);
    cleanup_orphan_temp_files(output);
    return InputFile(input);
}

} // namespace

FileOperation::FileOperation(const fs::path& input, const fs::path& output, Mode mode)
    : output_(output),
      mode_(mode),
      input_(prepare_input(input, output_)),
      header_(mode_ == Mode::decrypt ? read_xch2_header(input_) : FileHeader{}),
      temp_(output_) {}

void FileOperation::run(SecurePassword& password) {
    if (mode_ == Mode::encrypt)
        encrypt_file(input_, output_, temp_, password);
    else
        decrypt_file(input_, header_, output_, temp_, password);
}

} // namespace mxchacha
