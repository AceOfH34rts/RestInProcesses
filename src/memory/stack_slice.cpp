#include "ripcord/memory/stack_slice.hpp"

#include <windows.h>

#include <cstdint>

namespace ripcord {

StackSlice::StackSlice(StackSlice&& other) noexcept : base_(other.base_), size_(other.size_) {
    other.base_ = nullptr;
    other.size_ = 0;
}

StackSlice& StackSlice::operator=(StackSlice&& other) noexcept {
    if (this != &other) {
        reset();
        base_ = other.base_;
        size_ = other.size_;
        other.base_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

StackSlice::~StackSlice() {
    reset();
}

bool StackSlice::reserve(std::size_t bytes) {
    if (bytes < 0x1000) {
        bytes = 0x1000;
    }

    void* region = VirtualAlloc(nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!region) {
        return false;
    }

    base_ = region;
    size_ = bytes;
    return true;
}

void* StackSlice::plant_return(void* target) {
    if (!base_) {
        return nullptr;
    }

    std::uintptr_t top = reinterpret_cast<std::uintptr_t>(base_) + size_;
    top &= ~static_cast<std::uintptr_t>(0xF);

    // The slot sits 16 bytes below the aligned top. When the payload `ret`s,
    // RSP becomes top - 8, so the shim is entered with RSP % 16 == 8, exactly
    // what a normal call leaves behind for the Microsoft x64 ABI.
    const std::uintptr_t slot = top - 0x10;
    *reinterpret_cast<void**>(slot) = target;
    return reinterpret_cast<void*>(slot);
}

void StackSlice::reset() noexcept {
    if (base_) {
        VirtualFree(base_, 0, MEM_RELEASE);
        base_ = nullptr;
        size_ = 0;
    }
}

} // namespace ripcord
