#include "file_io.h"
#include "messages.h"

#include <sodium.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <cwchar>
#include <stdexcept>
#include <vector>

#include <aclapi.h>
#include <sddl.h>

namespace xchacha {

namespace fs = std::filesystem;

namespace {

using Byte = unsigned char;

// Fills `size` bytes unless the raw reader reports end of file. A successful
// short read is *not* end of file: only a zero-byte result is. The raw reader
// returns the byte count, returns 0 at EOF and throws on error.

template <typename RawRead>
size_t read_full(RawRead& raw_read, Byte* data, size_t size) {
    size_t total = 0;
    while (total < size) {
        const size_t got = raw_read(data + total, size - total);
        if (got == 0)
            break; // genuine end of file, not a short read
        total += got;
    }
    return total;
}

fs::path output_directory(const fs::path& output) {
    fs::path parent = output.parent_path();
    if (parent.empty())
        parent = fs::current_path();
    return parent;
}

constexpr wchar_t STAGING_PREFIX[] = L".xch2-tmp-";

std::wstring random_suffix() {
    std::array<Byte, 16> random{};
    randombytes_buf(random.data(), random.size());
    constexpr wchar_t HEX[] = L"0123456789abcdef";
    std::wstring out;
    out.reserve(random.size() * 2);
    for (Byte b : random) {
        out.push_back(HEX[b >> 4]);
        out.push_back(HEX[b & 0x0f]);
    }
    sodium_memzero(random.data(), random.size());
    return out;
}

void set_delete_disposition(HANDLE h, bool remove) {
    FILE_DISPOSITION_INFO info{};
    info.DeleteFile = remove ? TRUE : FALSE;
    if (!SetFileInformationByHandle(
            h, FileDispositionInfo, &info, sizeof(info))) {
        throw LocalizedError(Message::output_write,
            "Cannot update temporary-file delete disposition (Win32 error " +
            std::to_string(GetLastError()) + ")");
    }
}

// Orphan-cleanup ownership verification.
//
// A matching file name and "not a directory, not a reparse point" are not proof
// that this program created the file: anyone who can write to the destination
// directory can create a file with that name. Deleting by name alone could
// therefore destroy another account's file on a shared volume (or be baited
// into deleting something this program does not own).
//
// Before anything is deleted, the opened file must additionally:
//   * be owned by this process token's owner or user SID,
//   * carry a protected DACL consisting of exactly two ACCESS_ALLOWED ACEs:
//     FILE_ALL_ACCESS for SYSTEM and FILE_ALL_ACCESS for OWNER RIGHTS - the
//     DACL TempFile creates ("D:P(A;;FA;;;SY)(A;;FA;;;OW)"),
//   * have exactly one hard link (a freshly created staging file never has
//     more; a second name means someone else linked to it).
//
// If any check cannot be performed, the file is skipped. If even this process's
// own SIDs cannot be read, the whole cleanup is skipped.
//
// Limits: this proves the file's security metadata is *consistent* with this
// program's staging files. It does not prove authorship. A process running as
// the same Windows user can create an identical file; a process running as an
// administrator can too. Against other unprivileged users it does hold, because
// they cannot set the owner of a file they create and cannot make the DACL
// theirs. See SECURITY-FIXES.md.

struct CleanupSecurityContext {
    std::vector<Byte> token_owner;
    std::vector<Byte> token_user;
    std::vector<Byte> system_sid;
    std::vector<Byte> owner_rights_sid;
    bool ready = false;

