#pragma once

#include "secure_memory.h"

#include <array>
#include <filesystem>

namespace mxchacha {

class InputFile;
class TempFile;

inline constexpr size_t FILE_HEADER_SIZE =
    4 + crypto_pwhash_SALTBYTES + crypto_secretstream_xchacha20poly1305_HEADERBYTES;

using FileHeader = std::array<Byte, FILE_HEADER_SIZE>;

FileHeader read_xch2_header(InputFile& input);

void encrypt_file(
    InputFile& in,
    const std::filesystem::path& output_path,
    TempFile& temp,
    SecurePassword& password
);

void decrypt_file(
    InputFile& in,
    const FileHeader& header,
    const std::filesystem::path& output_path,
    TempFile& temp,
    SecurePassword& password
);

} // namespace mxchacha
