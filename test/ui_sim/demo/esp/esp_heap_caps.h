#pragma once

#include <cstdint>
#include <cstdlib>
#include <malloc.h>

#define MALLOC_CAP_8BIT 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_INTERNAL 4
#define MALLOC_CAP_DMA 8

inline void *heap_caps_malloc(size_t size, uint32_t) { return std::malloc(size); }
// Kept until the program ends, as on the display
inline void *heap_caps_aligned_alloc(size_t alignment, size_t size, uint32_t) { return _aligned_malloc(size, alignment); }
