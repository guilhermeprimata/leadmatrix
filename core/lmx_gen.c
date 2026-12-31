/* LEADMATRIX v1.0.0 - Cohesive Melodic Hook & Dynamic Solo Lead Generator (A -> A' -> B -> Turnaround) */
#include "lmx/voice.h"
#include <string.h>

const lmx_param_info_t lmx_param_info[AP_COUNT] = {
    /* GLOBAL */
    [AP_BPM]        = { "BPM",    70, 190, 128 },
    [AP_SWING]      = { "SWING",  50,  75,  54 },
    [AP_LENGTH]     = { "LENGTH",  0,   3,   2 }, /* default 32 steps for full A-A'-B-Turnaround phrase! */
    [AP_COMPLEXITY] = { "CMPLX",   0, 100,  52 },
    /* ENVELOPE */
    [AP_ENV_A]      = { "ATTACK",  0, 100,   4 },
    [AP_ENV_D]      = { "DECAY",   0, 100,  46 },
    [AP_ENV_S]      = { "SUSTN",   0, 100,  64 },
    [AP_ENV_R]      = { "RELSE",   0, 100,  26 },
    /* ASPECT */
    [AP_WAVE]       = { "WAVE",    0, 100,  38 },
    [AP_CONTOUR]    = { "BITE",    0, 100,  48 },
    [AP_WARM]       = { "VIBRAT",  0, 100,  38 },
    [AP_SATUR]      = { "BODY",    0, 100,  38 },
    /* PATTERN */
    [AP_DENSITY]    = { "DENSTY", 15, 100,  64 },
    [AP_RANGE]      = { "RANGE",   1,   3,   2 },
    [AP_SLIDE]      = { "GLIDE",   0, 100,  30 },
    [AP_CHAOS]      = { "CHAOS",   0, 100,  18 },
    /* AUDIO */
    [AP_COMP]       = { "COMP",    0, 100,  40 },
    [AP_DIST]       = { "CHORUS",  0, 100,  32 },
    [AP_REVERB]     = { "REVERB",  0, 100,  26 },
    [AP_DELAY]      = { "DELAY",   0, 100,  34 },
    /* 6 LIVE LEAD PERFORMANCE KNOBS */
    [AP_CUTOFF]     = { "CUTOFF",  0, 100,  56 },
    [AP_RESO]       = { "RESO",    0, 100,  34 },
    [AP_ENVMOD]     = { "CONTUR",  0, 100,  62 },
    [AP_DECAY]      = { "F.DEC",   0, 100,  42 },
    [AP_TUNE]       = { "TUNE",  -12,  12,   0 },
    [AP_ACCENT]     = { "BITE",    0, 100,  68 }
};

static const int8_t k_scales[LMX_SC_COUNT][7] = {
    { 0, 2, 3, 5, 7,  8, 10 }, /* Minor */
    { 0, 2, 3, 5, 7,  9, 10 }, /* Dorian */
    { 0, 1, 4, 5, 7,  8, 10 }, /* Hijaz / Phrygian Dominant */
    { 0, 2, 4, 6, 7,  9, 11 }, /* Lydian */
    { 0, 3, 5, 7, 10, 0,  7 }, /* Minor Pentatonic */
    { 0, 3, 5, 6, 7, 10,  7 }, /* Blues */
    { 0, 2, 3, 5, 7,  8, 11 }, /* Harmonic Minor */
    { 0, 2, 3, 7, 8,  0,  7 }  /* Hirajoshi */
};

static const char *const k_scale_names[LMX_SC_COUNT] = {
    "MINOR", "DORIAN", "HIJAZ", "LYDIAN", "PENTA", "BLUES", "HRMMIN", "HIRAJO"
};

/* 12 Curated Rhythmic Lead Hook Masks (call-and-response breathing + syncopation!) */
static const uint16_t k_lead_rhy[12] = {
    0x0555u, 0x2495u, 0x0949u, 0x5249u, 0x1551u, 0x4A52u,
    0x0D55u, 0x2A95u, 0x4925u, 0x14A9u, 0x5521u, 0x294Bu
};

