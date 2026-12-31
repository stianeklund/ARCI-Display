// The test has one kind of memory
#pragma once

#include <cstdint>
#include <cstdlib>

#define MALLOC_CAP_8BIT 1
#define MALLOC_CAP_SPIRAM 2

inline void *heap_caps_malloc(size_t size, uint32_t) { return std::malloc(size); }
inline void *heap_caps_aligned_alloc(size_t, size_t size, uint32_t) { return std::malloc(size); }  // Aligned enough