    PSID owner() { return reinterpret_cast<PSID>(token_owner.data()); }
    PSID user() { return reinterpret_cast<PSID>(token_user.data()); }
    PSID system() { return reinterpret_cast<PSID>(system_sid.data()); }
    PSID owner_rights() { return reinterpret_cast<PSID>(owner_rights_sid.data()); }
};

// Copies a SID owned by the token information buffer into `out`.
bool token_sid(TOKEN_INFORMATION_CLASS kind, std::vector<Byte>& out) {
    HANDLE token = INVALID_HANDLE_VALUE;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;

    bool ok = false;
    DWORD needed = 0;
    if (!GetTokenInformation(token, kind, nullptr, 0, &needed) &&
        GetLastError() == ERROR_INSUFFICIENT_BUFFER && needed != 0) {
        std::vector<Byte> buffer(needed);
        if (GetTokenInformation(token, kind, buffer.data(), needed, &needed)) {
            PSID sid = (kind == TokenOwner)
                ? reinterpret_cast<TOKEN_OWNER*>(buffer.data())->Owner
                : reinterpret_cast<TOKEN_USER*>(buffer.data())->User.Sid;
            if (sid && IsValidSid(sid)) {
                const DWORD length = GetLengthSid(sid);
                out.assign(
                    reinterpret_cast<const Byte*>(sid),
                    reinterpret_cast<const Byte*>(sid) + length);
                ok = true;
            }
        }
    }
    CloseHandle(token);
    return ok;
}

bool string_sid(const wchar_t* text, std::vector<Byte>& out) {
    PSID sid = nullptr;
    if (!ConvertStringSidToSidW(text, &sid))
        return false;

    bool ok = false;
    if (IsValidSid(sid)) {
        const DWORD length = GetLengthSid(sid);
        out.assign(
            reinterpret_cast<const Byte*>(sid),
            reinterpret_cast<const Byte*>(sid) + length);
        ok = true;
    }
    LocalFree(sid);
    return ok;
}

CleanupSecurityContext make_cleanup_security_context() {
    CleanupSecurityContext context;
    const bool ok =
        token_sid(TokenOwner, context.token_owner) &&
        token_sid(TokenUser, context.token_user) &&
        string_sid(L"S-1-5-18", context.system_sid) &&
        string_sid(L"S-1-3-4", context.owner_rights_sid);
    context.ready = ok;
    return context;
}

bool sid_matches_process(PSID sid, CleanupSecurityContext& context) {
    if (!sid || !IsValidSid(sid))
        return false;
    // New files are created with the token's default owner, which for an
    // elevated administrator token is the Administrators group rather than the
    // user SID. Accept either, so staging files written at both elevation
    // levels are recognised - and only those.
    return EqualSid(sid, context.owner()) || EqualSid(sid, context.user());
}

// The staging-file DACL is protected ("D:P") and contains exactly one
// FILE_ALL_ACCESS ACE for SYSTEM and one for OWNER RIGHTS, both non-inherited.
// Anything else (extra ACEs, inheritance, a permissive "Everyone" entry) means
// the file is not the shape this program creates.
bool dacl_matches_staging(
    CleanupSecurityContext& context,
    PSECURITY_DESCRIPTOR descriptor,
    PACL dacl
) {
    if (!descriptor || !dacl || !IsValidAcl(dacl))
        return false;

    SECURITY_DESCRIPTOR_CONTROL control = 0;
    DWORD revision = 0;
    if (!GetSecurityDescriptorControl(descriptor, &control, &revision))
        return false;
    if (!(control & SE_DACL_PRESENT) || !(control & SE_DACL_PROTECTED))
        return false;

    ACL_SIZE_INFORMATION info{};
    if (!GetAclInformation(dacl, &info, sizeof(info), AclSizeInformation))
        return false;
    if (info.AceCount != 2)
        return false;

    bool saw_system = false;
    bool saw_owner_rights = false;

    for (DWORD index = 0; index < info.AceCount; ++index) {
        void* raw = nullptr;
        if (!GetAce(dacl, index, &raw))
            return false;

        const auto* header = static_cast<const ACE_HEADER*>(raw);
        if (header->AceType != ACCESS_ALLOWED_ACE_TYPE || header->AceFlags != 0)
            return false;

        auto* ace = static_cast<ACCESS_ALLOWED_ACE*>(raw);
        if (ace->Mask != FILE_ALL_ACCESS)
            return false;

        PSID ace_sid = reinterpret_cast<PSID>(&ace->SidStart);
        if (!saw_system && EqualSid(ace_sid, context.system())) {
            saw_system = true;
        } else if (!saw_owner_rights && EqualSid(ace_sid, context.owner_rights())) {
            saw_owner_rights = true;
        } else {
            return false; // duplicate or unexpected trustee
        }
    }

    return saw_system && saw_owner_rights;
}

bool staging_file_security_matches(
    HANDLE handle,
    CleanupSecurityContext& context
) {
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;

    const DWORD status = GetSecurityInfo(
        handle,
        SE_FILE_OBJECT,
        OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION,
        &owner, nullptr, &dacl, nullptr, &descriptor);
    if (status != ERROR_SUCCESS)
        return false;

    bool matches = false;
    if (sid_matches_process(owner, context) &&
        dacl_matches_staging(context, descriptor, dacl)) {
        FILE_STANDARD_INFO standard{};
        if (GetFileInformationByHandleEx(
                handle, FileStandardInfo, &standard, sizeof(standard))) {
            matches = standard.NumberOfLinks == 1;
        }
    }

    LocalFree(descriptor);
    return matches;
}

} // namespace

// Read-only input backed by a Win32 handle. Opening with FILE_SHARE_READ only
// (instead of std::ifstream's permissive sharing) keeps another process from
// modifying the input while it is being encrypted, and gives precise Win32
// error codes. End of file is decided in exactly one place: a read that
// returns zero bytes.
InputFile::InputFile(const fs::path& path) {
    handle_ = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (handle_ == INVALID_HANDLE_VALUE) {
        throw LocalizedError(Message::input_read,
            win32_error("Cannot open input file", GetLastError()));
    }
}

InputFile::~InputFile() {
    if (handle_ != INVALID_HANDLE_VALUE)
        CloseHandle(handle_);
}

size_t InputFile::read_some(unsigned char* data, size_t size) {
    auto raw_read = [this](unsigned char* out, size_t want) -> size_t {
        const DWORD part = static_cast<DWORD>(
            (std::min)(want, static_cast<size_t>(1) << 20));
        DWORD got = 0;
        if (!ReadFile(handle_, out, part, &got, nullptr)) {
            const DWORD err = GetLastError();
            if (err == ERROR_HANDLE_EOF)
                return 0;
            throw LocalizedError(Message::input_read,
                win32_error("Input file read error", err));
        }
        return static_cast<size_t>(got);
    };
    return read_full(raw_read, data, size);
}

void InputFile::read_exact(unsigned char* data, size_t size, const char* what) {
    const size_t got = read_some(data, size);
    if (got != size) {
        throw LocalizedError(Message::incomplete_data,
            std::string("Unexpected end of file while reading ") + what +
            " (expected " + std::to_string(size) + " bytes, got " +
            std::to_string(got) + ")");
    }
}

TempFile::TempFile(const fs::path& output) {
    const fs::path parent = output_directory(output);

    // The DACL grants full access only to SYSTEM and the file owner.
    // The owner is the account creating this file.
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:P(A;;FA;;;SY)(A;;FA;;;OW)",
            SDDL_REVISION_1, &sd, nullptr)) {
        throw LocalizedError(Message::output_write,
            "Cannot create temporary-file security descriptor (Win32 error " +
            std::to_string(GetLastError()) + ")");
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = sd;
    sa.bInheritHandle = FALSE;

    try {
        // CREATE_NEW is atomic: an existing path is never opened or truncated.
        for (int attempt = 0; attempt < 32; ++attempt) {
            path = parent / (std::wstring(STAGING_PREFIX) + random_suffix() + L".tmp");
            handle = CreateFileW(
                path.c_str(),
                GENERIC_WRITE | DELETE | FILE_READ_ATTRIBUTES,
                0,                  // no other process can open/replace it
                &sa,
                CREATE_NEW,
                FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY |
                    FILE_FLAG_OPEN_REPARSE_POINT,
                nullptr);

            if (handle != INVALID_HANDLE_VALUE)
                break;

            const DWORD err = GetLastError();
            if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) {
                throw LocalizedError(Message::output_write,
                    "Cannot create exclusive temporary file (Win32 error " +
                    std::to_string(err) + ")");
            }
        }

        if (handle == INVALID_HANDLE_VALUE) {
            throw LocalizedError(Message::output_write,
                "Cannot allocate a unique temporary filename");
        }

        // If the process is terminated abruptly, closing this handle
        // causes Windows to delete the staging file.
        set_delete_disposition(handle, true);
    } catch (...) {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
            handle = INVALID_HANDLE_VALUE;
            // Best effort: the file was created but is not yet
            // delete-pending, and it would otherwise linger until the next
            // startup cleanup.
            if (!path.empty())
                DeleteFileW(path.c_str());
        }
        LocalFree(sd);
        throw;
    }

    LocalFree(sd);
}

