/* LEADMATRIX v2.0.0 - Top-level Audio Engine (Bar-Quantized Acid Ops, Undo, CHOP & MIDI) */
#include "lmx/engine.h"
#include <string.h>

#define LMX_NONE_U32 0xFFFFFFFFu

static void midi_tx_push(lmx_engine_t *eng, uint8_t b)
{
    uint8_t next = (uint8_t)((eng->midi_tx_w + 1u) & 31u);
    if (next != eng->midi_tx_r) {
        eng->midi_tx_buf[eng->midi_tx_w] = b;
        eng->midi_tx_w = next;
    }
}

void lmx_engine_push_undo(lmx_engine_t *eng)
{
    if (!eng) return;
    eng->undo_ring[eng->undo_head] = eng->live;
    eng->undo_head = (uint8_t)((eng->undo_head + 1u) % LMX_UNDO_MAX);
    if (eng->undo_count < LMX_UNDO_MAX) eng->undo_count++;
}

bool lmx_engine_pop_undo(lmx_engine_t *eng)
{
    if (!eng || eng->undo_count == 0u) return false;
    eng->undo_head = (uint8_t)((eng->undo_head + LMX_UNDO_MAX - 1u) % LMX_UNDO_MAX);
    eng->undo_count--;
    eng->live = eng->undo_ring[eng->undo_head];
    uint8_t len = lmx_track_length_steps(&eng->live);
    if (eng->step >= len) eng->step = 0u;
    lmx_engine_sync_hardware(eng);
    eng->dirty_gen++;
    return true;
}

uint32_t lmx_engine_step_len_for(const lmx_engine_t *eng, uint8_t s)
{
    float bpm = (float)lmx_clampi(eng->live.p[AP_BPM], 60, 200);
    float base = (float)eng->sr * 60.0f / (bpm * 4.0f); /* 16th-note step */
    float sw = (float)lmx_clampi(eng->live.p[AP_SWING], 50, 75) * 0.01f;
    float len = (s & 1u) ? base * 2.0f * (1.0f - sw) : base * 2.0f * sw;
    return (len < 16.0f) ? 16u : (uint32_t)len;
}

void lmx_engine_sync_hardware(lmx_engine_t *eng)
{
    if (!eng) return;
    lmx_303_set_speaker(&eng->voice, eng->bank.speaker_mode);
    lmx_fx_set_speaker(&eng->fx, eng->bank.speaker_mode);
    lmx_fx_set_tempo(&eng->fx, (float)lmx_clampi(eng->live.p[AP_BPM], 60, 200));
}

void lmx_engine_init(lmx_engine_t *eng, uint32_t sample_rate)
{
    if (!eng) return;
    memset(eng, 0, sizeof(*eng));
    lmx_dsp_tables_init();
    eng->sr = (sample_rate >= 8000u && sample_rate <= 96000u) ? sample_rate : 44118u;
    eng->rng = 0x303AC1D5u;
    eng->gate_off_at = LMX_NONE_U32;
    eng->chop_white = 255u;
    eng->chop_black = 255u;
    eng->arp_rate = 1u;
    eng->arp_dir  = 1;

    lmx_spsc_init(&eng->cmd_q);
    eng->bank.magic = LMX_MAGIC;
    eng->bank.speaker_mode = 0u; /* FM-1 internal speaker balanced psychoacoustic mode */
    eng->bank.midi_ch = 0u;
    lmx_track_init_default(&eng->live, &eng->rng);

    float sr = (float)eng->sr;
    lmx_303_init(&eng->voice, sr);
    lmx_fx_init(&eng->fx, sr);
    lmx_chop_init(&eng->chop, sr);
    eng->step_len = lmx_engine_step_len_for(eng, 0u);
    lmx_engine_sync_hardware(eng);
}

void lmx_engine_save_to_slot(lmx_engine_t *eng, uint8_t slot)
{
    if (!eng) return;
    slot %= LMX_SLOTS;
    eng->bank.slots[slot] = eng->live;
    eng->bank.slots[slot].used = 1u;
    eng->bank.active_slot = slot;
    eng->dirty_gen++;
}

