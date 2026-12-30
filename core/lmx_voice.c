/* LEADMATRIX v1.0.0 - Fast, Punchy, Contoured Solo Lead Synthesizer Engine
 * Dual-Oscillator PolyBLEP Saw/Pulse + Hard-Sync + Cross-FM Bite + 24dB ZDF Ladder +
 * Delayed Expressive Vibrato + Auto-Glide + FM-1 Midrange Body & Anti-Harshness Contour. */
#include "lmx/voice.h"
#include <string.h>

float lmx_sin_tab[256];
static bool g_dsp_tab_ready = false;

void lmx_dsp_tables_init(void)
{
    if (g_dsp_tab_ready) return;
    for (int i = 0; i < 256; ++i) {
        lmx_sin_tab[i] = sinf(LMX_TWO_PI * (float)i * (1.0f / 256.0f));
    }
    g_dsp_tab_ready = true;
}

static inline float lead_decay_coef(float tau_s, float inv_sr)
{
    if (tau_s < 0.001f) tau_s = 0.001f;
    return lmx_exp2((-1.44269504f * inv_sr) / tau_s);
}

void lmx_303_init(lmx_303_t *v, float sr)
{
    memset(v, 0, sizeof(*v));
    lmx_dsp_tables_init();
    v->sr = (sr >= 8000.0f) ? sr : 44118.0f;
    v->inv_sr = 1.0f / v->sr;
    v->pitch_cur = 60.0f;
    v->pitch_tgt = 60.0f;
    v->sm_cut = 54.0f; v->sm_res = 34.0f; v->sm_envm = 62.0f;
    v->sm_dec = 42.0f; v->sm_acc = 68.0f; v->sm_wave = 35.0f;
    v->sm_bite = 48.0f; v->sm_vib = 38.0f; v->sm_drv = 36.0f; v->sm_tune = 0.0f;

    lmx_svf_reset(&v->body_bp);
    lmx_svf_reset(&v->harsh_lp);
    lmx_svf_set_g(&v->body_bp,  lmx_g_of(950.0f,  v->inv_sr), 1.6f);
    lmx_svf_set_g(&v->harsh_lp, lmx_g_of(7600.0f, v->inv_sr), 1.3f);
}

void lmx_303_set_speaker(lmx_303_t *v, uint8_t mode)
{
    v->speaker_mode = mode ? 1u : 0u;
    lmx_svf_set_g(&v->harsh_lp, lmx_g_of(v->speaker_mode ? 9800.0f : 7200.0f, v->inv_sr), 1.3f);
}

void lmx_303_note_on(lmx_303_t *v, uint8_t midi_note, bool accent, bool slide)
{
    v->pitch_tgt = (float)midi_note;
    if (!slide || !v->active) {
        v->pitch_cur = v->pitch_tgt;
        v->feg_lvl   = 1.0f;
        v->blip_env  = 1.0f; /* Snappy brass/lead attack transient! */
        v->vib_delay = 0.0f;
        v->vca_stage = 1u;
    } else {
        /* Smooth legato glide with gentle contour re-bump */
        v->feg_lvl = lmx_maxf(v->feg_lvl, 0.55f);
        v->ui_slide_amt = 1.0f;
    }
    v->accented_note = accent;
    if (accent) {
        v->acc_env = lmx_minf(v->acc_env + 0.72f, 1.45f);
        v->ui_accent_flash = 1.0f;
    } else {
        v->acc_env *= 0.65f;
    }
    v->gate = true;
    v->active = true;
}

void lmx_303_note_off(lmx_303_t *v)
{
    v->gate = false;
    if (v->active) v->vca_stage = 4u;
}

void lmx_303_all_off(lmx_303_t *v)
{
    v->gate = false; v->active = false;
    v->vca_stage = 0u; v->vca_lvl = 0.0f; v->feg_lvl = 0.0f;
    v->blip_env = 0.0f; v->acc_env = 0.0f; v->peak = 0.0f;
    memset(v->s, 0, sizeof(v->s));
    lmx_svf_reset(&v->body_bp); lmx_svf_reset(&v->harsh_lp);
}

