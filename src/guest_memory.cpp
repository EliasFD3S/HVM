#include "hvm/guest_memory.h"

#include <windows.h>
#include <stdexcept>
#include <system_error>

namespace hvm {

GuestMemory::GuestMemory(std::uint64_t bytes) : size_(bytes) {
    static_assert(sizeof(SIZE_T) == sizeof(std::uint64_t));
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    page_size_ = system.dwPageSize;
    if (size_ == 0 || size_ % page_size_ != 0) {
        throw std::invalid_argument("Guest memory size must be a nonzero multiple of the system page size.");
    }
    base_ = VirtualAlloc(nullptr, static_cast<SIZE_T>(size_), MEM_RESERVE, PAGE_NOACCESS);
    if (!base_) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "Reserve guest memory");
    }
}

GuestMemory::~GuestMemory() {
    VirtualFree(base_, 0, MEM_RELEASE);
}

void* GuestMemory::page_address(std::uint64_t offset, std::uint64_t bytes) const {
    if (offset > size_ || bytes > size_ - offset) {
        throw std::out_of_range("Guest memory range exceeds the reservation.");
    }
    if (bytes == 0 || offset % page_size_ != 0 || bytes % page_size_ != 0) {
        throw std::invalid_argument("Guest memory range must be nonempty and page-aligned.");
    }
    return reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(base_) + offset);
}

std::span<std::byte> GuestMemory::commit(std::uint64_t offset, std::uint64_t bytes) {
    void* address = page_address(offset, bytes);
    void* committed = VirtualAlloc(address, static_cast<SIZE_T>(bytes), MEM_COMMIT, PAGE_READWRITE);
    if (!committed) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "Commit guest pages");
    }
    return {static_cast<std::byte*>(committed), static_cast<std::size_t>(bytes)};
}

void GuestMemory::decommit(std::uint64_t offset, std::uint64_t bytes) {
    void* address = page_address(offset, bytes);
    if (!VirtualFree(address, static_cast<SIZE_T>(bytes), MEM_DECOMMIT)) {
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "Decommit guest pages");
    }
}

}