/* 10 Cohesive Melodic Hook Contours (scale degrees with heroic leaps + stepwise recovery!) */
static const int8_t k_lead_contours[10][8] = {
    { 0, 2, 4, 3, 2, 0, 4, 2 },
    { 4, 5, 7, 5, 4, 2, 3, 2 },
    { 0, 4, 3, 2, 5, 4, 2, 0 },
    { 7, 5, 4, 2, 0, 2, 4, 5 },
    { 0, 0, 3, 4, 2, 0, 5, 4 },
    { 2, 4, 6, 5, 4, 2, 1, 0 },
    { 4, 4, 2, 0, 4, 5, 7, 5 },
    { 0, 2, 5, 4, 3, 2, 0, 4 },
    { 5, 4, 2, 4, 7, 5, 4, 2 },
    { 0, 3, 4, 7, 6, 4, 3, 2 }
};

const char *lmx_scale_name(uint8_t scale) { return k_scale_names[scale % LMX_SC_COUNT]; }

uint8_t lmx_track_length_steps(const lmx_track_t *t)
{
    static const uint8_t lens[4] = { 8u, 16u, 32u, 64u };
    return lens[(uint8_t)lmx_clampi(t->p[AP_LENGTH], 0, 3)];
}

uint8_t lmx_step_to_midi(const lmx_track_t *t, const lmx_step_t *st)
{
    if (st && (st->m_flags & LMX_MF_RAW_MIDI)) return (uint8_t)lmx_clampi((int)st->oct, 48, 92);
    uint8_t sc = t->scale % LMX_SC_COUNT;
    int deg = st->degree;
    int oct_wrap = 0;
    while (deg < 0)  { deg += 7; oct_wrap--; }
    while (deg >= 7) { deg -= 7; oct_wrap++; }
    int semi = (int)t->root + (int)k_scales[sc][deg] + 12 * ((int)st->oct + oct_wrap);
    return (uint8_t)lmx_clampi(semi, 48, 86); /* Mid/High solo lead register C3..D6! */
}

void lmx_gen_randomize_params(lmx_track_t *t, uint32_t *rng)
{
    t->p[AP_BPM]        = (int16_t)(96 + (int)lmx_rng_range(rng, 72u));
    t->p[AP_SWING]      = (int16_t)(50 + (int)lmx_rng_range(rng, 14u));
    t->p[AP_LENGTH]     = (int16_t)(1 + (int)lmx_rng_range(rng, 3u));
    t->p[AP_COMPLEXITY] = (int16_t)(25 + (int)lmx_rng_range(rng, 70u));
    t->p[AP_ENV_A]      = (int16_t)(lmx_rng_range(rng, 16u));
    t->p[AP_ENV_D]      = (int16_t)(25 + (int)lmx_rng_range(rng, 50u));
    t->p[AP_ENV_S]      = (int16_t)(35 + (int)lmx_rng_range(rng, 55u));
    t->p[AP_ENV_R]      = (int16_t)(15 + (int)lmx_rng_range(rng, 38u));
    t->p[AP_WAVE]       = (int16_t)(lmx_rng_range(rng, 100u));
    t->p[AP_CONTOUR]    = (int16_t)(25 + (int)lmx_rng_range(rng, 70u));
    t->p[AP_WARM]       = (int16_t)(15 + (int)lmx_rng_range(rng, 65u));
    t->p[AP_SATUR]      = (int16_t)(18 + (int)lmx_rng_range(rng, 58u));
    t->p[AP_DENSITY]    = (int16_t)(42 + (int)lmx_rng_range(rng, 48u));
    t->p[AP_RANGE]      = (int16_t)(1 + (int)lmx_rng_range(rng, 3u));
    t->p[AP_SLIDE]      = (int16_t)(12 + (int)lmx_rng_range(rng, 52u));
    t->p[AP_CHAOS]      = (int16_t)(5 + (int)lmx_rng_range(rng, 40u));
    t->p[AP_COMP]       = (int16_t)(25 + (int)lmx_rng_range(rng, 45u));
    t->p[AP_DIST]       = (int16_t)(15 + (int)lmx_rng_range(rng, 50u));
    t->p[AP_REVERB]     = (int16_t)(15 + (int)lmx_rng_range(rng, 38u));
    t->p[AP_DELAY]      = (int16_t)(18 + (int)lmx_rng_range(rng, 42u));
    t->p[AP_CUTOFF]     = (int16_t)(38 + (int)lmx_rng_range(rng, 42u));
    t->p[AP_RESO]       = (int16_t)(18 + (int)lmx_rng_range(rng, 45u));
    t->p[AP_ENVMOD]     = (int16_t)(40 + (int)lmx_rng_range(rng, 50u));
    t->p[AP_DECAY]      = (int16_t)(25 + (int)lmx_rng_range(rng, 48u));
    t->p[AP_ACCENT]     = (int16_t)(45 + (int)lmx_rng_range(rng, 45u));
}

