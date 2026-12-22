#pragma once
#include <cstddef>
namespace allocation_probe {
struct Counts {std::size_t allocations=0,deallocations=0;};
void start() noexcept;
Counts stop() noexcept;
}