void lmx_303_render(lmx_303_t *v, const lmx_track_t *trk, float *out_mono, uint32_t n)
{
    const float env_a = (float)lmx_clampi(trk->p[AP_ENV_A], 0, 100) * 0.01f;
    const float env_d = (float)lmx_clampi(trk->p[AP_ENV_D], 0, 100) * 0.01f;
    const float env_s = (float)lmx_clampi(trk->p[AP_ENV_S], 0, 100) * 0.01f;
    const float env_r = (float)lmx_clampi(trk->p[AP_ENV_R], 0, 100) * 0.01f;

    /* Fast, punchy lead ADSR (Attack 1ms..280ms, Decay 35ms..2.0s, Release 18ms..1.5s) */
    const float atk_s = 0.0012f + env_a * env_a * 0.28f;
    const float dec_s = 0.035f  + env_d * env_d * 1.95f;
    const float rel_s = 0.018f  + env_r * env_r * 1.45f;
    const float atk_inc   = v->inv_sr / atk_s;
    const float dec_coef  = lead_decay_coef(dec_s, v->inv_sr);
    const float rel_coef  = lead_decay_coef(rel_s, v->inv_sr);
    const float blip_coef = lead_decay_coef(0.016f, v->inv_sr); /* 16 ms attack snap! */
    const float slide_a   = 1.0f - lead_decay_coef(0.038f, v->inv_sr);

    float feg_coef = lead_decay_coef(0.18f, v->inv_sr);
    float inc1 = 0.01f, inc2 = 0.01f, inc_sync = 0.01f;
    float sync_mix = 0.0f, fm_amt = 0.0f, pulse_mix = 0.0f, drv_gain = 1.2f, body_mix = 0.25f;
    float blk_pk = 0.0f;

    for (uint32_t i = 0u; i < n; ++i) {
        if (v->ctrl_left == 0u) {
            v->ctrl_left = LMX_CTRL_BLOCK;
            const float sm = 0.08f;
            v->sm_cut  += ((float)lmx_clampi(trk->p[AP_CUTOFF],  0, 100) - v->sm_cut)  * sm;
            v->sm_res  += ((float)lmx_clampi(trk->p[AP_RESO],    0, 100) - v->sm_res)  * sm;
            v->sm_envm += ((float)lmx_clampi(trk->p[AP_ENVMOD],  0, 100) - v->sm_envm) * sm;
            v->sm_dec  += ((float)lmx_clampi(trk->p[AP_DECAY],   0, 100) - v->sm_dec)  * sm;
            v->sm_acc  += ((float)lmx_clampi(trk->p[AP_ACCENT],  0, 100) - v->sm_acc)  * sm;
            v->sm_wave += ((float)lmx_clampi(trk->p[AP_WAVE],    0, 100) - v->sm_wave) * sm;
            v->sm_bite += ((float)lmx_clampi(trk->p[AP_CONTOUR], 0, 100) - v->sm_bite) * sm;
            v->sm_vib  += ((float)lmx_clampi(trk->p[AP_WARM],    0, 100) - v->sm_vib)  * sm;
            v->sm_drv  += ((float)lmx_clampi(trk->p[AP_SATUR],   0, 100) - v->sm_drv)  * sm;
            v->sm_tune += ((float)lmx_clampi(trk->p[AP_TUNE],  -12,  12) - v->sm_tune) * sm;

            float fdec_s = 0.040f + (v->sm_dec * 0.01f) * (v->sm_dec * 0.01f) * 1.10f;
            feg_coef = lead_decay_coef(fdec_s, v->inv_sr);

            /* Delayed vibrato (5.6 Hz musical lead vibrato fading in over ~180 ms) */
            float dt_ctrl = (float)LMX_CTRL_BLOCK * v->inv_sr;
            v->vib_phase += 5.6f * dt_ctrl;
            if (v->vib_phase >= 1.0f) v->vib_phase -= 1.0f;
            if (v->gate) {
                v->vib_delay += dt_ctrl * 3.8f;
                if (v->vib_delay > 1.0f) v->vib_delay = 1.0f;
            }
            float vib_semi = lmx_sin_phase(v->vib_phase) * (v->sm_vib * 0.01f) * 0.36f * v->vib_delay;

            /* Fast attack pitch blip + legato pitch glide */
            v->pitch_cur += (v->pitch_tgt - v->pitch_cur) * lmx_clampf(slide_a * (float)LMX_CTRL_BLOCK, 0.04f, 0.95f);
            float blip_semi = v->blip_env * (v->sm_bite * 0.01f) * 0.45f;
            float f1 = lmx_midi_hz(v->pitch_cur + v->sm_tune + vib_semi + blip_semi);

            /* Wave topology morph: 0..33 = Saw/Pulse, 34..66 = Hard-Sync Lead, 67..100 = Cross-FM / 5th Supersaw */
            float wn = v->sm_wave * 0.01f;
            pulse_mix = lmx_clampf(wn * 2.2f, 0.0f, 1.0f) * (1.0f - lmx_clampf((wn - 0.55f) * 2.5f, 0.0f, 1.0f));
            sync_mix  = lmx_clampf((wn - 0.25f) * 2.4f, 0.0f, 1.0f) * (1.0f - lmx_clampf((wn - 0.72f) * 3.5f, 0.0f, 1.0f));
            fm_amt    = (v->sm_bite * 0.01f) * (0.25f + 0.75f * lmx_clampf((wn - 0.45f) * 1.9f, 0.0f, 1.0f));

            float det_ratio = (wn > 0.78f) ? 1.4983f : 1.0055f; /* Lush Supersaw detune -> Heroic 5th at >78% */
            float sync_mult = 1.35f + (v->sm_bite * 0.01f) * 2.4f + v->feg_lvl * 1.6f;

            inc1     = f1 * v->inv_sr;
            inc2     = f1 * det_ratio * v->inv_sr;
            inc_sync = f1 * sync_mult * v->inv_sr;

            /* 24 dB/oct ZDF Ladder Cutoff with Contour Envelope + Accent Bite */
            float cut_n  = v->sm_cut * 0.01f;
            float res_n  = v->sm_res * 0.01f;
            float envm_n = v->sm_envm * 0.01f;
            float acc_n  = (v->sm_acc * 0.01f) * v->acc_env;
            float eff_cut = lmx_clampf(cut_n + v->feg_lvl * envm_n * 0.62f + acc_n * 0.28f + v->blip_env * 0.16f, 0.05f, 0.98f);
            float fc = 180.0f * lmx_exp2(eff_cut * 6.0f); /* 180 Hz .. 11.5 kHz */
            v->g_lad = lmx_g_of(fc, v->inv_sr);
            v->k_res = res_n * 3.35f; /* Strong biting lead resonance without runaway screech */

            drv_gain = 1.15f + (v->sm_drv * 0.01f) * 2.4f + acc_n * 0.65f;
            body_mix = (v->speaker_mode == 0u ? 0.34f : 0.16f) + (v->sm_drv * 0.01f) * 0.22f;

            v->ui_cutoff_norm = eff_cut;
            v->ui_reso_norm   = res_n;
            v->ui_accent_flash *= 0.90f;
            v->ui_slide_amt    *= 0.90f;
        }
        v->ctrl_left--;

        v->feg_lvl  *= feg_coef;
        v->blip_env *= blip_coef;

        if (v->vca_stage == 1u) {
            v->vca_lvl += atk_inc;
            if (v->vca_lvl >= 1.0f) { v->vca_lvl = 1.0f; v->vca_stage = 2u; }
        } else if (v->vca_stage == 2u) {
            v->vca_lvl = env_s + (v->vca_lvl - env_s) * dec_coef;
            if (lmx_absf(v->vca_lvl - env_s) < 0.002f) v->vca_stage = 3u;
        } else if (v->vca_stage == 3u) {
            v->vca_lvl += (env_s - v->vca_lvl) * 0.002f;
        } else if (v->vca_stage == 4u) {
            v->vca_lvl *= rel_coef;
            if (v->vca_lvl < 0.0003f) { v->vca_lvl = 0.0f; v->vca_stage = 0u; v->active = false; }
        }

        if (!v->active || v->vca_lvl <= 0.0001f) {
            out_mono[i] = 0.0f;
            continue;
        }

        /* Advance Dual Oscillators + Hard-Sync Slave */
        v->ph1 += inc1;
        bool reset_sync = false;
        if (v->ph1 >= 1.0f) { v->ph1 -= 1.0f; reset_sync = true; }
        v->ph2 += inc2; if (v->ph2 >= 1.0f) v->ph2 -= 1.0f;
        if (reset_sync) v->ph_sync = 0.0f;
        else { v->ph_sync += inc_sync; if (v->ph_sync >= 1.0f) v->ph_sync -= 1.0f; }

        float saw1 = 2.0f * v->ph1 - 1.0f - lmx_polyblep(v->ph1, inc1);
        float sqr1 = (v->ph1 < 0.38f ? 1.0f : -1.0f)
                   + lmx_polyblep(v->ph1, inc1)
                   - lmx_polyblep(v->ph1 >= 0.38f ? v->ph1 - 0.38f : v->ph1 + 0.62f, inc1);
        float saw2 = 2.0f * v->ph2 - 1.0f - lmx_polyblep(v->ph2, inc2);
        float sync_s = 2.0f * v->ph_sync - 1.0f;

        /* Cross-FM Punch */
        float fm_p = v->ph1 + lmx_sin_phase(v->ph2) * fm_amt * (0.28f + 0.35f * v->feg_lvl);
        fm_p -= (float)(int)fm_p; if (fm_p < 0.0f) fm_p += 1.0f;
        float fm_s = lmx_sin_phase(fm_p);

        float osc = saw1 * (1.0f - 0.45f * pulse_mix) + sqr1 * (0.45f * pulse_mix);
        osc = osc * 0.62f + saw2 * 0.38f;
        osc = osc * (1.0f - 0.48f * sync_mix) + sync_s * (0.48f * sync_mix);
        osc = osc * (1.0f - 0.38f * fm_amt) + fm_s * (0.48f * fm_amt);

        /* Pre-filter warm lead drive + 4-pole ZDF 24 dB/oct Ladder */
        float x = lmx_tanh(osc * drv_gain);
        float g = v->g_lad;
        float G = g / (1.0f + g);
        float G2 = G * G, G3 = G2 * G, G4 = G2 * G2;
        float S  = G3 * v->s[0] + G2 * v->s[1] + G * v->s[2] + v->s[3];
        float u  = (x - v->k_res * S) / (1.0f + v->k_res * G4);
        u = lmx_tanh(u);
        for (int st = 0; st < 4; ++st) {
            float vn = (u - v->s[st]) * G;
            float y  = vn + v->s[st];
            v->s[st] = y + vn;
            u = y;
        }
        /* Resonance loudness compensation + midrange presence contour + anti-harshness silk LP */
        float y = u * (1.0f + v->k_res * 0.24f);
        lmx_svf_run(&v->body_bp, y);
        y += v->body_bp.bp * body_mix;
        lmx_svf_run(&v->harsh_lp, y);
        y = v->harsh_lp.lp;

        float acc_g = 1.0f + (v->accented_note ? (v->sm_acc * 0.0038f) : 0.0f);
        float out = y * v->vca_lvl * acc_g * 0.92f;
        out_mono[i] = out;

        float a = lmx_absf(out);
        if (a > blk_pk) blk_pk = a;
        if (++v->scope_div >= 3u) {
            v->scope_div = 0u;
            v->scope[v->scope_w & (LMX_SCOPE_LEN - 1u)] = (int8_t)lmx_clampi((int)(out * 115.0f), -127, 127);
            v->scope_w++;
        }
    }
    v->peak = v->peak * 0.70f + blk_pk * 0.30f;
}
