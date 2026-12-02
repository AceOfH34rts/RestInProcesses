#pragma once

#include <cstddef>

namespace ripcord {

// A private stack carved out for a redirected thread. Hands back a 16-byte
// aligned top and can plant a return address so a payload that ends in `ret`
// lands on a shim instead of walking into unmapped memory.
class StackSlice {
public:
    StackSlice() = default;
    StackSlice(const StackSlice&) = delete;
    StackSlice& operator=(const StackSlice&) = delete;
    StackSlice(StackSlice&& other) noexcept;
    StackSlice& operator=(StackSlice&& other) noexcept;
    ~StackSlice();

    bool reserve(std::size_t bytes);

    // Write `target` into the return slot and return the stack pointer the
    // payload should start with, aligned so the shim is entered exactly the
    // way a normal `call` would leave the stack.
    void* plant_return(void* target);

    void* base() const noexcept { return base_; }
    std::size_t size() const noexcept { return size_; }
    bool valid() const noexcept { return base_ != nullptr; }

private:
    void reset() noexcept;

    void* base_ = nullptr;
    std::size_t size_ = 0;
};

} // namespace ripcord
