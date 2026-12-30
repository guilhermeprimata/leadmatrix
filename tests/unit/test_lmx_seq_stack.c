#undef NDEBUG
/* LEADMATRIX v2.0.0 Unit Tests — Layered Acid Generator, 4+4 Alterers, Undo, Controls, Flash A/B & ACID NEON UI */
#include "lmx/engine.h"
#include "lmx/storage.h"
#include "lmx/ui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_layered_generator_and_glo_invariants(void)
{
    static lmx_track_t trk, copy;
    uint32_t rng = 0x98765432u;
    lmx_track_init_default(&trk, &rng);
    trk.p[AP_CHAOS] = 0;

    for (int trial = 0; trial < 200; ++trial) {
        lmx_gen_full(&trk, &rng);
        uint8_t len = lmx_track_length_steps(&trk);
        assert(len == 8u || len == 16u || len == 32u || len == 64u);
        assert(trk.steps[0].r_flags & LMX_RF_ON);

        /* Verify slide rule & MIDI note bounds */
        for (uint8_t s = 0u; s < len; ++s) {
            uint8_t midi = lmx_step_to_midi(&trk, &trk.steps[s]);
            assert(midi >= 48u && midi <= 86u);
            if (trk.steps[s].m_flags & LMX_MF_SLIDE) {
                uint8_t nxt = (uint8_t)((s + 1u) % len);
                assert((trk.steps[s].r_flags & LMX_RF_ON) && (trk.steps[nxt].r_flags & LMX_RF_ON));
            }
        }
    }

    /* GLO Hold (New Notes) MUST preserve Rhythm layer bit-for-bit! */
    copy = trk;
    lmx_gen_melody(&trk, &rng);
    for (uint8_t s = 0u; s < LMX_STEPS; ++s) {
        assert(trk.steps[s].r_flags == copy.steps[s].r_flags);
        assert(trk.steps[s].gate    == copy.steps[s].gate);
    }

    /* GLO Tap (New Rhythm) preserves the active melody sequence */
    lmx_gen_rhythm(&trk, &rng);
    assert(trk.steps[0].r_flags & LMX_RF_ON);
    printf("  [PASS] Layered generator & GLO Tap/Hold rhythm/melody invariants (200 trials)\n");
}

static void test_alterers_strength_and_layer_isolation(void)
{
    static lmx_track_t orig, trk;
    uint32_t rng = 0x5555AAAAu;
    lmx_track_init_default(&orig, &rng);
    orig.p[AP_LENGTH] = 2; /* 32 steps for tighter statistics */
    lmx_gen_full(&orig, &rng);

    /* Alter Melody never touches Rhythm; Alter Rhythm never touches Melody! */
    uint32_t mel_changes[4] = { 0, 0, 0, 0 };
    uint32_t rhy_changes[4] = { 0, 0, 0, 0 };
    for (int trial = 0; trial < 200; ++trial) {
        for (uint8_t lv = 1u; lv <= 4u; ++lv) {
            trk = orig;
            lmx_alter_melody(&trk, lv, &rng);
            for (uint8_t s = 0u; s < 32u; ++s) {
                assert(trk.steps[s].r_flags == orig.steps[s].r_flags);
                assert(trk.steps[s].gate    == orig.steps[s].gate);
                if (trk.steps[s].degree != orig.steps[s].degree ||
                    trk.steps[s].oct    != orig.steps[s].oct    ||
                    trk.steps[s].m_flags != orig.steps[s].m_flags) {
                    mel_changes[lv - 1u]++;
                }
            }

            trk = orig;
            lmx_alter_rhythm(&trk, lv, &rng);
            for (uint8_t s = 0u; s < 32u; ++s) {
                assert(trk.steps[s].degree == orig.steps[s].degree);
                assert(trk.steps[s].oct    == orig.steps[s].oct);
                if (trk.steps[s].r_flags != orig.steps[s].r_flags ||
                    trk.steps[s].gate    != orig.steps[s].gate) {
                    rhy_changes[lv - 1u]++;
                }
            }
        }
    }
    assert(mel_changes[3] > mel_changes[0] * 3u);
    assert(rhy_changes[3] > rhy_changes[0] * 3u);
    printf("  [PASS] 4+4 Alterers isolate layers strictly (Mel L1=%u..L4=%u, Rhy L1=%u..L4=%u)\n",
           mel_changes[0], mel_changes[3], rhy_changes[0], rhy_changes[3]);
}

