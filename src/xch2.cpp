#include "xch2.h"
#include "messages.h"
#include "file_io.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace mxchacha {

namespace fs = std::filesystem;

namespace {

constexpr size_t BLOCK_SIZE = 1024 * 1024;

constexpr size_t SALT_SIZE = crypto_pwhash_SALTBYTES;
constexpr size_t TAG_SIZE = crypto_secretstream_xchacha20poly1305_ABYTES;

constexpr size_t MAX_CIPHER_SIZE =
    BLOCK_SIZE + TAG_SIZE;

constexpr size_t AAD_SIZE =
    FILE_HEADER_SIZE + 4;

using Aad = std::array<Byte, AAD_SIZE>;

struct SodiumKey {
    SecureMemory memory;

    SodiumKey()
        : memory(crypto_secretstream_xchacha20poly1305_KEYBYTES) {}

    Byte* data() noexcept { return memory.data(); }
    const Byte* data() const noexcept { return memory.data(); }
    size_t size() const noexcept { return memory.size(); }

    // Drop the key as soon as the stream state owns its own copy.
    void release() noexcept { memory.release(); }
};

using StreamState = crypto_secretstream_xchacha20poly1305_state;

class SecureStreamState {
    SecureMemory memory_;

public:
    // SecureMemory::allocate() already zeroes the block.
    SecureStreamState() : memory_(sizeof(StreamState)) {}

    StreamState* get() noexcept {
        return reinterpret_cast<StreamState*>(memory_.data());
    }
};

// Plaintext buffers are wiped before their heap storage is released. They are
// deliberately not locked: about 3 MiB of VirtualLock would exceed the default
// minimum working set, and the fail-closed mlock policy would then refuse every
// run unless the process raised its quota first.
class PlainBuffer {
    std::vector<Byte> bytes_;

public:
    explicit PlainBuffer(size_t size) : bytes_(size) {}
    ~PlainBuffer() { wipe(); }

    PlainBuffer(const PlainBuffer&) = delete;
    PlainBuffer& operator=(const PlainBuffer&) = delete;
    PlainBuffer(PlainBuffer&&) = delete;
    PlainBuffer& operator=(PlainBuffer&&) = delete;

    Byte* data() noexcept { return bytes_.data(); }
    size_t size() const noexcept { return bytes_.size(); }
    void swap(PlainBuffer& other) noexcept { bytes_.swap(other.bytes_); }

    void wipe() noexcept {
        if (!bytes_.empty())
            sodium_memzero(bytes_.data(), bytes_.size());
    }
};

void check_sodium(int result, const char* message, Message key = Message::crypto) {
    if (result != 0)
        throw LocalizedError(key, message);
}

void derive_key(
    SecurePassword& password,
    const Byte* salt,
    SodiumKey& key
) {
    constexpr unsigned long long OPSLIMIT = 3;
    constexpr size_t MEMLIMIT = 256ULL * 1024 * 1024;

    const int result = crypto_pwhash(
        key.data(),
        key.size(),
        reinterpret_cast<const char*>(password.data()),
        static_cast<unsigned long long>(password.size()),
        salt,
        OPSLIMIT,
        MEMLIMIT,
        crypto_pwhash_ALG_ARGON2ID13
    );

    // crypto_pwhash() has consumed the password. Wipe and release it now,
    // before any file encryption/decryption work begins.
    password.clear();

    check_sodium(result, "Argon2id key derivation failed");
}

void make_aad(
    Aad& aad,
    const FileHeader& header,
    const Byte length_bytes[4]
) {
    std::memcpy(aad.data(), header.data(), header.size());
    std::memcpy(
        aad.data() + header.size(),
        length_bytes,
        4
    );
}

void encode_u32_le(uint32_t value, Byte out[4]) {
    out[0] = static_cast<Byte>(value);
    out[1] = static_cast<Byte>(value >> 8);
    out[2] = static_cast<Byte>(value >> 16);
    out[3] = static_cast<Byte>(value >> 24);
}

uint32_t decode_u32_le(const Byte in[4]) {
    return
        static_cast<uint32_t>(in[0]) |
        (static_cast<uint32_t>(in[1]) << 8) |
        (static_cast<uint32_t>(in[2]) << 16) |
        (static_cast<uint32_t>(in[3]) << 24);
}

} // namespace

FileHeader read_xch2_header(InputFile& input) {
    FileHeader header{};
    input.read_exact(header.data(), header.size(), "the XCH2 file header");
    if (std::memcmp(header.data(), "XCH2", 4) != 0)
        throw LocalizedError(Message::invalid_header, "Invalid XCH2 file header");
    return header;
}