void lmx_engine_load_from_slot(lmx_engine_t *eng, uint8_t slot)
{
    if (!eng) return;
    slot %= LMX_SLOTS;
    if (eng->bank.slots[slot].used) {
        lmx_engine_push_undo(eng);
        eng->live = eng->bank.slots[slot];
        eng->bank.active_slot = slot;
        uint8_t len = lmx_track_length_steps(&eng->live);
        if (eng->step >= len) eng->step = 0u;
        lmx_engine_sync_hardware(eng);
        eng->dirty_gen++;
    }
}

static void apply_track_op(lmx_engine_t *eng, uint8_t op, uint8_t arg, uint32_t seed)
{
    uint32_t rng = seed ? seed : (eng->rng ^ 0xA55A1234u);
    lmx_engine_push_undo(eng);
    switch (op) {
    case LMX_OP_GEN_FULL_PARAMS: lmx_gen_full(&eng->live, &rng); break;
    case LMX_OP_GEN_FULL_RAND:   lmx_gen_randomize_params(&eng->live, &rng); lmx_gen_full(&eng->live, &rng); break;
    case LMX_OP_GEN_RHYTHM:      lmx_gen_rhythm(&eng->live, &rng); break;
    case LMX_OP_GEN_INSPIRE: {
        const lmx_track_t *src = eng->has_user_seed ? &eng->user_seed : &eng->live;
        lmx_gen_inspire(&eng->live, src, &rng);
        break;
    }
    case LMX_OP_GEN_MELODY:      lmx_gen_melody(&eng->live, &rng); break;
    case LMX_OP_ALT_MELODY:      lmx_alter_melody(&eng->live, arg, &rng); break;
    case LMX_OP_ALT_RHYTHM:      lmx_alter_rhythm(&eng->live, arg, &rng); break;
    case LMX_OP_LOAD_SLOT:       lmx_engine_load_from_slot(eng, arg); break;
    default: break;
    }
    eng->rng = rng;
    lmx_engine_sync_hardware(eng);
    eng->dirty_gen++;
}

static void seq_start(lmx_engine_t *eng)
{
    eng->step = 0u;
    eng->sample_in_step = 0u;
    eng->fired = false;
    eng->gate_open = false;
    eng->gate_off_at = LMX_NONE_U32;
    eng->step_len = lmx_engine_step_len_for(eng, 0u);
    eng->playing = true;
}

static void seq_stop(lmx_engine_t *eng)
{
    if (eng->gate_open) lmx_303_note_off(&eng->voice);
    eng->gate_open = false;
    eng->playing = false;
    eng->gate_off_at = LMX_NONE_U32;
    eng->pending_op = LMX_OP_NONE;
}

static void fire_step(lmx_engine_t *eng)
{
    const uint8_t len = lmx_track_length_steps(&eng->live);
    const lmx_step_t *st = &eng->live.steps[eng->step];
    eng->step_len = lmx_engine_step_len_for(eng, eng->step);

    if (!(st->r_flags & LMX_RF_ON)) {
        if (eng->gate_open) {
            lmx_303_note_off(&eng->voice);
            eng->gate_open = false;
        }
        eng->gate_off_at = LMX_NONE_U32;
        return;
    }

    uint8_t midi = lmx_step_to_midi(&eng->live, st);
    eng->cur_midi = midi;
    bool acc = (st->r_flags & LMX_RF_ACCENT) != 0u;
    uint8_t prev = (uint8_t)((eng->step + len - 1u) % len);
    bool prev_slid = (eng->live.steps[prev].r_flags & LMX_RF_ON) && (eng->live.steps[prev].m_flags & LMX_MF_SLIDE);

    if (st->r_flags & LMX_RF_TIE) {
        if (!eng->gate_open) lmx_303_note_on(&eng->voice, midi, acc, false);
    } else if (prev_slid && eng->gate_open) {
        lmx_303_note_on(&eng->voice, midi, acc, true);
    } else {
        lmx_303_note_on(&eng->voice, midi, acc, false);
    }
    eng->gate_open = true;

    uint8_t nxt = (uint8_t)((eng->step + 1u) % len);
    bool hold = (eng->live.steps[nxt].r_flags & LMX_RF_ON) &&
                ((eng->live.steps[nxt].r_flags & LMX_RF_TIE) || (st->m_flags & LMX_MF_SLIDE)) && len > 1u;
    if (hold || st->gate >= 100u) {
        eng->gate_off_at = LMX_NONE_U32;
    } else {
        uint32_t g = (eng->step_len * (uint32_t)lmx_clampi(st->gate, 20, 99)) / 100u;
        if (g < 4u) g = 4u;
        eng->gate_off_at = g;
    }
}