TempFile::~TempFile() {
    if (handle != INVALID_HANDLE_VALUE) {
        if (!committed) {
            FILE_DISPOSITION_INFO info{};
            info.DeleteFile = TRUE;
            SetFileInformationByHandle(
                handle, FileDispositionInfo, &info, sizeof(info));
        }
        CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
    }
}

void TempFile::write(const unsigned char* data, size_t size) {
    while (size != 0) {
        const DWORD part = static_cast<DWORD>(
            size > 0x7fffffffU ? 0x7fffffffU : size);
        DWORD written = 0;
        if (!WriteFile(handle, data, part, &written, nullptr) ||
            written == 0) {
            throw LocalizedError(Message::output_write,
                "Temporary file write error (Win32 error " +
                std::to_string(GetLastError()) + ")");
        }
        data += written;
        size -= written;
    }
}

void TempFile::commit(const fs::path& output) {
    if (handle == INVALID_HANDLE_VALUE)
        throw LocalizedError(Message::output_write, "Temporary file handle is not open");

    if (!FlushFileBuffers(handle)) {
        throw LocalizedError(Message::output_write,
            "Temporary file flush error (Win32 error " +
            std::to_string(GetLastError()) + ")");
    }

    // Use the documented Win32 same-volume rename form: RootDirectory is
    // NULL and FileName is the full absolute destination path. Some Windows
    // builds reject a non-NULL RootDirectory in SetFileInformationByHandle
    // with ERROR_INVALID_PARAMETER even when the relative-name form appears
    // to match the FILE_RENAME_INFO documentation.
    fs::path absolute_output = fs::absolute(output).lexically_normal();
    absolute_output.make_preferred();
    const std::wstring target_name = absolute_output.native();
    if (target_name.empty()) {
        throw LocalizedError(Message::output_path, "Invalid output filename");
    }

    // FILE_RENAME_INFO is variable-length. Keep a trailing NUL in storage;
    // FileNameLength counts only the UTF-16 path bytes, not that terminator.
    const size_t name_bytes = target_name.size() * sizeof(WCHAR);
    const size_t buffer_bytes =
        offsetof(FILE_RENAME_INFO, FileName) + name_bytes + sizeof(WCHAR);
    std::vector<Byte> storage(buffer_bytes, 0);
    auto* info = reinterpret_cast<FILE_RENAME_INFO*>(storage.data());
    info->ReplaceIfExists = FALSE;
    info->RootDirectory = nullptr;
    info->FileNameLength = static_cast<DWORD>(name_bytes);
    std::memcpy(info->FileName, target_name.c_str(), name_bytes + sizeof(WCHAR));

    // Do not let the staging-only HIDDEN/TEMPORARY attributes leak into
    // the final user-visible output file. Clear only the bits this program
    // set: FILE_ATTRIBUTE_NORMAL would also drop ARCHIVE (used by backup
    // tools) and inherited attributes such as NOT_CONTENT_INDEXED.
    FILE_BASIC_INFO basic{};
    if (!GetFileInformationByHandleEx(
            handle, FileBasicInfo, &basic, sizeof(basic))) {
        const DWORD err = GetLastError();
        throw LocalizedError(Message::output_write,
            "Cannot read staging-file attributes (Win32 error " +
            std::to_string(err) + ")");
    }
    basic.FileAttributes &= ~static_cast<DWORD>(
        FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY);
    if (basic.FileAttributes == 0)
        basic.FileAttributes = FILE_ATTRIBUTE_NORMAL;
    if (!SetFileInformationByHandle(
            handle, FileBasicInfo, &basic, sizeof(basic))) {
        const DWORD err = GetLastError();
        throw LocalizedError(Message::output_write,
            "Cannot normalize staging-file attributes (Win32 error " +
            std::to_string(err) + ")");
    }

    // Clear delete-pending only immediately before rename. If the rename
    // fails, restore delete-pending so closing the staging handle deletes it.
    set_delete_disposition(handle, false);

    const BOOL renamed = SetFileInformationByHandle(
        handle, FileRenameInfo, info, static_cast<DWORD>(buffer_bytes));
    const DWORD rename_error = renamed ? ERROR_SUCCESS : GetLastError();

    if (!renamed) {
        FILE_DISPOSITION_INFO del{};
        del.DeleteFile = TRUE;
        SetFileInformationByHandle(
            handle, FileDispositionInfo, &del, sizeof(del));

        std::string message = win32_error(
            "Cannot atomically commit output without overwriting",
            rename_error);
        if (rename_error == ERROR_ALREADY_EXISTS ||
            rename_error == ERROR_FILE_EXISTS) {
            message += "; the output file already exists";
        } else if (rename_error == ERROR_ACCESS_DENIED) {
            message +=
                "; the output file exists or the destination is not writable";
        }
        const bool exists = rename_error == ERROR_ALREADY_EXISTS ||
                            rename_error == ERROR_FILE_EXISTS;
        throw LocalizedError(exists ? Message::output_exists : Message::output_write, message);
    }

    committed = true;
    CloseHandle(handle);
    handle = INVALID_HANDLE_VALUE;
}

