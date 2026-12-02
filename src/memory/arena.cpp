#include "ripcord/memory/arena.hpp"

#include <windows.h>

#include <cstring>

namespace ripcord {

ExecutableArena::ExecutableArena(ExecutableArena&& other) noexcept
    : base_(other.base_), size_(other.size_) {
    other.base_ = nullptr;
    other.size_ = 0;
}

ExecutableArena& ExecutableArena::operator=(ExecutableArena&& other) noexcept {
    if (this != &other) {
        reset();
        base_ = other.base_;
        size_ = other.size_;
        other.base_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

ExecutableArena::~ExecutableArena() {
    reset();
}

bool ExecutableArena::stage(const void* bytes, std::size_t size) {
    if (!bytes || size == 0) {
        return false;
    }

    void* region = VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!region) {
        return false;
    }

    std::memcpy(region, bytes, size);

    DWORD previous_protection = 0;
    if (!VirtualProtect(region, size, PAGE_EXECUTE_READ, &previous_protection)) {
        VirtualFree(region, 0, MEM_RELEASE);
        return false;
    }

    base_ = region;
    size_ = size;
    return true;
}

void* ExecutableArena::surrender() noexcept {
    void* region = base_;
    base_ = nullptr;
    size_ = 0;
    return region;
}

void ExecutableArena::reset() noexcept {
    if (base_) {
        VirtualFree(base_, 0, MEM_RELEASE);
        base_ = nullptr;
        size_ = 0;
    }
}

} // namespace ripcord
