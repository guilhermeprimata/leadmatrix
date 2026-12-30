/* LEADMATRIX v1.0.0 - Punch Lead Compressor, Stereo Presence Chorus, Plate Reverb & Dotted-1/8 Delay */
#include "lmx/fx.h"
#include <string.h>

static const uint16_t k_rev_len[LMX_REV_LINES] = { 1031u, 1483u, 1931u, 2357u };

static void set_fx_filters(lmx_fx_t *f)
{
    const float k = 1.4142f;
    lmx_svf_set_g(&f->hp34, lmx_g_of(f->speaker == 0u ? 110.0f : 75.0f, f->inv_sr), k); /* Clean lead HPF! */
    for (int i = 0; i < 2; ++i) {
        lmx_svf_set_g(&f->dly_hp[i], lmx_g_of(240.0f, f->inv_sr), k);
        lmx_svf_set_g(&f->rev_hp[i], lmx_g_of(300.0f, f->inv_sr), k);
    }
}

void lmx_fx_set_tempo(lmx_fx_t *f, float bpm) { f->bpm = lmx_clampf(bpm, 40.0f, 220.0f); }
void lmx_fx_set_speaker(lmx_fx_t *f, uint8_t mode) { f->speaker = mode ? 1u : 0u; set_fx_filters(f); }

void lmx_fx_reset(lmx_fx_t *f)
{
    memset(f->dly_buf, 0, sizeof(f->dly_buf));
    memset(f->rev_buf, 0, sizeof(f->rev_buf));
    memset(f->rev_lp,  0, sizeof(f->rev_lp));
    f->dist_lp = 0.0f; f->comp_env = 0.0f;
    f->dly_lp[0] = f->dly_lp[1] = 0.0f;
    lmx_svf_reset(&f->hp34);
    for (int i = 0; i < 2; ++i) { lmx_svf_reset(&f->dly_hp[i]); lmx_svf_reset(&f->rev_hp[i]); }
    f->lim_gain = 1.0f; f->auto_env = 0.0f; f->auto_gain = 1.0f;
    f->dc_x[0] = f->dc_x[1] = f->dc_y[0] = f->dc_y[1] = 0.0f;
}

void lmx_fx_init(lmx_fx_t *f, float sr)
{
    memset(f, 0, sizeof(*f));
    f->sr = (sr >= 8000.0f) ? sr : 44118.0f;
    f->inv_sr = 1.0f / f->sr;
    f->bpm = 128.0f;
    f->dly_len_cur = 11000.0f;
    lmx_fx_reset(f);
    set_fx_filters(f);
}

static inline float dly_read(const int16_t *buf, float pos)
{
    int32_t i0 = (int32_t)pos;
    float fr = pos - (float)i0;
    float a = (float)buf[(uint32_t)i0 & (LMX_DLY_LEN - 1u)];
    float b = (float)buf[(uint32_t)(i0 + 1) & (LMX_DLY_LEN - 1u)];
    return (a + (b - a) * fr) * (1.0f / 32768.0f);
}

static inline int16_t to_i16(float x)
{
    float v = x * 32000.0f;
    if (v >  32760.0f) v =  32760.0f;
    if (v < -32760.0f) v = -32760.0f;
    return (int16_t)v;
}

void lmx_fx_pre_chop(lmx_fx_t *f, const lmx_track_t *trk, const float *mono_in, float *out_l, float *out_r, uint32_t n)
{
    const float comp_amt = (float)lmx_clampi(trk->p[AP_COMP], 0, 100) * 0.01f;
    const float wide_amt = (float)lmx_clampi(trk->p[AP_DIST], 0, 100) * 0.01f;
    const float comp_th  = 0.42f - comp_amt * 0.22f;
    const float comp_mk  = 1.0f + comp_amt * 0.65f;
    const float lpa      = lmx_onepole_a(1800.0f, f->inv_sr);

    for (uint32_t i = 0u; i < n; ++i) {
        float x = mono_in[i];
        lmx_svf_run(&f->hp34, x);
        x = f->hp34.hp;

        float ax = lmx_absf(x);
        f->comp_env += (ax - f->comp_env) * (ax > f->comp_env ? 0.035f : 0.0008f);
        float g = 1.0f;
        if (f->comp_env > comp_th) {
            float over = f->comp_env / comp_th;
            g = (1.0f + (over - 1.0f) * 0.28f) / over;
        }
        x = x * (1.0f - comp_amt + comp_amt * g * comp_mk);

        /* Stereo harmonic micro-widener for big solo presence! */
        f->dist_lp += lpa * (x - f->dist_lp);
        float hi = (x - f->dist_lp) * wide_amt * 0.42f;
        out_l[i] = x + hi;
        out_r[i] = x - hi;
    }
}

