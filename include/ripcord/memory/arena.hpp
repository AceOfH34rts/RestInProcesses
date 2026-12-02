#pragma once

#include <cstddef>

namespace ripcord {

// Owns a region of executable memory. Bytes are copied in while the region is
// writable, then the page is flipped to read + execute so no write ever lands
// on an executable page. Move-only; the region is released on destruction
// unless ownership has been surrendered.
class ExecutableArena {
public:
    ExecutableArena() = default;
    ExecutableArena(const ExecutableArena&) = delete;
    ExecutableArena& operator=(const ExecutableArena&) = delete;
    ExecutableArena(ExecutableArena&& other) noexcept;
    ExecutableArena& operator=(ExecutableArena&& other) noexcept;
    ~ExecutableArena();

    // Allocate RW, copy `size` bytes from `bytes`, then protect as RX.
    bool stage(const void* bytes, std::size_t size);

    void* base() const noexcept { return base_; }
    std::size_t size() const noexcept { return size_; }
    bool valid() const noexcept { return base_ != nullptr; }

    // Give up ownership. The caller becomes responsible for the region and it
    // will no longer be freed by this object.
    void* surrender() noexcept;

private:
    void reset() noexcept;

    void* base_ = nullptr;
    std::size_t size_ = 0;
};

} // namespace ripcord
