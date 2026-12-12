#pragma once

#include <stdexcept>
#include <string>

namespace mxchacha {

enum class Message {
    empty, title, language, input, output, browse, save, operation, encrypt,
    decrypt, password, confirm, start, close, working, encrypted, decrypted, failed,
    open_title, save_title, file_name, open, save_file,
    file_dialog, window, sodium, password_empty, password_length, password_invalid,
    password_read, password_mismatch, start_failed, memory, input_path, input_missing,
    input_type, input_read, output_path, output_exists, output_directory, output_write,
    invalid_header, incomplete_data, invalid_data, authentication, crypto,
    count
};

class LocalizedError : public std::runtime_error {
public:
    explicit LocalizedError(Message message, const std::string& detail = {})
        : std::runtime_error(detail), message(message) {}

    const Message message;
};

} // namespace mxchacha
