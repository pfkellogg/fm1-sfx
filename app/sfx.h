/* SPDX-License-Identifier: MIT
 * Copyright (C) 2026 Patrick Kellogg (aikellogg.com) */
/* BIG SCREEN SFX's sound engine (sfx.c, compiled at -O2) and its sounds (recipes.c). Every sound is made as it plays
 * (synthesised: nothing recorded), so no two hits are ever the same. The main loop queues (sfx_key, sfx_set); the
 * audio interrupt (sfx_render) takes what was queued at the start of its next block. */
#pragma once
#include <stdint.h>

#define SFX_SR 44100.0f
#define SFX_NV 12u                       /* voices: 12 held beds at once keep up on the FM-1 (16 do not) */
#define SFX_NL 3u                        /* layers a sound */
#define NBANK 14u
#define NSND 16u                         /* sounds a bank: the white keys (a black key: the bigger one to its left) */

/* a layer's source */
enum { SRC_SINE = 1, SRC_TRI, SRC_SAW, SRC_SQR, SRC_NOISE, SRC_BROWN, SRC_CRACKLE, SRC_FM, SRC_MODAL };
/* its filter */
enum { FL_NONE, FL_LP, FL_HP, FL_BP };
/* flags */
#define LF_HOLD 1u                       /* sustains while the key is held (or latched) */
#define LF_LOOP 2u                       /* its bursts go on while the key is held (or latched) */
/* modal sets (SRC_MODAL md) */
enum { M_WOOD, M_METAL, M_GLASS, M_BELL, M_PLATE, M_SKIN, M_TINE, NMODES };

/* one layer of a sound. Zero is a default everywhere: f1 = f0, c1 = c0, q 0.7, a 1 ms, nb 1 burst */
typedef struct {
    uint8_t src, flt, fl, nb;            /* SRC_*, FL_*, LF_*, bursts (0 = 1) */
    uint8_t md;                          /* SRC_MODAL: its set (M_*) */
    float f0, f1, ft;                    /* the pitch (Hz) from f0 to f1 over ft s; SRC_CRACKLE: f0 events a second */
    float c0, c1, ct, q;                 /* the filter from c0 to c1 over ct s; its Q */
    float a, d, s, r, len;               /* attack, decay (s to -60 dB toward s), sustain level, release; the gate
                                          * (s) of a one-shot with sustain */
    float lh, lp, la, lc;                /* the LFO: Hz; pitch (semitones), amplitude (0..1), filter (octaves) */
    float bi, bj;                        /* bursts: the interval (s), its jitter (0..1) */
    float g, dr;                         /* gain, drive (0 clean) */
    float ra, ix;                        /* SRC_FM: the modulator's ratio, its index; SRC_MODAL ix: ring time (s) */
    float dl;                            /* starts this late (s) */
    float pan;                           /* -1 .. 1 */
    float bp;                            /* bursts: each one's pitch moves this many semitones (a call's syllables) */
} sfx_layer_t;
typedef struct {
    const char *name;
    sfx_layer_t l[SFX_NL];
} sfx_t;
typedef struct {
    const char *name;
    uint16_t ink;                        /* RGB565 */
    sfx_t snd[NSND];
} sfx_bank_t;
extern const sfx_bank_t BANKS[NBANK];
extern const sfx_t SND_BOOM, SND_SLATE;
extern const float SND_TRIM[NBANK][NSND];   /* each sound's gain (trims.c, tools/trims.py) */

/* the spaces (ALGORITHM) */
enum { SP_DRY, SP_ROOM, SP_HALL, SP_CAVE, SP_CHURCH, SP_OUTDOORS, SP_CANYON, SP_STADIUM, SP_TUNNEL, SP_PHONE, SP_RADIO,
       SP_WALKIE, SP_MEGAPHONE, SP_UNDERWATER, NSPACE };
extern const char *const SPACE_NAME[NSPACE];
enum { PAN_CENTER, PAN_LEFT, PAN_RIGHT, PAN_RANDOM, PAN_SWEEP, NPAN };
extern const char *const PAN_NAME[NPAN];

typedef struct {
    uint8_t dist;                        /* 0 .. 20: close .. far */
    int8_t pitch;                        /* -12 .. +12 semitones */
    uint8_t len;                         /* 0 .. 20: a quarter .. four times (10 as made) */
    uint8_t var;                         /* 0 .. 20: how different each hit is */
    uint8_t space, pan;
    uint8_t slowmo, flyby, boom, muffle, oldfilm;
} sfx_conf_t;

void sfx_init(void);
void sfx_set(const sfx_conf_t *c);
/* a key: id pairs its press and release (0 .. 31), snd the sound, ratio its pitch (1 as made), big a black key's
 * bigger version, vel 1 .. 127, gain its trim (SND_TRIM) */
void sfx_key(uint32_t id, const sfx_t *snd, float ratio, int big, uint32_t vel, float gain);
void sfx_release(uint32_t id);
void sfx_all_off(void);
void sfx_panic(void);
void sfx_render(int32_t *lr, uint32_t n, uint32_t master_q12);
/* the sequencer: 8 tracks of 16 steps, clocked inside the render (to 16 samples). The main loop gives the whole
 * pattern (sfx_seq copies it; the render takes it at its next block) */
#define SEQ_TRACKS 8u
#define SEQ_STEPS 16u
typedef struct {
    const sfx_t *s;                      /* 0: an empty track */
    float trim;                          /* the sound's own gain (SND_TRIM) */
    uint16_t steps;                      /* bit i: step i on */
    uint8_t big, vol;                    /* a black key's bigger version; volume 0 .. 20 */
} seq_track_t;
typedef struct {
    seq_track_t t[SEQ_TRACKS];
    uint16_t bpm;                        /* quarter notes a minute; a step is a sixteenth */
    uint8_t swing;                       /* 0 .. 20: the off-beat sixteenths late, up to a third of a step */
    uint8_t run;
} seq_t;
void sfx_seq(const seq_t *q);
int32_t sfx_seq_step(void);              /* the step playing now, -1 stopped */
uint32_t sfx_level(void);                /* 0 .. 255, for the meter */
uint32_t sfx_voices(void);
