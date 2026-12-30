#ifndef LMX_SPSC_H
#define LMX_SPSC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if defined(LMX_TARGET_FM1)
/* JieLi pi32v2 Clang lacks <stdatomic.h> __sync_val_compare_and_swap_4.
 * Single-core ARM/pi32v2 main-loop <-> audio-ISR SPSC uses volatile + compiler barrier. */
typedef volatile uint32_t lmx_atomic_u32_t;
#define LMX_ATOM_INIT(v)     (v)
#define LMX_ATOM_LOAD(a)     (*(a))
#define LMX_ATOM_STORE(a, v) do { __asm__ volatile("" ::: "memory"); *(a) = (v); __asm__ volatile("" ::: "memory"); } while (0)
#else
#include <stdatomic.h>
typedef _Atomic uint32_t lmx_atomic_u32_t;
#define LMX_ATOM_INIT(v)     (v)
#define LMX_ATOM_LOAD(a)     atomic_load_explicit((a), memory_order_acquire)
#define LMX_ATOM_STORE(a, v) atomic_store_explicit((a), (v), memory_order_release)
#endif

#define LMX_SPSC_CAP 64u /* power of 2 */

typedef struct {
    uint8_t  type;
    uint8_t  a;
    uint8_t  b;
    uint8_t  c;
    int32_t  i32;
    float    f32;
} lmx_msg_t;

typedef struct {
    lmx_msg_t        buf[LMX_SPSC_CAP];
    lmx_atomic_u32_t head;
    lmx_atomic_u32_t tail;
} lmx_spsc_t;

static inline void lmx_spsc_init(lmx_spsc_t *q)
{
    LMX_ATOM_STORE(&q->head, 0u);
    LMX_ATOM_STORE(&q->tail, 0u);
}

static inline bool lmx_spsc_push(lmx_spsc_t *q, const lmx_msg_t *msg)
{
    uint32_t h = LMX_ATOM_LOAD(&q->head);
    uint32_t next = (h + 1u) & (LMX_SPSC_CAP - 1u);
    if (next == LMX_ATOM_LOAD(&q->tail)) {
        return false;
    }
    q->buf[h] = *msg;
    LMX_ATOM_STORE(&q->head, next);
    return true;
}

static inline bool lmx_spsc_pop(lmx_spsc_t *q, lmx_msg_t *out)
{
    uint32_t t = LMX_ATOM_LOAD(&q->tail);
    if (t == LMX_ATOM_LOAD(&q->head)) {
        return false;
    }
    *out = q->buf[t];
    LMX_ATOM_STORE(&q->tail, (t + 1u) & (LMX_SPSC_CAP - 1u));
    return true;
}

#endif /* LMX_SPSC_H */
