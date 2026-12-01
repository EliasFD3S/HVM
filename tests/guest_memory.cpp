#include "hvm/guest_memory.h"

#include <windows.h>
#include <algorithm>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template<class Exception, class Operation>
void require_throws(Operation operation, const char* message) {
    try {
        operation();
    } catch (const Exception&) {
        return;
    }
    throw std::runtime_error(message);
}

DWORD page_state(std::uintptr_t address) {
    MEMORY_BASIC_INFORMATION region{};
    require(VirtualQuery(reinterpret_cast<const void*>(address), &region, sizeof(region))
                == sizeof(region), "VirtualQuery failed");
    return region.State;
}
}

int main() try {
    hvm::GuestMemory memory;
    const auto page = memory.page_size();
    require(memory.size() == hvm::GuestMemory::default_size, "Unexpected default guest size");
    hvm::GuestMemory small(2 * page);
    require(small.size() == 2 * page, "Custom guest size was ignored");
    require_throws<std::invalid_argument>([] { hvm::GuestMemory invalid(0); },
                                          "Accepted a zero-sized reservation");
    require_throws<std::invalid_argument>([&] { memory.commit(1, page); },
                                          "Accepted an unaligned offset");
    require_throws<std::invalid_argument>([&] { memory.decommit(0, 0); },
                                          "Accepted a zero-sized decommit");
    require_throws<std::out_of_range>([&] { memory.commit(memory.size(), page); },
                                     "Accepted a range beyond the end");
    require_throws<std::out_of_range>(
        [&] { memory.commit(page, std::numeric_limits<std::uint64_t>::max()); },
        "Accepted an overflowing range");

    auto first = memory.commit(0, page);
    auto last = memory.commit(memory.size() - page, page);
    const auto first_address = reinterpret_cast<std::uintptr_t>(first.data());
    const auto last_address = reinterpret_cast<std::uintptr_t>(last.data());
    require(last_address - first_address == memory.size() - page, "Guest offsets were truncated");
    require(page_state(first_address + page) == MEM_RESERVE, "Untouched memory was committed");
    require(page_state(last_address) == MEM_COMMIT, "Last page was not committed");
    first.front() = std::byte{1};
    last.back() = std::byte{2};
    require(memory.commit(0, page).front() == std::byte{1}, "Recommit discarded live data");

    memory.decommit(memory.size() - page, page);
    require(page_state(last_address) == MEM_RESERVE, "Decommit discarded the reservation");
    auto restored = memory.commit(memory.size() - page, page);
    require(reinterpret_cast<std::uintptr_t>(restored.data()) == last_address,
            "The CPU page address changed");
    require(std::ranges::all_of(restored, [](std::byte value) { return value == std::byte{}; }),
            "The restored page was not zero-filled");
    require(first.front() == std::byte{1}, "Decommit affected an unrelated page");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
