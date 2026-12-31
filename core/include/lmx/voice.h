/* LEADMATRIX v1.0.0 - Dual-Osc / Hard-Sync / Cross-FM Solo Lead Voice & Generator API */
#ifndef LMX_VOICE_H
#define LMX_VOICE_H

#include "lmx/dsp.h"

#define LMX_SCOPE_LEN 128u

typedef struct {
    float    sr, inv_sr;
    uint8_t  speaker_mode;

    /* Dual-Oscillator + Hard-Sync + Cross-FM Lead Core */
    float    ph1, ph2, ph_sync;
    float    pitch_cur, pitch_tgt;
    float    blip_env;     /* Fast pitch/bite attack transient (4..30 ms) */
    float    vib_phase;
    float    vib_delay;    /* Smooth vibrato fade-in on held notes */

    /* 4-pole ZDF 24 dB/oct Ladder Filter + Presence Contour + Anti-Harshness Tamer */
    float    s[4];
    float    g_lad, k_res;
    lmx_svf_t body_bp;
    lmx_svf_t harsh_lp;

    /* Filter Contour Envelope + Fast Dynamic VCA ADSR */
    float    feg_lvl;
    float    acc_env;
    float    vca_lvl;
    uint8_t  vca_stage; /* 0=idle 1=atk 2=dec 3=sus 4=rel */
    bool     gate, active, accented_note;

    /* Smoothed control-rate knobs */
    float    sm_cut, sm_res, sm_envm, sm_dec, sm_acc, sm_wave, sm_bite, sm_vib, sm_drv, sm_tune;
    uint32_t ctrl_left;

    /* UI & Reactive Cyber-Fox Mascot Telemetry */
    float    ui_cutoff_norm;
    float    ui_reso_norm;
    float    ui_accent_flash;
    float    ui_slide_amt;
    float    peak;
    int8_t   scope[LMX_SCOPE_LEN];
    uint32_t scope_w, scope_div;
} lmx_303_t;

void lmx_303_init(lmx_303_t *v, float sr);
void lmx_303_set_speaker(lmx_303_t *v, uint8_t mode);
void lmx_303_note_on(lmx_303_t *v, uint8_t midi_note, bool accent, bool slide);
void lmx_303_note_off(lmx_303_t *v);
void lmx_303_all_off(lmx_303_t *v);
void lmx_303_render(lmx_303_t *v, const lmx_track_t *trk, float *out_mono, uint32_t n);

/* ---------- Cohesive Melodic Lead Generator & 4+4 Alterers ---------- */
uint8_t     lmx_track_length_steps(const lmx_track_t *t);
uint8_t     lmx_step_to_midi(const lmx_track_t *t, const lmx_step_t *st);
const char *lmx_scale_name(uint8_t scale);
void        lmx_track_init_default(lmx_track_t *t, uint32_t *rng);

void lmx_gen_randomize_params(lmx_track_t *t, uint32_t *rng);
void lmx_gen_full(lmx_track_t *t, uint32_t *rng);
void lmx_gen_rhythm(lmx_track_t *t, uint32_t *rng);
void lmx_gen_inspire(lmx_track_t *t, const lmx_track_t *user_src, uint32_t *rng);
void lmx_gen_melody(lmx_track_t *t, uint32_t *rng);
void lmx_alter_melody(lmx_track_t *t, uint8_t level_1_4, uint32_t *rng);
void lmx_alter_rhythm(lmx_track_t *t, uint8_t level_1_4, uint32_t *rng);

#endif