void encrypt_file(
    InputFile& in,
    const fs::path& output_path,
    TempFile& temp,
    SecurePassword& password
) {
    FileHeader header{};
    std::memcpy(header.data(), "XCH2", 4);

    Byte* salt = header.data() + 4;
    Byte* stream_header = salt + SALT_SIZE;

    randombytes_buf(salt, SALT_SIZE);

    SodiumKey key;
    derive_key(password, salt, key);

    SecureStreamState state;

    check_sodium(
        crypto_secretstream_xchacha20poly1305_init_push(
            state.get(),
            stream_header,
            key.data()
        ),
        "Secretstream initialization failed"
    );

    // The stream state holds its own copy of the key.
    key.release();

    temp.write(header.data(), header.size());

    PlainBuffer current(BLOCK_SIZE);
    PlainBuffer next(BLOCK_SIZE);
    std::vector<Byte> cipher(MAX_CIPHER_SIZE);

    size_t current_size = in.read_some(current.data(), current.size());

    while (true) {
        size_t next_size = 0;

        if (current_size != 0)
            next_size = in.read_some(next.data(), next.size());

        const bool is_final = (next_size == 0);

        // read_some() returns less than a full block only after a zero-byte
        // read, so a non-final short block means the input grew after that EOF
        // was observed. Never emit a MESSAGE record smaller than BLOCK_SIZE.
        if (!is_final && current_size != BLOCK_SIZE) {
            throw LocalizedError(Message::input_read,
                "Input file grew while it was being encrypted");
        }

        const unsigned char tag = is_final
            ? crypto_secretstream_xchacha20poly1305_TAG_FINAL
            : crypto_secretstream_xchacha20poly1305_TAG_MESSAGE;

        // Ciphertext size is plaintext size + 17 bytes.
        const uint32_t expected_cipher_size =
            static_cast<uint32_t>(current_size + TAG_SIZE);

        Byte length_bytes[4];
        encode_u32_le(expected_cipher_size, length_bytes);

        Aad aad;
        make_aad(aad, header, length_bytes);

        unsigned long long cipher_size = 0;

        check_sodium(
            crypto_secretstream_xchacha20poly1305_push(
                state.get(),
                cipher.data(),
                &cipher_size,
                current.data(),
                static_cast<unsigned long long>(current_size),
                aad.data(),
                aad.size(),
                tag
            ),
            "Secretstream encryption failed"
        );

        if (cipher_size != expected_cipher_size)
            throw LocalizedError(Message::crypto, "Unexpected ciphertext size");

        temp.write(length_bytes, sizeof(length_bytes));
        temp.write(cipher.data(), static_cast<size_t>(cipher_size));

        if (is_final)
            break;

        current.swap(next);
        current_size = next_size;
    }

    temp.commit(output_path);
}

void decrypt_file(
    InputFile& in,
    const FileHeader& header,
    const fs::path& output_path,
    TempFile& temp,
    SecurePassword& password
) {
    const Byte* salt = header.data() + 4;
    const Byte* stream_header = salt + SALT_SIZE;

    SodiumKey key;
    derive_key(password, salt, key);

    SecureStreamState state;

    check_sodium(
        crypto_secretstream_xchacha20poly1305_init_pull(
            state.get(),
            stream_header,
            key.data()
        ),
        "Secretstream initialization failed"
    );

    key.release();

    std::vector<Byte> cipher(MAX_CIPHER_SIZE);
    PlainBuffer plain(BLOCK_SIZE);

    bool saw_final = false;

    while (true) {
        Byte length_bytes[4];

        // End of file is decided solely by read_some() returning zero bytes;
        // a partial length is a truncated file, not EOF.
        const size_t length_read =
            in.read_some(length_bytes, sizeof(length_bytes));
        if (length_read == 0)
            throw LocalizedError(Message::incomplete_data, "Missing FINAL record");
        if (length_read != sizeof(length_bytes)) {
            throw LocalizedError(Message::incomplete_data,
                "Unexpected end of file while reading the record length "
                "(expected 4 bytes, got " + std::to_string(length_read) + ")");
        }

        const uint32_t cipher_size = decode_u32_le(length_bytes);

        if (cipher_size < TAG_SIZE ||
            static_cast<size_t>(cipher_size) > MAX_CIPHER_SIZE) {
            throw LocalizedError(Message::invalid_data, "Invalid record length");
        }

        in.read_exact(cipher.data(), cipher_size, "the encrypted record");

        Aad aad;
        make_aad(aad, header, length_bytes);

        unsigned long long plain_size = 0;
        unsigned char tag = 0;

        check_sodium(
            crypto_secretstream_xchacha20poly1305_pull(
                state.get(),
                plain.data(),
                &plain_size,
                &tag,
                cipher.data(),
                cipher_size,
                aad.data(),
                aad.size()
            ),
            "Authentication failed: wrong password or damaged file",
            Message::authentication
        );

        if (tag == crypto_secretstream_xchacha20poly1305_TAG_MESSAGE) {
            if (plain_size != BLOCK_SIZE)
                throw LocalizedError(Message::invalid_data, "Invalid MESSAGE block size");
        } else if (
            tag == crypto_secretstream_xchacha20poly1305_TAG_FINAL
        ) {
            // An empty FINAL after MESSAGE records is accepted. This encryptor
            // never emits it (an empty file is a single empty FINAL), but an
            // older writer could, and accepting it is harmless: forging one
            // requires the key.
            if (plain_size > BLOCK_SIZE)
                throw LocalizedError(Message::invalid_data, "Invalid FINAL block size");

            saw_final = true;
        } else {
            throw LocalizedError(Message::invalid_data, "Unexpected Secretstream tag");
        }

        if (plain_size != 0)
            temp.write(plain.data(), static_cast<size_t>(plain_size));

        if (saw_final) {
            // FINAL must be the last record: the next read must hit EOF.
            Byte trailing = 0;
            if (in.read_some(&trailing, 1) != 0)
                throw LocalizedError(Message::invalid_data,
                    "Unexpected data after FINAL record");
            break;
        }
    }

    temp.commit(output_path);
}

} // namespace mxchacha