static void handle_midi_byte(lmx_engine_t *eng, uint8_t b)
{
    if (b >= 0xF8u) {
        if (b == 0xFAu) seq_start(eng);
        else if (b == 0xFCu) seq_stop(eng);
        else if (b == 0xFBu) eng->playing = true;
        return;
    }
    if (b & 0x80u) {
        if (b >= 0xF0u) { eng->midi_status = 0u; eng->midi_need = 0u; return; }
        eng->midi_status = b;
        uint8_t hi = (uint8_t)(b & 0xF0u);
        eng->midi_need = (hi == 0xC0u || hi == 0xD0u) ? 1u : 2u;
        return;
    }
    if (eng->midi_status == 0u || eng->midi_need == 0u) return;
    if (eng->midi_need == 2u) { eng->midi_d0 = b; eng->midi_need = 1u; return; }

    uint8_t ch = (uint8_t)(eng->midi_status & 0x0Fu);
    uint8_t hi = (uint8_t)(eng->midi_status & 0xF0u);
    eng->midi_need = (hi == 0xC0u || hi == 0xD0u) ? 1u : 2u;
    if (ch != eng->bank.midi_ch) return;

    if (hi == 0xB0u) {
        uint8_t cc = eng->midi_d0;
        int8_t val = (int8_t)((b * 100u) / 127u);
        if (cc == 74u)      eng->live.p[AP_CUTOFF] = val;
        else if (cc == 71u) eng->live.p[AP_RESO]   = val;
        else if (cc == 73u) eng->live.p[AP_ENVMOD] = val;
        else if (cc == 72u) eng->live.p[AP_DECAY]  = val;
    }
}

static void queue_or_apply(lmx_engine_t *eng, uint8_t op, uint8_t arg, uint32_t seed)
{
    if (eng->playing) {
        /* Apply seamlessly at bar wrap (or immediately on step 0) without cutting notes mid-step */
        eng->pending_op   = op;
        eng->pending_arg  = arg;
        eng->pending_seed = seed;
    } else {
        apply_track_op(eng, op, arg, seed);
    }
}


static void record_user_note(lmx_engine_t *eng, uint8_t step_idx, uint8_t midi, bool accent)
{
    uint8_t len = lmx_track_length_steps(&eng->live);
    step_idx %= len;
    if (eng->live.reserved != LMX_ORIGIN_USER) {
        lmx_engine_push_undo(eng);
        if (eng->rec_replace) {
            for (uint8_t s = 0u; s < LMX_STEPS; ++s) eng->live.steps[s].r_flags = 0u;
        }
    }
    lmx_step_t *st = &eng->live.steps[step_idx];
    st->r_flags = (uint8_t)(LMX_RF_ON | (accent ? LMX_RF_ACCENT : 0u));
    st->gate    = 80u;
    st->oct     = (int8_t)lmx_clampi((int)midi, 48, 92);
    st->degree  = 0;
    st->m_flags = LMX_MF_RAW_MIDI;
    eng->live.reserved = LMX_ORIGIN_USER;
    eng->user_seed     = eng->live;
    eng->has_user_seed = true;
    eng->dirty_gen++;
}

