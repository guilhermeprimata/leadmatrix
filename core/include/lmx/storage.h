/* LEADMATRIX - Atomic A/B NOR Flash persistence with CRC32 + Foreign Magic Guard + SysEx */
#ifndef LMX_STORAGE_H
#define LMX_STORAGE_H

#include "lmx/types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LMX_STORE_OK = 0,
    LMX_STORE_ERR_IO,
    LMX_STORE_ERR_FOREIGN
} lmx_storage_result_t;

typedef struct {
    bool   (*read)(uint32_t slot, uint32_t offset, void *dst, size_t len);
    bool   (*erase_slot)(uint32_t slot);
    bool   (*write)(uint32_t slot, uint32_t offset, const void *src, size_t len);
    uint32_t slot_count;
} lmx_storage_io_t;

uint32_t             lmx_crc32(const void *data, size_t len);
bool                 lmx_storage_load(const lmx_storage_io_t *io, lmx_save_t *out_save, uint32_t *out_seq_gen);
lmx_storage_result_t lmx_storage_save(const lmx_storage_io_t *io, const lmx_save_t *save, bool force_overwrite_foreign);

#endif
