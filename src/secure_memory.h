#pragma once

#include "messages.h"

#include <sodium.h>

#include <cstddef>
#include <stdexcept>
#include <utility>

namespace mxchacha {

using Byte = unsigned char;

// Sensitive allocations live in libsodium-managed memory. sodium_malloc()
// adds guard regions; we additionally require
// sodium_mlock() to succeed, so this build fails closed if locking is
// unavailable.
class SecureMemory {
    Byte* ptr_ = nullptr;
    size_t size_ = 0;

public:
    SecureMemory() = default;

    explicit SecureMemory(size_t size) {
        allocate(size);
    }

    void allocate(size_t size) {
        if (ptr_ || size == 0)
            throw LocalizedError(Message::memory, "Invalid secure-memory allocation");

        ptr_ = static_cast<Byte*>(sodium_malloc(size));
        if (!ptr_)
            throw LocalizedError(Message::memory, "Secure-memory allocation failed");

        size_ = size;
        if (sodium_mlock(ptr_, size_) != 0) {
            sodium_free(ptr_);
            ptr_ = nullptr;
            size_ = 0;
            throw LocalizedError(Message::memory,
                "Cannot lock sensitive memory; refusing to continue");
        }
        sodium_memzero(ptr_, size_);
    }

    SecureMemory(const SecureMemory&) = delete;
    SecureMemory& operator=(const SecureMemory&) = delete;

    SecureMemory(SecureMemory&& other) noexcept
        : ptr_(other.ptr_), size_(other.size_) {
        other.ptr_ = nullptr;
        other.size_ = 0;
    }

    SecureMemory& operator=(SecureMemory&& other) noexcept {
        if (this != &other) {
            release();
            ptr_ = other.ptr_;
            size_ = other.size_;
            other.ptr_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    ~SecureMemory() {
        release();
    }

    void release() noexcept {
        if (ptr_) {
            sodium_memzero(ptr_, size_);
            // sodium_free() also unlocks memory allocated by sodium_malloc().
            sodium_free(ptr_);
            ptr_ = nullptr;
            size_ = 0;
        }
    }

    Byte* data() noexcept { return ptr_; }
    const Byte* data() const noexcept { return ptr_; }
    size_t size() const noexcept { return size_; }
};

// The password is kept only in its UTF-8 form. The UTF-16 buffer needed by
// the console read is released as soon as the conversion has succeeded.
class SecurePassword {
    SecureMemory utf8_;
    size_t size_ = 0;

public:
    SecurePassword() = default;

    SecurePassword(SecureMemory&& utf8, size_t size)
        : utf8_(std::move(utf8)), size_(size) {}

    SecurePassword(const SecurePassword&) = delete;
    SecurePassword& operator=(const SecurePassword&) = delete;
    SecurePassword(SecurePassword&&) noexcept = default;
    SecurePassword& operator=(SecurePassword&&) noexcept = default;

    const Byte* data() const noexcept { return utf8_.data(); }
    size_t size() const noexcept { return size_; }

    void clear() noexcept {
        // Clear and release the password as soon as it is no longer needed.
        utf8_.release();
        size_ = 0;
    }
};

inline bool passwords_equal(
    const SecurePassword& a,
    const SecurePassword& b
) {
    if (a.size() != b.size() || a.size() == 0)
        return false;
    return sodium_memcmp(a.data(), b.data(), a.size()) == 0;
}

} // namespace mxchacha