void lmx_gen_full(lmx_track_t *t, uint32_t *rng)
{
    if (t) t->reserved = LMX_ORIGIN_GEN;
    static const uint8_t k_roots[8] = { 57u, 59u, 60u, 62u, 64u, 65u, 67u, 69u }; /* A3..A4 */
    t->root  = k_roots[lmx_rng_range(rng, 8u)];
    t->scale = (uint8_t)lmx_rng_range(rng, LMX_SC_COUNT);
    lmx_gen_rhythm(t, rng);
    lmx_gen_melody(t, rng);
    t->used = 1u;
}

void lmx_gen_rhythm(lmx_track_t *t, uint32_t *rng)
{
    uint8_t dens  = (uint8_t)lmx_clampi(t->p[AP_DENSITY], 15, 100);
    uint8_t cmplx = (uint8_t)lmx_clampi(t->p[AP_COMPLEXITY], 0, 100);
    uint16_t ma = k_lead_rhy[lmx_rng_range(rng, 12u)];
    uint16_t mb = k_lead_rhy[lmx_rng_range(rng, 12u)];

    for (uint8_t bar = 0u; bar < 4u; ++bar) {
        /* A -> A' -> B -> Turnaround call-and-response rhythm! */
        uint16_t mask = (bar == 2u) ? mb : ma;
        for (uint8_t p = 0u; p < 16u; ++p) {
            uint8_t s = (uint8_t)(bar * 16u + p);
            bool on = ((mask >> p) & 1u) != 0u;
            if (p == 0u) on = true;
            if (on && p > 0u && dens < 65u && lmx_rng_range(rng, 100u) > (uint32_t)(dens + 25u)) on = false;
            if (!on && dens > 72u && lmx_rng_range(rng, 100u) < (uint32_t)((dens - 65u) + cmplx / 4u)) on = true;
            /* Phrase breathing rest at end of bar 1 & bar 3 if low/med density */
            if ((bar == 1u || bar == 3u) && p >= 13u && dens < 75u && lmx_rng_range(rng, 100u) < 55u) on = false;

            uint8_t rf = on ? LMX_RF_ON : 0u;
            if (on && (p == 0u || p == 6u || p == 8u || lmx_rng_range(rng, 100u) < 28u)) rf |= LMX_RF_ACCENT;
            /* Hold sustained melodic notes across empty following step for expressive vibrato! */
            uint8_t gate = (p == 0u || p == 8u) ? 92u : (uint8_t)(55u + lmx_rng_range(rng, 38u));
            t->steps[s].r_flags = rf;
            t->steps[s].gate    = gate;
        }
    }
}

