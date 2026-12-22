#include "AllocationProbe.h"
#include <cstdlib>
#include <new>
#include <limits>
namespace {
thread_local bool enabled=false;
thread_local allocation_probe::Counts counts{};
void* allocate(std::size_t n){if(enabled)++counts.allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* aligned(std::size_t n,std::size_t a){if(enabled)++counts.allocations;if(!n)n=1;if(n>std::numeric_limits<std::size_t>::max()-(a-1))throw std::bad_alloc();if(auto* p=std::aligned_alloc(a,((n+a-1)/a)*a))return p;throw std::bad_alloc();}
void release(void* p)noexcept{if(p&&enabled)++counts.deallocations;std::free(p);}
}
namespace allocation_probe {
void start()noexcept{counts={};enabled=true;}
Counts stop()noexcept{enabled=false;return counts;}
}
void* operator new(std::size_t n){return allocate(n);}
void* operator new[](std::size_t n){return allocate(n);}
void* operator new(std::size_t n,std::align_val_t a){return aligned(n,static_cast<std::size_t>(a));}
void* operator new[](std::size_t n,std::align_val_t a){return aligned(n,static_cast<std::size_t>(a));}
void operator delete(void* p)noexcept{release(p);}
void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}
void operator delete[](void* p,std::size_t)noexcept{release(p);}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}
void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
