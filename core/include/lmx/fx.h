/* LEADMATRIX v2.0.0 - 1-Knob Audio FX Macros + Speaker-Safe Limiter */
#ifndef LMX_FX_H
#define LMX_FX_H

#include "lmx/dsp.h"

#define LMX_DLY_LEN 16384u
#define LMX_REV_LINES 4u
#define LMX_REV_MAX 2400u

typedef struct {
    float sr, inv_sr, bpm;
    uint8_t speaker;

    /* Distortion (1-knob) */
    float dist_lp;

    /* Compressor (1-knob) */
    float comp_env;

    /* Synced 1/8D Stereo Ping-Pong Delay (1-knob) */
    int16_t dly_buf[2][LMX_DLY_LEN];
    uint32_t dly_w;
    float dly_len_cur, dly_lp[2];
    lmx_svf_t dly_hp[2];

    /* Compact 4-line FDN Reverb (1-knob) */
    float rev_buf[LMX_REV_LINES][LMX_REV_MAX];
    uint32_t rev_w[LMX_REV_LINES];
    float rev_lp[LMX_REV_LINES];
    lmx_svf_t rev_hp[2];

    /* Master cone-protection HPF, DC blocker & brickwall limiter */
    lmx_svf_t hp34;
    float lim_gain, auto_env, auto_gain, dc_x[2], dc_y[2];
    float peak_l, peak_r, gr_meter;
} lmx_fx_t;

void lmx_fx_init(lmx_fx_t *f, float sr);
void lmx_fx_reset(lmx_fx_t *f);
void lmx_fx_set_tempo(lmx_fx_t *f, float bpm);
void lmx_fx_set_speaker(lmx_fx_t *f, uint8_t mode);

void lmx_fx_pre_chop(lmx_fx_t *f, const lmx_track_t *trk, const float *mono_in, float *out_l, float *out_r, uint32_t n);
void lmx_fx_post_chop(lmx_fx_t *f, const lmx_track_t *trk, float *io_l, float *io_r, float *out_lr, uint32_t n);

#endif
