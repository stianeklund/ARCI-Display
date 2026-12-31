// The test has one kind of memory
#pragma once

#include <cstdint>
#include <cstdlib>

#define MALLOC_CAP_8BIT 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_INTERNAL 4

inline size_t heap_caps_get_free_size(uint32_t) { return 1 << 20; }
inline void *heap_caps_malloc(size_t size, uint32_t) { return std::malloc(size); }
inline void *heap_caps_aligned_alloc(size_t, size_t size, uint32_t) { return std::malloc(size); }  // Aligned enough