void lmx_gen_melody(lmx_track_t *t, uint32_t *rng)
{
    uint8_t range = (uint8_t)lmx_clampi(t->p[AP_RANGE], 1, 3);
    uint8_t slide = (uint8_t)lmx_clampi(t->p[AP_SLIDE], 0, 100);
    uint8_t chaos = (uint8_t)lmx_clampi(t->p[AP_CHAOS], 0, 100);
    uint8_t ca = (uint8_t)lmx_rng_range(rng, 10u);
    uint8_t cb = (uint8_t)((ca + 1u + lmx_rng_range(rng, 5u)) % 10u);

    for (uint8_t bar = 0u; bar < 4u; ++bar) {
        const int8_t *cnt = (bar == 2u) ? k_lead_contours[cb] : k_lead_contours[ca];
        int8_t bar_shift = (bar == 1u) ? 1 : ((bar == 2u) ? 2 : 0);
        uint8_t ni = 0u;

        for (uint8_t p = 0u; p < 16u; ++p) {
            uint8_t s = (uint8_t)(bar * 16u + p);
            int8_t deg = (int8_t)(cnt[ni & 7u] + bar_shift);
            if (chaos > 30u && lmx_rng_range(rng, 100u) < (uint32_t)(chaos / 2u)) {
                deg += (lmx_rng_range(rng, 2u) ? 1 : -1);
            }
            /* Bar 3 turnaround cadences back toward tonic/dominant */
            if (bar == 3u && p >= 12u) deg = (p < 14u) ? 4 : 0;

            int8_t oct = 0;
            if (range >= 2u && (bar == 2u || (t->steps[s].r_flags & LMX_RF_ACCENT)) && lmx_rng_range(rng, 100u) < 35u) {
                oct = 1;
            }
            if (range >= 3u && bar == 2u && p == 8u) oct = 1;

            uint8_t nxt = (uint8_t)((s + 1u) % LMX_STEPS);
            bool can_slide = (t->steps[s].r_flags & LMX_RF_ON) && (t->steps[nxt].r_flags & LMX_RF_ON);
            uint8_t mf = (can_slide && lmx_rng_range(rng, 100u) < slide) ? LMX_MF_SLIDE : 0u;

            t->steps[s].degree  = (int8_t)((deg + 14) % 7);
            t->steps[s].oct     = oct;
            t->steps[s].m_flags = mf;
            if (t->steps[s].r_flags & LMX_RF_ON) ni++;
        }
    }
}

void lmx_alter_melody(lmx_track_t *t, uint8_t level_1_4, uint32_t *rng)
{
    static const uint8_t k_prob[4] = { 16u, 32u, 52u, 78u };
    uint8_t prob  = k_prob[(level_1_4 > 0u ? level_1_4 - 1u : 0u) & 3u];
    uint8_t range = (uint8_t)lmx_clampi(t->p[AP_RANGE], 1, 3);

    for (uint8_t s = 0u; s < LMX_STEPS; ++s) {
        if (!(t->steps[s].r_flags & LMX_RF_ON)) continue;
        if (lmx_rng_range(rng, 100u) >= prob) continue;
        int8_t d = (lmx_rng_range(rng, 2u) ? 1 : -1) * (int8_t)(level_1_4 >= 3u ? 2 : 1);
        t->steps[s].degree = (int8_t)((t->steps[s].degree + d + 7) % 7);
        if (level_1_4 >= 2u && range >= 2u && lmx_rng_range(rng, 100u) < 25u) {
            t->steps[s].oct = (t->steps[s].oct == 0) ? 1 : 0;
        }
    }
}

void lmx_alter_rhythm(lmx_track_t *t, uint8_t level_1_4, uint32_t *rng)
{
    static const uint8_t k_prob[4] = { 14u, 28u, 46u, 70u };
    uint8_t prob = k_prob[(level_1_4 > 0u ? level_1_4 - 1u : 0u) & 3u];
    for (uint8_t s = 1u; s < LMX_STEPS; ++s) {
        if (lmx_rng_range(rng, 100u) >= prob) continue;
        uint32_t r = lmx_rng_range(rng, 100u);
        if (r < 45u) {
            t->steps[s].r_flags ^= LMX_RF_ON;
            if (!(t->steps[s].r_flags & LMX_RF_ON)) t->steps[s].m_flags &= (uint8_t)~LMX_MF_SLIDE;
        } else if (r < 75u && (t->steps[s].r_flags & LMX_RF_ON)) {
            t->steps[s].r_flags ^= LMX_RF_ACCENT;
        } else {
            t->steps[s].gate = (uint8_t)(35u + lmx_rng_range(rng, 60u));
        }
    }
    /* Ensure slide rule integrity */
    for (uint8_t s = 0u; s < LMX_STEPS; ++s) {
        uint8_t nxt = (uint8_t)((s + 1u) % LMX_STEPS);
        if (!(t->steps[s].r_flags & LMX_RF_ON) || !(t->steps[nxt].r_flags & LMX_RF_ON)) {
            t->steps[s].m_flags &= (uint8_t)~LMX_MF_SLIDE;
        }
    }
}

void lmx_track_init_default(lmx_track_t *t, uint32_t *rng)
{
    memset(t, 0, sizeof(*t));
    for (int i = 0; i < AP_COUNT; ++i) t->p[i] = lmx_param_info[i].def;
    t->root  = 60u; /* C4 */
    t->scale = LMX_SC_MINOR;
    lmx_gen_full(t, rng);
}