void validate_paths(const fs::path& input_path, const fs::path& output_path) {
    if (output_path.filename().empty())
        throw LocalizedError(Message::output_path, "Output path must name a file");

    // Some standard libraries report "no such file" through the error_code
    // even though "not found" is the expected answer here, so that one
    // condition is cleared explicitly instead of aborting the run.
    std::error_code ec;

    const fs::file_status input_status = fs::status(input_path, ec);
    if (ec == std::errc::no_such_file_or_directory)
        ec.clear();
    if (ec)
        throw LocalizedError(Message::input_path,
            "Cannot inspect the input path: " + ec.message());
    if (!fs::exists(input_status))
        throw LocalizedError(Message::input_missing, "Input file does not exist");
    if (!fs::is_regular_file(input_status))
        throw LocalizedError(Message::input_type, "Input is not a regular file");

    // C5: symlink_status() also rejects a dangling symbolic link at the
    // destination, which fs::exists() would have passed.
    const fs::file_status output_status =
        fs::symlink_status(output_path, ec);
    if (ec == std::errc::no_such_file_or_directory)
        ec.clear();
    if (ec)
        throw LocalizedError(Message::output_path,
            "Cannot inspect the output path: " + ec.message());
    if (fs::exists(output_status))
        throw LocalizedError(Message::output_exists, "Output file already exists");

    const fs::path out_dir = output_directory(output_path);
    ec.clear();
    const bool out_dir_exists = fs::is_directory(out_dir, ec);
    if (ec == std::errc::no_such_file_or_directory)
        ec.clear();
    if (ec)
        throw LocalizedError(Message::output_path,
            "Cannot inspect the output directory: " + ec.message());
    if (!out_dir_exists)
        throw LocalizedError(Message::output_directory, "Output directory does not exist");
}