static void handle_live_key(lmx_engine_t *eng, uint8_t key_id, bool pressed)
{
    if (!eng || key_id >= 27u) return;
    uint8_t midi = (uint8_t)lmx_clampi(53 + (int)key_id + (int)eng->rec_oct * 12, 48, 92);
    if (pressed) {
        eng->cur_midi = midi;
        if (eng->play_mode == LMX_PMODE_LIVE) {
            lmx_303_note_on(&eng->voice, midi, false, false);
            if (eng->rec_arm && eng->playing) {
                uint8_t ts = eng->step;
                if (eng->sample_in_step > eng->step_len / 2u) ts = (uint8_t)((ts + 1u) % lmx_track_length_steps(&eng->live));
                record_user_note(eng, ts, midi, false);
            }
        } else if (eng->play_mode == LMX_PMODE_STEP) {
            lmx_303_note_on(&eng->voice, midi, false, false);
            record_user_note(eng, eng->step_cursor, midi, false);
            eng->step_cursor = (uint8_t)((eng->step_cursor + 1u) % lmx_track_length_steps(&eng->live));
        } else if ((eng->key_mask & ~(1u << key_id)) == 0u) {
            eng->arp_sample_acc = 0u; eng->arp_idx = 0u; eng->arp_dir = 1;
        }
    } else if (eng->play_mode == LMX_PMODE_LIVE || eng->play_mode == LMX_PMODE_STEP) {
        if (eng->key_mask == 0u) lmx_303_note_off(&eng->voice);
    }
}

static void tick_arpeggiator(lmx_engine_t *eng, uint32_t sub)
{
    if (eng->kbd_mode != LMX_KBD_PLAY || eng->play_mode < LMX_PMODE_ARP_UP || eng->key_mask == 0u) return;
    uint8_t notes[27], ncnt = 0u;
    for (uint8_t k = 0u; k < 27u; ++k) if (eng->key_mask & (1u << k)) notes[ncnt++] = k;
    if (ncnt == 0u) return;
    static const float k_div[4] = { 2.0f, 4.0f, 6.0f, 8.0f };
    float bpm = (float)lmx_clampi(eng->live.p[AP_BPM], 50, 200);
    uint32_t period = (uint32_t)((float)eng->sr * 60.0f / (bpm * k_div[eng->arp_rate & 3u]));
    if (period < 512u) period = 512u;
    if (eng->arp_sample_acc == 0u) {
        uint8_t pick = 0u;
        if (eng->play_mode == LMX_PMODE_ARP_UP) { pick = eng->arp_idx % ncnt; eng->arp_idx = (uint8_t)((eng->arp_idx + 1u) % ncnt); }
        else if (eng->play_mode == LMX_PMODE_ARP_DN) { pick = (uint8_t)((ncnt - 1u) - (eng->arp_idx % ncnt)); eng->arp_idx = (uint8_t)((eng->arp_idx + 1u) % ncnt); }
        else if (eng->play_mode == LMX_PMODE_ARP_UD) {
            if (eng->arp_idx >= ncnt) eng->arp_idx = (uint8_t)(ncnt - 1u);
            pick = eng->arp_idx;
            if (ncnt > 1u) {
                int nxt = (int)eng->arp_idx + (int)eng->arp_dir;
                if (nxt >= (int)ncnt) { nxt = (int)ncnt - 2; eng->arp_dir = -1; }
                else if (nxt < 0) { nxt = 1; eng->arp_dir = 1; }
                eng->arp_idx = (uint8_t)lmx_clampi(nxt, 0, (int)ncnt - 1);
            }
        } else pick = (uint8_t)lmx_rng_range(&eng->rng, ncnt);
        uint8_t midi = (uint8_t)lmx_clampi(53 + (int)notes[pick] + (int)eng->rec_oct * 12, 48, 92);
        eng->cur_midi = midi;
        lmx_303_note_on(&eng->voice, midi, (pick == 0u), false);
        if (eng->rec_arm && eng->playing) record_user_note(eng, eng->step, midi, (pick == 0u));
    }
    eng->arp_sample_acc += sub;
    if (eng->arp_sample_acc >= period) eng->arp_sample_acc = 0u;
}