/* Musical INSPIRE / POLISH: extracts dominant scale & anchors from user recording,
 * preserves ~70% of user's notes & pocket, and elevates slides, accents, passing tones & turnaround! */
void lmx_gen_inspire(lmx_track_t *t, const lmx_track_t *user_src, uint32_t *rng)
{
    if (!t || !user_src || !rng) return;
    *t = *user_src;
    uint8_t len = lmx_track_length_steps(t);
    static const uint8_t k_insp_sc[4][7] = {
        { 0u, 2u, 3u, 5u, 7u, 8u, 10u }, /* Minor */
        { 0u, 2u, 3u, 5u, 7u, 9u, 10u }, /* Dorian */
        { 0u, 1u, 3u, 5u, 7u, 8u, 10u }, /* Phrygian */
        { 0u, 2u, 4u, 5u, 7u, 9u, 11u }  /* Major */
    };
    uint8_t pc[12];
    memset(pc, 0, sizeof(pc));
    uint8_t first_m = 53u, active = 0u;
    bool got = false;
    for (uint8_t s = 0u; s < len; ++s) {
        if (!(user_src->steps[s].r_flags & LMX_RF_ON)) continue;
        uint8_t m = lmx_step_to_midi(user_src, &user_src->steps[s]);
        if (!got) { first_m = m; got = true; }
        pc[m % 12u]++;
        active++;
    }
    if (active == 0u) {
        lmx_gen_full(t, rng);
        t->reserved = LMX_ORIGIN_INSPIRED;
        return;
    }
    uint8_t rpc = first_m % 12u, best_sc = 0u;
    int best_s = -1;
    for (uint8_t sc = 0u; sc < 4u; ++sc) {
        int score = 0;
        for (uint8_t d = 0u; d < 7u; ++d) score += pc[(rpc + k_insp_sc[sc][d]) % 12u];
        if (score > best_s) { best_s = score; best_sc = sc; }
    }
    uint8_t last_m = first_m;
    for (uint8_t s = 0u; s < len; ++s) {
        lmx_step_t *st = &t->steps[s];
        bool on = (st->r_flags & LMX_RF_ON) != 0u;
        bool anchor = ((s & 3u) == 0u) || ((st->r_flags & LMX_RF_ACCENT) != 0u);
        if (on) {
            last_m = lmx_step_to_midi(t, st);
            if (anchor || lmx_rng_range(rng, 100u) < 72u) {
                if (anchor && lmx_rng_range(rng, 100u) < 55u) st->r_flags |= LMX_RF_ACCENT;
                if (lmx_rng_range(rng, 100u) < 28u && (t->steps[(s + 1u) % len].r_flags & LMX_RF_ON)) {
                    st->m_flags |= LMX_MF_SLIDE;
                }
            } else {
                int deg_pick = (int)lmx_rng_range(rng, 7u);
                int near = (int)((53u / 12u) * 12u + rpc + k_insp_sc[best_sc][deg_pick]);
                while (near < (int)last_m - 6) near += 12;
                while (near > (int)last_m + 6) near -= 12;
                st->oct     = (int8_t)lmx_clampi(near, 48, 92);
                st->m_flags = (uint8_t)((st->m_flags & ~LMX_MF_SLIDE) | LMX_MF_RAW_MIDI);
            }
        } else {
            bool bar_end = (len >= 16u) && (s >= len - 2u);
            uint32_t add_p = bar_end ? 52u : ((active < len / 4u) ? 26u : 12u);
            if (lmx_rng_range(rng, 100u) < add_p) {
                uint8_t di = bar_end ? 4u : (uint8_t)lmx_rng_range(rng, 7u);
                int near = (int)((53u / 12u) * 12u + rpc + k_insp_sc[best_sc][di]);
                while (near < (int)last_m - 6) near += 12;
                while (near > (int)last_m + 6) near -= 12;
                st->r_flags = LMX_RF_ON;
                st->gate    = bar_end ? 75u : 55u;
                st->oct     = (int8_t)lmx_clampi(near, 48, 92);
                st->m_flags = LMX_MF_RAW_MIDI;
            }
        }
    }
    t->reserved = LMX_ORIGIN_INSPIRED;
}
