/* kron_helpers.h — helpers shared by the eBPF programs. */
#pragma once

#include "kron_types.h"

/* Zero an event buffer that lives in a map value.
 *
 * BPF has no memset, and clang expands __builtin_memset inline only for small
 * buffers (at most 128 stores; the packed event structs get one store per
 * byte), so the events are cleared one 8-byte word at a time instead. The
 * stores are volatile so clang can't turn the loop back into a memset call.
 * Map values are 8-byte aligned, so every word store is aligned.
 */
static inline __attribute__((always_inline)) void kron_zero(void *buf, const __u32 size)
{
    volatile __u64 *words = buf;
    volatile __u8 *bytes = buf;
    __u32 i;

#pragma unroll
    for (i = 0; i < size / 8; i++)
        words[i] = 0;
#pragma unroll
    for (i = size & ~7U; i < size; i++)
        bytes[i] = 0;
}