static void drain_commands(lmx_engine_t *eng)
{
    lmx_msg_t msg;
    while (lmx_spsc_pop(&eng->cmd_q, &msg)) {
        switch (msg.type) {
        case LMX_CMD_PLAY:
            if (!eng->playing) { seq_start(eng); midi_tx_push(eng, 0xFAu); }
            break;
        case LMX_CMD_STOP:
            if (eng->playing) { seq_stop(eng); midi_tx_push(eng, 0xFCu); }
            break;
        case LMX_CMD_GEN_FULL:
            queue_or_apply(eng, msg.a ? LMX_OP_GEN_FULL_RAND : LMX_OP_GEN_FULL_PARAMS, 0u, (uint32_t)msg.i32);
            break;
        case LMX_CMD_GEN_RHYTHM:
            queue_or_apply(eng, LMX_OP_GEN_RHYTHM, 0u, (uint32_t)msg.i32);
            break;
        case LMX_CMD_GEN_INSPIRE:
            queue_or_apply(eng, LMX_OP_GEN_INSPIRE, 0u, (uint32_t)msg.i32);
            break;
        case LMX_CMD_LIVE_KEY:
            handle_live_key(eng, msg.a, msg.b != 0u);
            break;
        case LMX_CMD_CLEAR_USER:
            lmx_engine_push_undo(eng);
            for (uint8_t s = 0u; s < LMX_STEPS; ++s) eng->live.steps[s].r_flags = 0u;
            eng->live.reserved = LMX_ORIGIN_USER;
            eng->user_seed     = eng->live;
            eng->has_user_seed = true;
            eng->step_cursor   = 0u;
            eng->dirty_gen++;
            break;
        case LMX_CMD_GEN_MELODY:
            queue_or_apply(eng, LMX_OP_GEN_MELODY, 0u, (uint32_t)msg.i32);
            break;
        case LMX_CMD_ALTER_MELODY:
            queue_or_apply(eng, LMX_OP_ALT_MELODY, msg.a, (uint32_t)msg.i32);
            break;
        case LMX_CMD_ALTER_RHYTHM:
            queue_or_apply(eng, LMX_OP_ALT_RHYTHM, msg.a, (uint32_t)msg.i32);
            break;
        case LMX_CMD_UNDO:
            (void)lmx_engine_pop_undo(eng);
            break;
        case LMX_CMD_LOAD_SLOT:
            queue_or_apply(eng, LMX_OP_LOAD_SLOT, msg.a, 0u);
            break;
        case LMX_CMD_CHOP_KEYS:
            eng->key_mask   = (uint32_t)msg.i32;
            eng->chop_white = msg.a;
            eng->chop_black = msg.b;
            lmx_chop_set_keys(&eng->chop, eng->key_mask, eng->chop_white, eng->chop_black);
            break;
        case LMX_CMD_MIDI_BYTE:
            handle_midi_byte(eng, msg.a);
            break;
        case LMX_CMD_SET_SPEAKER:
            eng->bank.speaker_mode = msg.a ? 1u : 0u;
            lmx_engine_sync_hardware(eng);
            break;
        case LMX_CMD_PANIC:
            seq_stop(eng);
            lmx_303_all_off(&eng->voice);
            lmx_fx_reset(&eng->fx);
            lmx_chop_set_keys(&eng->chop, 0u, 255u, 255u);
            break;
        default:
            break;
        }
    }
}