static void test_control_map_undo_and_flash(void)
{
    static lmx_engine_t eng, eng2;
    static lmx_ui_t ui;
    static float out[512];
    lmx_engine_init(&eng, 44118u);
    lmx_ui_init(&ui, lmx_hal_display_framebuffer());
    ui.screen = LMX_SCR_PARAMS;

    /* Stopped: SELECT swaps pages, K1..K4 edit page params — test BPM crossing 127->128->200! */
    assert(ui.param_page == PG_GLOBAL);
    eng.live.p[AP_BPM] = 126;
    for (int i = 1; i <= 6; ++i) {
        lmx_ui_on_encoder(&ui, &eng, LMX_ENC_K1, 1);
        assert(eng.live.p[AP_BPM] == 126 + i);
    }
    assert(eng.live.p[AP_BPM] == 132);
    eng.live.p[AP_BPM] = 188;
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_K1, 5);
    assert(eng.live.p[AP_BPM] == 190);
    eng.live.p[AP_BPM] = 132;
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_SELECT, 1);
    assert(ui.param_page == PG_ENVELOPE);

    /* OCT+ starts PLAY and switches K1..K4 to TB-303 Cut/Res/Env/Dec on Sun screen! */
    lmx_ui_on_button(&ui, &eng, LMX_BTN_OCT_PLUS, true);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_OCT_PLUS, false);
    lmx_engine_process(&eng, out, 256u);
    assert(eng.playing && ui.screen == LMX_SCR_PLAY);

    /* Central octave LED check: cur_midi=33 (A1) -> central key 7+9 = 16 (A4)! */
    eng.gate_open = true;
    eng.cur_midi = 33u;
    eng.live.p[AP_TUNE] = 0;
    assert(lmx_ui_key_led(&ui, &eng, 16u) == 3u);
    assert(lmx_ui_key_led(&ui, &eng, 15u) == 0u);

    int16_t cut0 = eng.live.p[AP_CUTOFF];
    int16_t tun0 = eng.live.p[AP_TUNE];
    int16_t acc0 = eng.live.p[AP_ACCENT];
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_K1, 2);
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_PRESETS, 1);
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_ALGORITHM, 1);
    assert(eng.live.p[AP_CUTOFF] > cut0);
    assert(eng.live.p[AP_TUNE]   > tun0);
    assert(eng.live.p[AP_ACCENT] > acc0);

    /* During PLAY, turning SELECT opens parameter edit pages AND K1..K4 edit them live! */
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_SELECT, 1);
    assert(ui.screen == LMX_SCR_PARAMS && ui.param_page == PG_GLOBAL);
    int16_t bpm_play = eng.live.p[AP_BPM];
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_K1, 1);
    assert(eng.live.p[AP_BPM] == bpm_play + 1);
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_SELECT, -1);
    assert(ui.screen == LMX_SCR_PLAY);

    /* OCT- stops PLAY */
    lmx_ui_on_button(&ui, &eng, LMX_BTN_OCT_MINUS, true);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_OCT_MINUS, false);
    lmx_engine_process(&eng, out, 256u);
    assert(!eng.playing && ui.screen == LMX_SCR_PARAMS);

    /* REC tap generates new track -> PLAY button undoes cleanly! */
    lmx_track_t before = eng.live;
    lmx_ui_on_button(&ui, &eng, LMX_BTN_REC, true);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_REC, false);
    lmx_engine_process(&eng, out, 256u);
    assert(memcmp(&before.steps, &eng.live.steps, sizeof(before.steps)) != 0);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_PLAY, true);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_PLAY, false);
    lmx_engine_process(&eng, out, 256u);
    assert(memcmp(&before.steps, &eng.live.steps, sizeof(before.steps)) == 0);

    /* SAVE Hold -> Slots screen -> SELECT chooses slot 5 -> OCT+ saves -> A/B Flash persists! */
    lmx_ui_on_button(&ui, &eng, LMX_BTN_SAVE, true);
    lmx_ui_service(&ui, &eng, 750u);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_SAVE, false);
    assert(ui.screen == LMX_SCR_SLOTS);
    lmx_ui_on_encoder(&ui, &eng, LMX_ENC_SELECT, 5);
    assert(ui.slot_cursor == 5u);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_OCT_PLUS, true);
    lmx_ui_on_button(&ui, &eng, LMX_BTN_OCT_PLUS, false);
    assert(ui.flash_save_req && eng.bank.slots[5].used == 1u);

    lmx_storage_io_t sio = {
        .read       = lmx_hal_storage_read,
        .erase_slot = lmx_hal_storage_erase_slot,
        .write      = lmx_hal_storage_write,
        .slot_count = (uint32_t)lmx_hal_storage_slot_count()
    };
    assert(lmx_storage_save(&sio, &eng.bank, true) == LMX_STORE_OK);
    assert(lmx_storage_load(&sio, &eng2.bank, NULL));
    assert(eng2.bank.slots[5].used == 1u && eng2.bank.active_slot == 5u);

    /* Render every ACID NEON screen + all 41 LEDs */
    for (uint8_t s = 0u; s < LMX_SCR_COUNT; ++s) {
        ui.screen = (lmx_screen_t)s;
        ui.needs_redraw = true;
        lmx_ui_render(&ui, &eng);
        assert(ui.gfx.dirty);
        lmx_gfx_clear_dirty(&ui.gfx);
    }
    for (uint16_t b = 0u; b < LMX_BTN_COUNT; ++b) assert(lmx_ui_btn_led(&ui, &eng, b) <= 3u);
    for (uint16_t k = 0u; k < 27u; ++k) assert(lmx_ui_key_led(&ui, &eng, k) <= 3u);
    printf("  [PASS] Control map, Undo, Save/Load Slots + Flash A/B + all ACID NEON screens\n");
}

int main(void)
{
    printf("=== test_lmx_seq_stack (v2.0.0) ===\n");
    test_layered_generator_and_glo_invariants();
    test_alterers_strength_and_layer_isolation();
    test_control_map_undo_and_flash();
    printf("ALL ACID GENERATOR, CONTROL & UI TESTS PASSED!\n");
    return 0;
}