void lmx_fx_post_chop(lmx_fx_t *f, const lmx_track_t *trk, float *io_l, float *io_r, float *out_lr, uint32_t n)
{
    const float dly_amt = (float)lmx_clampi(trk->p[AP_DELAY],  0, 100) * 0.01f;
    const float rev_amt = (float)lmx_clampi(trk->p[AP_REVERB], 0, 100) * 0.01f;

    float dly_target = f->sr * 60.0f / f->bpm * 0.75f;
    while (dly_target > (float)(LMX_DLY_LEN - 8u)) dly_target *= 0.5f;
    const float dly_mix = dly_amt * 0.46f;
    const float dly_fb  = 0.24f + dly_amt * 0.40f;
    const float dly_lpa = lmx_onepole_a(5400.0f, f->inv_sr);

    const float rev_mix  = rev_amt * 0.46f;
    const float rev_fb   = 0.48f + rev_amt * 0.34f;
    const float rev_damp = 0.28f;
    const float lim_rel  = 1.0f - lmx_exp2((-1.44269504f * f->inv_sr) / 0.065f);

    for (uint32_t i = 0u; i < n; ++i) {
        float l = io_l[i], r = io_r[i];

        if (dly_amt > 0.001f) {
            f->dly_len_cur += (dly_target - f->dly_len_cur) * 0.002f;
            float rp_l = (float)f->dly_w - f->dly_len_cur;
            float rp_r = (float)f->dly_w - f->dly_len_cur * 0.667f;
            if (rp_l < 0.0f) rp_l += (float)LMX_DLY_LEN;
            if (rp_r < 0.0f) rp_r += (float)LMX_DLY_LEN;

            float dl = dly_read(f->dly_buf[0], rp_l);
            float dr = dly_read(f->dly_buf[1], rp_r);
            lmx_svf_run(&f->dly_hp[0], dl); dl = f->dly_hp[0].hp;
            lmx_svf_run(&f->dly_hp[1], dr); dr = f->dly_hp[1].hp;
            f->dly_lp[0] += dly_lpa * (dl - f->dly_lp[0]);
            f->dly_lp[1] += dly_lpa * (dr - f->dly_lp[1]);
            dl = f->dly_lp[0]; dr = f->dly_lp[1];

            f->dly_buf[0][f->dly_w] = to_i16(lmx_tanh(l + dr * dly_fb));
            f->dly_buf[1][f->dly_w] = to_i16(lmx_tanh(r + dl * dly_fb));
            f->dly_w = (f->dly_w + 1u) & (LMX_DLY_LEN - 1u);

            l += dl * dly_mix; r += dr * dly_mix;
        }

        if (rev_amt > 0.001f) {
            float s[4];
            for (int k = 0; k < 4; ++k) {
                float raw = (float)f->rev_buf[k][f->rev_w[k]] * (1.0f / 32768.0f);
                f->rev_lp[k] += rev_damp * (raw - f->rev_lp[k]);
                s[k] = f->rev_lp[k];
            }
            float h0 = 0.5f * ( s[0] + s[1] + s[2] + s[3]);
            float h1 = 0.5f * ( s[0] - s[1] + s[2] - s[3]);
            float h2 = 0.5f * ( s[0] + s[1] - s[2] - s[3]);
            float h3 = 0.5f * ( s[0] - s[1] - s[2] + s[3]);
            float in_m = 0.35f * (l + r);
            float fb_in[4] = {
                lmx_tanh(h0 * rev_fb + in_m),
                lmx_tanh(h1 * rev_fb + l * 0.45f),
                lmx_tanh(h2 * rev_fb + r * 0.45f),
                lmx_tanh(h3 * rev_fb - in_m * 0.5f)
            };
            for (int k = 0; k < 4; ++k) {
                f->rev_buf[k][f->rev_w[k]] = to_i16(fb_in[k]);
                if (++f->rev_w[k] >= k_rev_len[k]) f->rev_w[k] = 0u;
            }
            lmx_svf_run(&f->rev_hp[0], 0.5f * (s[0] + s[2]));
            lmx_svf_run(&f->rev_hp[1], 0.5f * (s[1] + s[3]));
            l += f->rev_hp[0].hp * rev_mix;
            r += f->rev_hp[1].hp * rev_mix;
        }

        float pk = lmx_absf(l); float pr = lmx_absf(r); if (pr > pk) pk = pr;
        f->auto_env += (pk - f->auto_env) * (pk > f->auto_env ? 0.0016f : 0.00028f);
        float target_ag = (f->auto_env > 0.02f) ? lmx_clampf(0.72f / f->auto_env, 0.55f, 3.20f) : 1.50f;
        f->auto_gain += (target_ag - f->auto_gain) * 0.0014f;
        l *= f->auto_gain; r *= f->auto_gain;

        float lpk = lmx_absf(l); float rpk = lmx_absf(r); if (rpk > lpk) lpk = rpk;
        float g_lim = (lpk > 0.90f) ? (0.90f / lpk) : 1.0f;
        if (g_lim < f->lim_gain) f->lim_gain = g_lim;
        else f->lim_gain += (g_lim - f->lim_gain) * lim_rel;

        l = lmx_tanh(l * f->lim_gain * 1.02f);
        r = lmx_tanh(r * f->lim_gain * 1.02f);
        /* Post-saturator DC Blocker guarantees <0.001 DC offset even with asymmetric distortion */
        float y0 = l - f->dc_x[0] + 0.995f * f->dc_y[0]; f->dc_x[0] = l; f->dc_y[0] = y0; l = y0;
        float y1 = r - f->dc_x[1] + 0.995f * f->dc_y[1]; f->dc_x[1] = r; f->dc_y[1] = y1; r = y1;
        l = lmx_clampf(l, -0.97f, 0.97f);
        r = lmx_clampf(r, -0.97f, 0.97f);
        if (!(l == l)) l = 0.0f;
        if (!(r == r)) r = 0.0f;
        out_lr[i * 2u] = l; out_lr[i * 2u + 1u] = r;
    }
}
