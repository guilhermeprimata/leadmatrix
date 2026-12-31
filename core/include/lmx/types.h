/* LEADMATRIX v1.0.0 - Dynamic Contoured Solo & Melodic Hook Generator Types (FM-1_752) */
#ifndef LMX_TYPES_H
#define LMX_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LMX_MAGIC          0x31584D4Cu /* 'LMX1' */
#define LMX_FORMAT_VERSION 1u
#define LMX_MAX_BLOCK      256u
#define LMX_CTRL_BLOCK     8u

#define LMX_STEPS          64u
#define LMX_SLOTS          32u
#define LMX_UNDO_MAX       8u

/* Editable parameters (0..25):
 * 5 Pages x 4 Knobs (0..19) + 6 Live Lead Performance Knobs (20..25) */
typedef enum {
    /* Page 0: GLOBAL */
    AP_BPM = 0,     /* 70..190 BPM */
    AP_SWING,       /* 50..75 % */
    AP_LENGTH,      /* 0..3 -> 8, 16, 32, 64 steps */
    AP_COMPLEXITY,  /* 0..100 % (simple hook -> virtuosic solo) */
    /* Page 1: ENVELOPE (Fast Dynamic Lead ADSR) */
    AP_ENV_A,       /* 0..100 (0..320 ms) */
    AP_ENV_D,       /* 0..100 (30 ms .. 2.2 s) */
    AP_ENV_S,       /* 0..100 % */
    AP_ENV_R,       /* 0..100 (20 ms .. 1.8 s) */
    /* Page 2: ASPECT (Lead Tone & Articulation) */
    AP_WAVE,        /* 0..100 (Saw/Pulse -> Hard-Sync -> Cross-FM Supersaw) */
    AP_CONTOUR,     /* 0..100 (Attack Pitch-Blip + Cross-FM Bite) */
    AP_WARM,        /* 0..100 (Delayed Expressive Vibrato LFO) */
    AP_SATUR,       /* 0..100 (Midrange Body & Harmonic Drive) */
    /* Page 3: PATTERN (Melodic Hook Generator) */
    AP_DENSITY,     /* 15..100 % */
    AP_RANGE,       /* 1..3 octaves (C3..C6) */
    AP_SLIDE,       /* 0..100 % Legato Glide & Grace-Note Ornaments */
    AP_CHAOS,       /* 0..100 % Passing Tones & Syncopation */
    /* Page 4: AUDIO (Single-Knob Lead FX Macros) */
    AP_COMP,        /* 0..100 % Punch Lead Compressor */
    AP_DIST,        /* 0..100 % Stereo Chorus / Presence Drive */
    AP_REVERB,      /* 0..100 % Clean Plate Reverb (HPF 300 Hz) */
    AP_DELAY,       /* 0..100 % Synced Dotted-1/8 Lead Delay */
    /* 6 Live Lead Performance Knobs (PLAY Screen) */
    AP_CUTOFF,      /* 0..100 % 24dB Ladder Cutoff */
    AP_RESO,        /* 0..100 % Filter Resonance */
    AP_ENVMOD,      /* 0..100 % Filter Contour Env Depth */
    AP_DECAY,       /* 0..100 % Filter Contour Decay */
    AP_TUNE,        /* -12..+12 semitones */
    AP_ACCENT,      /* 0..100 % Accent Bite & Dynamics */
    AP_COUNT
} lmx_acid_param_t;

typedef enum {
    PG_GLOBAL = 0,
    PG_ENVELOPE,
    PG_ASPECT,
    PG_PATTERN,
    PG_AUDIO,
    PG_COUNT
} lmx_param_page_t;

#define LMX_RF_ON      0x01u
#define LMX_RF_TIE     0x02u
#define LMX_RF_ACCENT  0x04u
#define LMX_MF_SLIDE   0x01u
#define LMX_MF_TRILL   0x02u

typedef struct {
    uint8_t r_flags;   /* LMX_RF_ON | LMX_RF_TIE | LMX_RF_ACCENT */
    uint8_t gate;      /* 20..100 % */
    int8_t  degree;    /* scale degree */
    int8_t  oct;       /* octave offset */
    uint8_t m_flags;   /* LMX_MF_SLIDE | LMX_MF_TRILL */
} lmx_step_t;

typedef enum {
    LMX_SC_MINOR = 0,
    LMX_SC_DORIAN,
    LMX_SC_HIJAZ,
    LMX_SC_LYDIAN,
    LMX_SC_PENTAMIN,
    LMX_SC_BLUES,
    LMX_SC_HARMMIN,
    LMX_SC_HIRAJOSHI,
    LMX_SC_COUNT
} lmx_scale_t;

typedef struct {
    uint8_t    used;
    uint8_t    root;          /* MIDI root C4..B4 (60..71) */
    uint8_t    scale;         /* lmx_scale_t */
    uint8_t    reserved;
    int16_t    p[AP_COUNT];
    lmx_step_t steps[LMX_STEPS];
} lmx_track_t;

typedef struct {
    uint32_t    magic;
    uint8_t     active_slot;
    uint8_t     speaker_mode;
    uint8_t     midi_ch;
    uint8_t     reserved;
    lmx_track_t slots[LMX_SLOTS];
} lmx_save_t;

typedef struct {
    const char *name;
    int16_t     min;
    int16_t     max;
    int16_t     def;
} lmx_param_info_t;

extern const lmx_param_info_t lmx_param_info[AP_COUNT];


/* Track Origin & Safe Live/Step/Arp Keyboard Recording Modes (v2) */
#define LMX_ORIGIN_GEN      0u
#define LMX_ORIGIN_USER     1u
#define LMX_ORIGIN_INSPIRED 2u
#define LMX_KBD_CHOP        0u
#define LMX_KBD_PLAY        1u
#define LMX_MF_RAW_MIDI     0x80u

typedef enum {
    LMX_PMODE_LIVE = 0,
    LMX_PMODE_STEP,
    LMX_PMODE_ARP_UP,
    LMX_PMODE_ARP_DN,
    LMX_PMODE_ARP_UD,
    LMX_PMODE_ARP_RND,
    LMX_PMODE_COUNT
} lmx_play_mode_t;

#endif