// An active staging file is opened with share-mode 0, so this routine cannot
// acquire it and will safely skip it. Deletion happens on the verified handle,
// so a path swap between the checks and the delete cannot redirect it to a
// different object.
void cleanup_orphan_temp_files(const fs::path& output) {
    const fs::path parent = output_directory(output);

    std::error_code ec;
    if (!fs::is_directory(parent, ec) || ec)
        return;

    CleanupSecurityContext security = make_cleanup_security_context();
    if (!security.ready)
        return; // cannot verify ownership at all: delete nothing

    const size_t prefix_len = std::wcslen(STAGING_PREFIX);

    for (fs::directory_iterator it(parent, ec), last; !ec && it != last;
         it.increment(ec)) {
        const fs::path candidate = it->path();
        const std::wstring filename = candidate.filename().native();

        // 1. Name must match the staging pattern exactly.
        if (filename.size() != prefix_len + 32 + 4 ||
            filename.compare(0, prefix_len, STAGING_PREFIX) != 0 ||
            filename.compare(filename.size() - 4, 4, L".tmp") != 0) {
            continue;
        }
        bool valid_random_name = true;
        for (size_t i = prefix_len; i < prefix_len + 32; ++i) {
            const wchar_t c = filename[i];
            if (!((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f'))) {
                valid_random_name = false;
                break;
            }
        }
        if (!valid_random_name)
            continue;

        // 2. Open exclusively. An active staging file holds the name with share
        //    mode 0, so it cannot be acquired here and is left alone.
        HANDLE h = CreateFileW(
            candidate.c_str(),
            DELETE | READ_CONTROL | FILE_READ_ATTRIBUTES,
            0,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OPEN_REPARSE_POINT,
            nullptr);
        if (h == INVALID_HANDLE_VALUE)
            continue; // active, inaccessible, or gone

        bool removable = false;
        FILE_ATTRIBUTE_TAG_INFO tag{};
        if (GetFileInformationByHandleEx(
                h, FileAttributeTagInfo, &tag, sizeof(tag)) &&
            !(tag.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            !(tag.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            // 3. Owner, DACL and hard-link checks.
            removable = staging_file_security_matches(h, security);
        }

        if (removable) {
            FILE_DISPOSITION_INFO del{};
            del.DeleteFile = TRUE;
            SetFileInformationByHandle(h, FileDispositionInfo, &del, sizeof(del));
        }
        CloseHandle(h);
    }
}

} // namespace xchacha