void lmx_engine_process(lmx_engine_t *eng, float *out_lr, uint32_t frames)
{
    if (!eng || !out_lr || frames == 0u) return;
    drain_commands(eng);

    float bpm = (float)lmx_clampi(eng->live.p[AP_BPM], 60, 200);
    lmx_fx_set_tempo(&eng->fx, bpm);

    uint32_t done = 0u;
    while (done < frames) {
        uint32_t sub = frames - done;
        if (sub > LMX_MAX_BLOCK) sub = LMX_MAX_BLOCK;

        tick_arpeggiator(eng, sub);

        if (eng->playing) {
            if (!eng->fired && eng->sample_in_step == 0u) {
                fire_step(eng);
                eng->fired = true;
            }
            if (eng->gate_off_at != LMX_NONE_U32 && eng->sample_in_step >= eng->gate_off_at) {
                if (eng->gate_open) { lmx_303_note_off(&eng->voice); eng->gate_open = false; }
                eng->gate_off_at = LMX_NONE_U32;
            }
            uint32_t dist = (eng->step_len > eng->sample_in_step) ? (eng->step_len - eng->sample_in_step) : 1u;
            if (eng->gate_off_at != LMX_NONE_U32 && eng->gate_off_at > eng->sample_in_step) {
                uint32_t gd = eng->gate_off_at - eng->sample_in_step;
                if (gd < dist) dist = gd;
            }
            if (dist < sub) sub = dist ? dist : 1u;
        }

        lmx_303_render(&eng->voice, &eng->live, eng->mono_buf, sub);
        lmx_fx_pre_chop(&eng->fx, &eng->live, eng->mono_buf, eng->buf_l, eng->buf_r, sub);
        lmx_chop_process(&eng->chop, eng->buf_l, eng->buf_r, sub, bpm);
        lmx_fx_post_chop(&eng->fx, &eng->live, eng->buf_l, eng->buf_r, &out_lr[done * 2u], sub);

        if (eng->playing) {
            eng->sample_in_step += sub;
            if (eng->sample_in_step >= eng->step_len) {
                eng->sample_in_step = 0u;
                eng->fired = false;
                eng->step++;
                uint8_t len = lmx_track_length_steps(&eng->live);
                /* Trigger pending generator/alterer at bar wrap (every 16 steps or pattern wrap) so changes feel snappy & tight! */
                bool bar_boundary = ((eng->step % 16u) == 0u) || (eng->step >= len);
                if (eng->step >= len) {
                    eng->step = 0u;
                    eng->wraps++;
                }
                if (bar_boundary && eng->pending_op != LMX_OP_NONE) {
                    uint8_t op = eng->pending_op;
                    uint8_t arg = eng->pending_arg;
                    uint32_t seed = eng->pending_seed;
                    eng->pending_op = LMX_OP_NONE;
                    apply_track_op(eng, op, arg, seed);
                }
                eng->step_len = lmx_engine_step_len_for(eng, eng->step);
            }
        }
        done += sub;
    }
}

bool lmx_engine_post_play(lmx_engine_t *eng, bool start)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = (uint8_t)(start ? LMX_CMD_PLAY : LMX_CMD_STOP) };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_gen(lmx_engine_t *eng, uint8_t cmd_type, uint8_t arg, uint32_t seed)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = cmd_type, .a = arg, .i32 = (int32_t)seed };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_undo(lmx_engine_t *eng)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_UNDO };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_chop_keys(lmx_engine_t *eng, uint32_t key_mask, uint8_t white_idx, uint8_t black_idx)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_CHOP_KEYS, .a = white_idx, .b = black_idx, .i32 = (int32_t)key_mask };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_load_slot(lmx_engine_t *eng, uint8_t slot)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_LOAD_SLOT, .a = slot };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_midi_byte(lmx_engine_t *eng, uint8_t byte)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_MIDI_BYTE, .a = byte };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_panic(lmx_engine_t *eng)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_PANIC };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_speaker(lmx_engine_t *eng, uint8_t mode)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_SET_SPEAKER, .a = mode };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

size_t lmx_engine_pop_midi_tx(lmx_engine_t *eng, uint8_t *dst, size_t max_len)
{
    if (!eng || !dst || max_len == 0u) return 0u;
    size_t n = 0u;
    while (n < max_len && eng->midi_tx_r != eng->midi_tx_w) {
        dst[n++] = eng->midi_tx_buf[eng->midi_tx_r];
        eng->midi_tx_r = (uint8_t)((eng->midi_tx_r + 1u) & 31u);
    }
    return n;
}

bool lmx_engine_post_live_key(lmx_engine_t *eng, uint8_t key_id, bool pressed)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_LIVE_KEY, .a = key_id, .b = pressed ? 1u : 0u };
    return lmx_spsc_push(&eng->cmd_q, &m);
}

bool lmx_engine_post_clear_user(lmx_engine_t *eng)
{
    if (!eng) return false;
    lmx_msg_t m = { .type = LMX_CMD_CLEAR_USER };
    return lmx_spsc_push(&eng->cmd_q, &m);
}
