#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace hvm {

// Owns one CPU virtual reservation. Callers synchronize page changes with all span users.
class GuestMemory {
public:
    static constexpr std::uint64_t default_size = 16ull * 1024 * 1024 * 1024;

    explicit GuestMemory(std::uint64_t bytes = default_size);
    ~GuestMemory();

    GuestMemory(const GuestMemory&) = delete;
    GuestMemory& operator=(const GuestMemory&) = delete;

    std::uint64_t size() const noexcept { return size_; }
    std::size_t page_size() const noexcept { return page_size_; }

    // Ranges must be nonempty and page-aligned. Recommitting live pages preserves data.
    std::span<std::byte> commit(std::uint64_t offset, std::uint64_t bytes);
    // Discards data and invalidates spans covering these pages.
    void decommit(std::uint64_t offset, std::uint64_t bytes);

private:
    void* page_address(std::uint64_t offset, std::uint64_t bytes) const;

    void* base_{};
    std::uint64_t size_{};
    std::size_t page_size_{};
};

}
