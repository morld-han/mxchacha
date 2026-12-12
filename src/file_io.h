#pragma once

#include "win32.h"

#include <cstddef>
#include <filesystem>

namespace mxchacha {

// Read-only input with Win32 sharing restrictions.
class InputFile {
public:
    explicit InputFile(const std::filesystem::path& path);
    ~InputFile();

    InputFile(const InputFile&) = delete;
    InputFile& operator=(const InputFile&) = delete;

    // A short result means EOF. Successful short Win32 reads are retried.
    size_t read_some(unsigned char* data, size_t size);
    void read_exact(unsigned char* data, size_t size, const char* what);

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

// Windows-only secure staging file.
// - unpredictable name in the destination directory
// - CREATE_NEW + a protected DACL
// - exclusive sharing while the file is open
// - delete-pending from creation, so closing the last handle after a crash
//   removes it; commit clears delete-pending and renames by HANDLE
// - orphan cleanup is also performed at startup.
class TempFile {
public:
    explicit TempFile(const std::filesystem::path& output);
    ~TempFile();

    TempFile(const TempFile&) = delete;
    TempFile& operator=(const TempFile&) = delete;

    void write(const unsigned char* data, size_t size);
    void commit(const std::filesystem::path& output);

private:
    std::filesystem::path path;
    HANDLE handle = INVALID_HANDLE_VALUE;
    bool committed = false;
};

void validate_paths(const std::filesystem::path& input_path,
                    const std::filesystem::path& output_path);
void cleanup_orphan_temp_files(const std::filesystem::path& output);

} // namespace mxchacha
