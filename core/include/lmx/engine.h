/* LEADMATRIX v2.0.0 - Top-level Acid Line Generator Engine (TB-303 + Sequencer + CHOP + FX + Undo) */
#ifndef LMX_ENGINE_H
#define LMX_ENGINE_H

#include "lmx/types.h"
#include "lmx/spsc.h"
#include "lmx/voice.h"
#include "lmx/fx.h"
#include "lmx/chop.h"

typedef enum {
    LMX_CMD_NONE = 0,
    LMX_CMD_PLAY,
    LMX_CMD_STOP,
    LMX_CMD_GEN_FULL,
    LMX_CMD_GEN_RHYTHM,
    LMX_CMD_GEN_MELODY,
    LMX_CMD_GEN_INSPIRE,
    LMX_CMD_LIVE_KEY,
    LMX_CMD_CLEAR_USER,
    LMX_CMD_ALTER_MELODY,
    LMX_CMD_ALTER_RHYTHM,
    LMX_CMD_UNDO,
    LMX_CMD_CHOP_KEYS,
    LMX_CMD_LOAD_SLOT,
    LMX_CMD_MIDI_BYTE,
    LMX_CMD_PANIC,
    LMX_CMD_SET_SPEAKER
} lmx_cmd_type_t;

typedef enum {
    LMX_OP_NONE = 0,
    LMX_OP_GEN_FULL_PARAMS,
    LMX_OP_GEN_FULL_RAND,
    LMX_OP_GEN_RHYTHM,
    LMX_OP_GEN_MELODY,
    LMX_OP_GEN_INSPIRE,
    LMX_OP_ALT_MELODY,
    LMX_OP_ALT_RHYTHM,
    LMX_OP_LOAD_SLOT
} lmx_pending_op_t;

typedef struct {
    uint32_t     sr;
    uint32_t     rng;
    uint32_t     dirty_gen;
    bool         flash_ok;
    uint32_t     flash_saves;

    lmx_track_t  live;                  /* Active playing/editing track (double-buffered from UI ops) */
    lmx_track_t  user_seed;
    bool         has_user_seed;
    uint8_t      kbd_mode;
    uint8_t      play_mode;
    uint8_t      arp_rate;
    int8_t       rec_oct;
    bool         rec_arm;
    bool         rec_replace;
    uint8_t      step_cursor;
    uint32_t     arp_sample_acc;
    uint8_t      arp_idx;
    int8_t       arp_dir;
    lmx_save_t   bank;                  /* 32 savable slots + global device settings */

    /* 8-level Undo ring buffer */
    lmx_track_t  undo_ring[LMX_UNDO_MAX];
    uint8_t      undo_head;
    uint8_t      undo_count;

    /* Sequencer transport & bar-quantized pending op */
    bool         playing;
    uint8_t      step;
    uint32_t     sample_in_step;
    uint32_t     step_len;
    uint32_t     gate_off_at;
    bool         fired;
    bool         gate_open;
    uint8_t      cur_midi;              /* Currently active MIDI note (for central-octave key LEDs) */
    uint32_t     wraps;

    uint8_t      pending_op;
    uint8_t      pending_arg;
    uint32_t     pending_seed;

    /* Audio engines */
    lmx_303_t    voice;
    lmx_fx_t     fx;
    lmx_chop_t   chop;
    lmx_spsc_t   cmd_q;

    /* Live CHOP key state mirrored for UI/LEDs */
    uint32_t     key_mask;
    uint8_t      chop_white;
    uint8_t      chop_black;

    /* MIDI I/O */
    uint8_t      midi_status;
    uint8_t      midi_d0;
    uint8_t      midi_need;
    uint8_t      midi_tx_buf[32];
    uint8_t      midi_tx_r;
    uint8_t      midi_tx_w;

    float        mono_buf[LMX_MAX_BLOCK];
    float        buf_l[LMX_MAX_BLOCK];
    float        buf_r[LMX_MAX_BLOCK];
} lmx_engine_t;

void   lmx_engine_init(lmx_engine_t *eng, uint32_t sample_rate);
void   lmx_engine_sync_hardware(lmx_engine_t *eng);
void   lmx_engine_process(lmx_engine_t *eng, float *out_lr, uint32_t frames);

/* Command posting (UI -> Audio ISR) */
bool   lmx_engine_post_play(lmx_engine_t *eng, bool start);
bool   lmx_engine_post_gen(lmx_engine_t *eng, uint8_t cmd_type, uint8_t arg, uint32_t seed);
bool   lmx_engine_post_undo(lmx_engine_t *eng);
bool   lmx_engine_post_live_key(lmx_engine_t *eng, uint8_t key_id, bool pressed);
bool   lmx_engine_post_clear_user(lmx_engine_t *eng);
bool   lmx_engine_post_chop_keys(lmx_engine_t *eng, uint32_t key_mask, uint8_t white_idx, uint8_t black_idx);
bool   lmx_engine_post_load_slot(lmx_engine_t *eng, uint8_t slot);
bool   lmx_engine_post_midi_byte(lmx_engine_t *eng, uint8_t byte);
bool   lmx_engine_post_panic(lmx_engine_t *eng);
bool   lmx_engine_post_speaker(lmx_engine_t *eng, uint8_t mode);
size_t lmx_engine_pop_midi_tx(lmx_engine_t *eng, uint8_t *dst, size_t max_len);

/* Synchronous helpers for unit tests & UI direct ops */
void   lmx_engine_push_undo(lmx_engine_t *eng);
bool   lmx_engine_pop_undo(lmx_engine_t *eng);
void   lmx_engine_save_to_slot(lmx_engine_t *eng, uint8_t slot);
void   lmx_engine_load_from_slot(lmx_engine_t *eng, uint8_t slot);
uint32_t lmx_engine_step_len_for(const lmx_engine_t *eng, uint8_t s);

#endif
