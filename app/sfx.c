/* SPDX-License-Identifier: MIT
 * Copyright (C) 2026 Patrick Kellogg (aikellogg.com). Built on fm1-base by Charles Vestal (MPL-2.0). */
/* BIG SCREEN SFX's sound engine. A sound is up to three layers; each layer is a source (an oscillator, noise, a
 * crackle of clicks, FM, or a bank of resonators that ring like wood, metal, glass or a bell) through a filter, under
 * an envelope that may repeat in bursts (knocks, footsteps, a gallop), with pitch and filter sweeps and an LFO. After
 * the voices: the space (a phone, a radio, a canyon's echo ...), an 8-line feedback delay network for the room, and
 * a soft limiter. Control values (sweeps, filter coefficients) are worked out every 16 samples. */
#include "sfx.h"
#include "plat.h"
/* the math helpers inline everywhere here: the audio path runs from RAM and may not call into the flash */
#define AI __attribute__((always_inline))
#include <stdint.h>
static inline AI float fm_fabsf(float x);
static inline AI float fm_minf(float a, float b);
static inline AI float fm_maxf(float a, float b);
static inline AI float fm_clampf(float x, float lo, float hi);
static inline AI float fm_floorf(float x);
static inline AI float fm_exp2_nf(int32_t n, float f);
static inline AI float fm_exp2f(float x);
static inline AI float fm_expf(float x);
static inline AI float fm_log2f(float x);
static inline AI float fm_tanhf(float x);
static inline AI float fm_sin_pi(float x);
static inline AI float fm_wrap_pi(float x);
static inline AI float fm_sinf(float x);
static inline AI float fm_cosf(float x);
static inline AI float fm_tanf(float x);
static inline AI float fm_sqrtf(float x);
#include "fastmath.h"

#define SR SFX_SR
#define CR 16u                           /* samples a control step */
#define TWO_PI 6.2831853f

/* ------------------------------------------------------------------ random --- */
static uint32_t rs = 0x9E3779B9u;
static inline __attribute__((always_inline)) uint32_t urand(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static inline __attribute__((always_inline)) float frand(void) { return (float)(urand() >> 8) * (1.0f / 16777216.0f); }
static inline __attribute__((always_inline)) float nrand(void) { return 2.0f * frand() - 1.0f; }

/* ------------------------------------------------------------ a sine table --- */
#define SIN_N 512u
static float SIN_T[SIN_N + 1u];
static inline __attribute__((always_inline)) float sin_t(float ph)    /* ph in cycles, 0 .. 1 */
{
    float f = ph * (float)SIN_N;
    uint32_t i = (uint32_t)f;
    float fr = f - (float)i;
    i &= SIN_N - 1u;
    return SIN_T[i] + (SIN_T[i + 1u] - SIN_T[i]) * fr;
}

/* ------------------------------------------------------------- modal sets --- */
/* each: four partials (frequency ratios), their levels and how long each rings relative to the first */
static const float MODE_F[NMODES][4] = {
    {1.0f, 2.57f, 4.21f, 6.11f},         /* wood: a block, a door */
    {1.0f, 2.76f, 5.40f, 8.93f},         /* metal: a bar */
    {1.0f, 2.32f, 4.25f, 6.63f},         /* glass */
    {0.5f, 1.0f, 1.19f, 1.5f},           /* bell: hum, prime, minor third, fifth */
    {1.0f, 1.62f, 2.33f, 3.11f},         /* plate: a sheet, a lid */
    {1.0f, 1.59f, 2.14f, 2.30f},         /* skin: a drum head */
    {1.0f, 5.93f, 11.6f, 17.3f},         /* tine: a music box, a chime rod */
};
static const float MODE_A[NMODES][4] = {
    {1.0f, 0.55f, 0.30f, 0.15f}, {1.0f, 0.70f, 0.45f, 0.30f}, {1.0f, 0.60f, 0.50f, 0.35f},
    {0.7f, 1.0f, 0.55f, 0.35f}, {1.0f, 0.80f, 0.60f, 0.40f}, {1.0f, 0.60f, 0.40f, 0.30f}, {1.0f, 0.30f, 0.12f, 0.06f},
};
static const float MODE_T[NMODES][4] = {
    {1.0f, 0.55f, 0.35f, 0.25f}, {1.0f, 0.80f, 0.60f, 0.45f}, {1.0f, 0.75f, 0.55f, 0.40f},
    {1.6f, 1.0f, 0.70f, 0.55f}, {1.0f, 0.85f, 0.70f, 0.55f}, {1.0f, 0.60f, 0.45f, 0.35f}, {1.0f, 0.35f, 0.20f, 0.12f},
};

/* ----------------------------------------------------------------- spaces --- */
const char *const SPACE_NAME[NSPACE] = {"DRY", "ROOM", "HALL", "CAVE", "CHURCH", "OUTDOORS", "CANYON", "STADIUM",
                                        "TUNNEL", "PHONE", "RADIO", "WALKIE-TALKIE", "MEGAPHONE", "UNDERWATER"};
const char *const PAN_NAME[NPAN] = {"CENTER", "LEFT", "RIGHT", "RANDOM", "SWEEP"};
enum { CO_NONE, CO_PHONE, CO_RADIO, CO_WALKIE, CO_MEGA, CO_WATER, CO_TUNNEL };
typedef struct {
    float verb, rt60, size, damp, pre_ms;   /* the room: how much, how long, how big, how dark, how late */
    float echo_ms, echo_fb, echo_mix;       /* an echo off a far wall */
    uint8_t color;                          /* CO_*: what the sound goes through first */
} space_t;
static const space_t SPACE[NSPACE] = {
    {0.00f, 0.4f, 0.5f, 8000.0f, 0.0f, 0.0f, 0.0f, 0.0f, CO_NONE},        /* DRY */
    {0.20f, 0.5f, 0.35f, 7000.0f, 4.0f, 0.0f, 0.0f, 0.0f, CO_NONE},       /* ROOM */
    {0.32f, 2.0f, 1.0f, 5000.0f, 20.0f, 0.0f, 0.0f, 0.0f, CO_NONE},       /* HALL */
    {0.40f, 3.4f, 1.2f, 2600.0f, 28.0f, 210.0f, 0.30f, 0.20f, CO_NONE},   /* CAVE */
    {0.38f, 4.6f, 1.5f, 3600.0f, 34.0f, 0.0f, 0.0f, 0.0f, CO_NONE},       /* CHURCH */
    {0.05f, 0.4f, 0.5f, 4000.0f, 0.0f, 140.0f, 0.12f, 0.22f, CO_NONE},    /* OUTDOORS: a slapback */
    {0.10f, 1.5f, 1.0f, 3000.0f, 0.0f, 470.0f, 0.45f, 0.38f, CO_NONE},    /* CANYON */
    {0.26f, 2.6f, 1.6f, 3000.0f, 55.0f, 320.0f, 0.25f, 0.16f, CO_NONE},   /* STADIUM */
    {0.30f, 2.2f, 0.7f, 4000.0f, 8.0f, 0.0f, 0.0f, 0.0f, CO_TUNNEL},      /* TUNNEL */
    {0.00f, 0.4f, 0.5f, 8000.0f, 0.0f, 0.0f, 0.0f, 0.0f, CO_PHONE},       /* PHONE */
    {0.00f, 0.4f, 0.5f, 8000.0f, 0.0f, 0.0f, 0.0f, 0.0f, CO_RADIO},       /* RADIO */
    {0.00f, 0.4f, 0.5f, 8000.0f, 0.0f, 0.0f, 0.0f, 0.0f, CO_WALKIE},      /* WALKIE-TALKIE */
    {0.06f, 0.6f, 0.6f, 4000.0f, 0.0f, 160.0f, 0.10f, 0.15f, CO_MEGA},    /* MEGAPHONE: outdoors */
    {0.28f, 1.6f, 0.8f, 700.0f, 10.0f, 0.0f, 0.0f, 0.0f, CO_WATER},       /* UNDERWATER */
};

/* ----------------------------------------------------------------- voices --- */
typedef struct {
    uint8_t st;                          /* 0 waiting (its delay), 1 sounding, 2 released, 3 done */
    uint8_t bleft;                       /* bursts still to come */
    uint8_t burst_n;                     /* bursts so far */
    float t, tb, bt;                     /* since it started, since its burst, to the next burst */
    float e, e0, amp_b;                  /* envelope now, at the burst's start, the burst's peak */
    float kd, kr;                        /* decay and release per sample */
    float ph, ph2, lph, brn;             /* phases, the LFO, brown noise */
    float ic1, ic2;                      /* the filter */
    float inc, ga1, ga2, ga3, gk;        /* control values: the pitch's step, the filter's */
    float lfo_amp;                       /* control: the LFO's gain now */
    float pitch_b;                       /* this burst's pitch (a call's syllable) */
    float y1[4], y2[4], mc[4], mr2[4], mg[4];   /* the resonators */
    float gl, gr;                        /* control: pan */
} layer_st;
typedef struct {
    const sfx_t *s;
    uint8_t on, held, id, fly;
    uint32_t delay;                      /* samples before it starts (a sequencer step inside the block) */
    float ratio, lk, gain, pan, t, fly_T, sweep_T;
    float sweep_from, sweep_to;
    float hold_steps;                    /* a sequencer's held bed: steps to go */
    layer_st L[SFX_NL];
} voice_t;
static voice_t vo[SFX_NV];

/* the conf: the main loop's, and the render's own copy */
static sfx_conf_t conf_q, conf;
static volatile uint32_t conf_seq, conf_seen;

/* commands from the main loop */
typedef struct {
    const sfx_t *s;
    float ratio, gain;
    uint8_t type, id, big, vel;
} cmd_t;
enum { CMD_KEY = 1, CMD_REL, CMD_ALLOFF };
#define NCMD 32u
static cmd_t cq[NCMD];
static volatile uint32_t cq_w, cq_r;

static void push(uint8_t type, uint32_t id, const sfx_t *s, float ratio, int big, uint32_t vel, float gain)
{
    uint32_t w = cq_w;
    if (w - cq_r >= NCMD)
        return;                          /* full: dropped (never happens at a player's speed) */
    cq[w % NCMD].type = type;
    cq[w % NCMD].id = (uint8_t)id;
    cq[w % NCMD].s = s;
    cq[w % NCMD].ratio = ratio;
    cq[w % NCMD].big = (uint8_t)big;
    cq[w % NCMD].vel = (uint8_t)vel;
    cq[w % NCMD].gain = gain;
    __asm__ volatile("" ::: "memory");
    cq_w = w + 1u;
}
void sfx_key(uint32_t id, const sfx_t *s, float ratio, int big, uint32_t vel, float gain) { push(CMD_KEY, id, s, ratio, big, vel, gain); }
void sfx_release(uint32_t id) { push(CMD_REL, id, 0, 1.0f, 0, 0, 1.0f); }
void sfx_all_off(void) { push(CMD_ALLOFF, 0, 0, 1.0f, 0, 0, 1.0f); }
void sfx_set(const sfx_conf_t *c)
{
    conf_q = *c;
    __asm__ volatile("" ::: "memory");
    conf_seq++;
}

static inline __attribute__((always_inline)) float decay_k(float secs) { return secs <= 0.0f ? 0.0f : fm_exp2f(-9.966f / (secs * SR)); }   /* -60 dB */

static PLAT_RAM_CODE void layer_burst(const sfx_layer_t *l, layer_st *s, float big_amp)
{
    s->tb = 0.0f;
    s->e0 = s->e;
    s->amp_b = (s->burst_n ? 0.72f + 0.28f * frand() : 1.0f) * big_amp;
    s->pitch_b = l->bp != 0.0f ? fm_exp2f(l->bp * (float)(s->burst_n % 6u) / 12.0f) : 1.0f;
    s->burst_n++;
}

static PLAT_RAM_CODE void voice_start(voice_t *v, const sfx_t *snd, uint32_t id, float ratio, int big, uint32_t vel, float trim)
{
    uint32_t k;
    float var = (float)conf.var / 20.0f;
    v->s = snd;
    v->on = 1;
    v->held = 1;
    v->id = (uint8_t)id;
    v->ratio = ratio * fm_exp2f((float)conf.pitch / 12.0f) * fm_exp2f(var * 2.0f * nrand() / 12.0f);
    v->lk = fm_exp2f(((float)conf.len - 10.0f) / 5.0f) * (1.0f + 0.25f * var * nrand());
    v->gain = trim * (0.35f + 0.65f * (float)vel / 127.0f) * (1.0f + 0.25f * var * nrand());
    if (big) {
        v->ratio *= 0.70f;
        v->lk *= 1.35f;
        v->gain *= 1.15f;
    }
    if (conf.slowmo) {
        v->ratio *= 0.5f;
        v->lk *= 2.2f;
    }
    v->t = 0.0f;
    v->delay = 0;
    v->fly = conf.flyby;
    v->fly_T = 2.6f * (v->lk > 2.0f ? 2.0f : v->lk);
    switch (conf.pan) {
    case PAN_LEFT: v->pan = -0.75f; break;
    case PAN_RIGHT: v->pan = 0.75f; break;
    case PAN_RANDOM: v->pan = 1.6f * frand() - 0.8f; break;
    case PAN_SWEEP: v->pan = -0.9f; break;
    default: v->pan = 0.0f; break;
    }
    v->sweep_T = conf.pan == PAN_SWEEP ? 2.0f * v->lk : 0.0f;
    for (k = 0; k < SFX_NL; k++) {
        const sfx_layer_t *l = &snd->l[k];
        layer_st *s = &v->L[k];
        uint32_t m;
        for (m = 0; m < sizeof *s / sizeof(uint32_t); m++)
            ((uint32_t *)s)[m] = 0u;
        if (!l->src) {
            s->st = 3;
            continue;
        }
        s->bleft = (uint8_t)(l->nb > 1u ? l->nb - 1u : 0u);
        s->kd = decay_k(l->d * v->lk);
        s->kr = decay_k((l->r > 0.0f ? l->r : 0.05f) * v->lk);
        s->ph = frand();
        s->lph = frand();
        s->bt = l->bi * v->lk;
        s->st = l->dl > 0.0f ? 0 : 1;
        if (s->st == 1)
            layer_burst(l, s, 1.0f);
    }
}

static PLAT_RAM_CODE voice_t *voice_free(void)
{
    uint32_t i, best = 0;
    float quiet = 1e9f;
    for (i = 0; i < SFX_NV; i++)
        if (!vo[i].on)
            return &vo[i];
    for (i = 0; i < SFX_NV; i++) {       /* all busy: the quietest released one, else the oldest */
        float e = vo[i].L[0].e + vo[i].L[1].e + vo[i].L[2].e + (vo[i].held ? 10.0f : 0.0f) - vo[i].t * 0.01f;
        if (e < quiet) {
            quiet = e;
            best = i;
        }
    }
    return &vo[best];
}

/* control values for a layer, every CR samples */
static PLAT_RAM_CODE void layer_control(const sfx_layer_t *l, layer_st *s, const voice_t *v, float fly_pitch, float pan)
{
    float lt = s->t, f, c, lfo, x;
    float lk = v->lk;
    float lph = s->lph;
    lfo = l->lh > 0.0f ? sin_t(lph) : 0.0f;
    /* the pitch: from f0 to f1 over ft (in octaves: a sweep sounds even), the LFO, the burst's, the voice's */
    f = l->f0;
    if (l->f1 > 0.0f && l->ft > 0.0f) {
        x = lt / (l->ft * lk);
        f = l->f0 * fm_exp2f(fm_log2f(l->f1 / l->f0) * (x > 1.0f ? 1.0f : x));
    }
    f *= v->ratio * fly_pitch * s->pitch_b;
    if (l->lp != 0.0f)
        f *= fm_exp2f(l->lp * lfo / 12.0f);
    if (l->src == SRC_CRACKLE)
        s->inc = f / SR;                 /* clicks a sample */
    else
        s->inc = fm_clampf(f, 0.0f, 20000.0f) / SR;
    s->lfo_amp = l->la > 0.0f ? 1.0f - l->la * (0.5f + 0.5f * lfo) : 1.0f;
    /* the filter */
    if (l->flt) {
        float g, k;
        c = l->c0;
        if (l->c1 > 0.0f && l->ct > 0.0f) {
            x = lt / (l->ct * lk);
            c = l->c0 * fm_exp2f(fm_log2f(l->c1 / l->c0) * (x > 1.0f ? 1.0f : x));
        }
        c *= v->ratio;
        if (l->lc != 0.0f)
            c *= fm_exp2f(l->lc * lfo);
        c = fm_clampf(c, 20.0f, 18000.0f);
        g = fm_tanf(3.14159265f * c / SR);
        k = 1.0f / (l->q > 0.0f ? l->q : 0.7f);
        s->gk = k;
        s->ga1 = 1.0f / (1.0f + g * (g + k));
        s->ga2 = g * s->ga1;
        s->ga3 = g * s->ga2;
    }
    if (l->src == SRC_MODAL) {
        uint32_t m;
        float ring = (l->ix > 0.0f ? l->ix : 0.6f) * lk;
        for (m = 0; m < 4u; m++) {
            float fm = f * MODE_F[l->md][m], w, r;
            if (fm > 18000.0f) {
                s->mg[m] = 0.0f;
                continue;
            }
            w = TWO_PI * fm / SR;
            r = decay_k(ring * MODE_T[l->md][m]);
            s->mc[m] = 2.0f * r * sin_t(fm * (1.0f / SR) + 0.25f);
            s->mr2[m] = r * r;
            s->mg[m] = MODE_A[l->md][m] * sin_t(fm * (1.0f / SR));
        }
    }
    pan = fm_clampf(pan + l->pan, -1.0f, 1.0f);
    s->gl = fm_sqrtf(0.5f * (1.0f - pan));
    s->gr = fm_sqrtf(0.5f * (1.0f + pan));
}

/* one layer, n (<= CR) samples, added into bl / br; returns 0 when done. In passes over the n samples (the timing and
 * the envelope, the source, the filter, the mix), each a tight loop: the type of each part is chosen once a block */
static PLAT_RAM_CODE int layer_run(const sfx_layer_t *ld, layer_st *s, voice_t *v, float *bl, float *br, uint32_t n, float vg)
{
    float eb[CR], xb[CR];
    uint32_t i;
    float dt = 1.0f / SR, lk = v->lk;
    float a = (ld->a > 0.0f ? ld->a : 0.001f) * lk, inv_a = 1.0f / a;
    float sus = ld->s;
    float g = ld->g * vg * s->lfo_amp;
    float tb0;
    if (s->st == 0) {                    /* its delay (to the control step) */
        s->t += (float)n * dt;
        if (s->t >= ld->dl * lk) {
            s->t = 0.0f;
            s->st = 1;
            layer_burst(ld, s, 1.0f);
        }
        return 1;
    }
    /* the gate and the bursts, once a control step (0.36 ms) */
    if (s->st == 1) {
        int gate;
        float len = ld->len * lk;
        if (ld->fl & LF_HOLD)
            gate = v->held;
        else if (len > 0.0f)
            gate = s->t < len;
        else
            gate = 1;
        if (!gate && (sus > 0.0f || (ld->fl & LF_HOLD)))
            s->st = 2;
        if (s->t > 30.0f && !(ld->fl & (LF_HOLD | LF_LOOP)))
            s->st = 2;                   /* (nothing one-shot goes on for ever) */
    }
    if (s->bt > 0.0f)
        s->bt -= (float)n * dt;
    if (s->bt <= 0.0f && ld->bi > 0.0f && s->st == 1 && (s->bleft || ((ld->fl & LF_LOOP) && v->held))) {
        if (s->bleft)
            s->bleft--;
        s->bt = ld->bi * lk * (1.0f + (ld->bj + 0.02f * (float)conf.var) * nrand());
        if (s->bt < 0.004f)
            s->bt = 0.004f;
        layer_burst(ld, s, 1.0f);        /* (a new pitch comes in at the next control step) */
    }
    tb0 = s->tb;
    /* the envelope */
    {
        float e = s->e, tb = s->tb;
        if (s->st == 2) {
            float k = s->kr;
            for (i = 0; i < n; i++)
                eb[i] = e *= k;
        } else {
            float tgt = sus * s->amp_b, kd = s->kd, e0 = s->e0, span = s->amp_b - s->e0;
            for (i = 0; i < n; i++) {
                tb += dt;
                if (tb < a)
                    e = e0 + span * (tb * inv_a);
                else
                    e = tgt + (e - tgt) * kd;
                eb[i] = e;
            }
        }
        s->e = e;
        s->t += (float)n * dt;
        s->tb = tb0 + (float)n * dt;
    }
    /* the source */
    {
        float ph = s->ph, inc = s->inc;
        switch (ld->src) {
        case SRC_SINE:
            for (i = 0; i < n; i++) {
                xb[i] = sin_t(ph);
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
            break;
        case SRC_TRI:
            for (i = 0; i < n; i++) {
                xb[i] = 4.0f * fm_fabsf(ph - 0.5f) - 1.0f;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
            break;
        case SRC_SAW:
            for (i = 0; i < n; i++) {
                xb[i] = 2.0f * ph - 1.0f;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
            break;
        case SRC_SQR:
            for (i = 0; i < n; i++) {
                xb[i] = ph < 0.5f ? 0.8f : -0.8f;
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
            }
            break;
        case SRC_NOISE:
            for (i = 0; i < n; i++)
                xb[i] = nrand();
            break;
        case SRC_BROWN: {
            float b = s->brn;
            for (i = 0; i < n; i++)
                xb[i] = b = b * 0.996f + 0.09f * nrand();
            s->brn = b;
            break;
        }
        case SRC_CRACKLE: {
            uint32_t thr = (uint32_t)(fm_clampf(inc, 0.0f, 1.0f) * 16777215.0f);
            for (i = 0; i < n; i++) {
                uint32_t r = urand();
                xb[i] = (r >> 8) < thr ? (0.35f + 0.65f * frand()) * (r & 1u ? 1.0f : -1.0f) : 0.0f;
            }
            break;
        }
        case SRC_FM: {
            float p2 = s->ph2, inc2 = inc * ld->ra, kx = ld->ix * 0.15915494f;
            for (i = 0; i < n; i++) {
                float p = ph + kx * (0.25f + 0.75f * eb[i]) * sin_t(p2);
                p -= fm_floorf(p);
                xb[i] = sin_t(p);
                ph += inc;
                if (ph >= 1.0f)
                    ph -= 1.0f;
                p2 += inc2;
                if (p2 >= 1.0f)
                    p2 -= 1.0f;
            }
            s->ph2 = p2;
            break;
        }
        case SRC_MODAL: {
            float y1a = s->y1[0], y1b = s->y1[1], y1c = s->y1[2], y1d = s->y1[3];
            float y2a = s->y2[0], y2b = s->y2[1], y2c = s->y2[2], y2d = s->y2[3];
            float tb = tb0, lim = a + 0.004f;
            for (i = 0; i < n; i++) {
                float exc = (tb < lim ? nrand() * eb[i] : 0.0f) + (tb < dt * 0.5f ? 1.0f : 0.0f), y;
                tb += dt;
                y = s->mc[0] * y1a - s->mr2[0] * y2a + exc * s->mg[0]; y2a = y1a; y1a = y;
                xb[i] = y;
                y = s->mc[1] * y1b - s->mr2[1] * y2b + exc * s->mg[1]; y2b = y1b; y1b = y;
                xb[i] += y;
                y = s->mc[2] * y1c - s->mr2[2] * y2c + exc * s->mg[2]; y2c = y1c; y1c = y;
                xb[i] += y;
                y = s->mc[3] * y1d - s->mr2[3] * y2d + exc * s->mg[3]; y2d = y1d; y1d = y;
                xb[i] = (xb[i] + y) * 0.6f;
                eb[i] = 1.0f;            /* the resonators ring by themselves */
            }
            s->y1[0] = y1a; s->y1[1] = y1b; s->y1[2] = y1c; s->y1[3] = y1d;
            s->y2[0] = y2a; s->y2[1] = y2b; s->y2[2] = y2c; s->y2[3] = y2d;
            break;
        }
        default:
            for (i = 0; i < n; i++)
                xb[i] = 0.0f;
            break;
        }
        s->ph = ph;
    }
    /* the filter: Simper's state-variable filter */
    if (ld->flt) {
        float ic1 = s->ic1, ic2 = s->ic2, a1 = s->ga1, a2 = s->ga2, a3 = s->ga3, k = s->gk;
        for (i = 0; i < n; i++) {
            float x = xb[i], v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            xb[i] = ld->flt == FL_LP ? v2 : ld->flt == FL_BP ? v1 * k : x - k * v1 - v2;
        }
        s->ic1 = ic1;
        s->ic2 = ic2;
    }
    if (ld->dr > 0.0f) {                 /* drive */
        float d = 1.0f + ld->dr, dn = 1.0f / fm_tanhf(d);
        for (i = 0; i < n; i++)
            xb[i] = fm_tanhf(xb[i] * d) * dn;
    }
    /* the mix */
    {
        float gl = g * s->gl, gr = g * s->gr;
        for (i = 0; i < n; i++) {
            float x = xb[i] * eb[i];
            bl[i] += x * gl;
            br[i] += x * gr;
        }
    }
    s->lph += ld->lh * (float)n * dt;
    if (s->lph >= 1.0f)
        s->lph -= 1.0f;
    /* done? */
    if (ld->src == SRC_MODAL) {
        float ring = (ld->ix > 0.0f ? ld->ix : 0.6f) * lk * 1.6f;
        if (!s->bleft && !((ld->fl & LF_LOOP) && v->held) && s->tb > ring + a && (!(ld->fl & LF_HOLD) || !v->held))
            s->st = 3;
    } else if (s->e < 0.00008f && s->tb > a && !s->bleft && !((ld->fl & LF_LOOP) && v->held)
               && (s->st == 2 || (sus <= 0.0f && !(ld->fl & LF_HOLD))))
        s->st = 3;
    return s->st != 3;
}

/* ---------------------------------------------------------- the master bus --- */
#define FDN_N 8u
static const uint16_t FDN_BASE[FDN_N] = {1427, 1637, 1871, 2063, 2287, 2531, 2803, 3109};
#define FDN_MAXSZ 1.6f
#define FDN_CAP(i) ((uint32_t)(FDN_BASE[i] * FDN_MAXSZ) + 2u)
#define FDN_TOTAL 28800u
static int16_t fdn_buf[FDN_TOTAL] PLAT_POOL;
static uint32_t fdn_off[FDN_N], fdn_cap[FDN_N], fdn_len[FDN_N], fdn_w[FDN_N];
static float fdn_g[FDN_N], fdn_lp[FDN_N], fdn_damp;
#define PRE_N 2700u
static int16_t pre_buf[PRE_N] PLAT_POOL;
static uint32_t pre_w, pre_d;
#define ECHO_N 22000u
static int16_t echo_buf[ECHO_N] PLAT_POOL;
static uint32_t echo_w, echo_d;
static float echo_lp;
#define TUN_N 512u
static float tun_buf[TUN_N] PLAT_POOL;
static uint32_t tun_w;
static float bus_l[256], bus_r[256];
static float lp1l, lp1r, lp2l, lp2r, hp_l, hp_r, c_hp1, c_hp2, c_lp1, c_lp2, c_lp3, film_ph;
static float gain_now, level_pk;
static uint32_t level_out, nvoices;

static PLAT_RAM_CODE void space_apply(void)
{
    const space_t *sp = &SPACE[conf.space];
    uint32_t i;
    for (i = 0; i < FDN_N; i++) {
        uint32_t len = (uint32_t)((float)FDN_BASE[i] * fm_clampf(sp->size, 0.2f, FDN_MAXSZ));
        if (len >= fdn_cap[i])
            len = fdn_cap[i] - 1u;
        fdn_len[i] = len;
        fdn_g[i] = fm_exp2f(-9.966f * (float)len / (fm_maxf(sp->rt60, 0.1f) * SR));
    }
    fdn_damp = 1.0f - fm_expf(-TWO_PI * sp->damp / SR);
    pre_d = (uint32_t)(sp->pre_ms * SR / 1000.0f) + 1u;
    if (pre_d >= PRE_N)
        pre_d = PRE_N - 1u;
    echo_d = (uint32_t)(sp->echo_ms * SR / 1000.0f);
    if (echo_d >= ECHO_N)
        echo_d = ECHO_N - 1u;
}

static inline __attribute__((always_inline)) float one_pole(float hz) { return 1.0f - fm_expf(-TWO_PI * hz / SR); }

void sfx_init(void)
{
    uint32_t i, off = 0;
    for (i = 0; i < FDN_N; i++) {
        fdn_off[i] = off;
        fdn_cap[i] = FDN_CAP(i);
        off += fdn_cap[i];
    }
    for (i = 0; i <= SIN_N; i++)
        SIN_T[i] = fm_sinf(6.2831853f * (float)i / (float)SIN_N);
    conf.len = 10;
    conf_q = conf;
    PLAT_FAR(space_apply)();
}

void sfx_panic(void)
{
    uint32_t i;
    for (i = 0; i < SFX_NV; i++)
        vo[i].on = 0;
}

static PLAT_RAM_CODE void take_commands(void)
{
    while (cq_r != cq_w) {
        cmd_t *c = &cq[cq_r & (NCMD - 1u)];
        uint32_t i;
        if (c->type == CMD_KEY && c->s) {
            for (i = 0; i < SFX_NV; i++)     /* the same key again: its old voice lets go */
                if (vo[i].on && vo[i].id == c->id)
                    vo[i].held = 0;
            voice_start(voice_free(), c->s, c->id, c->ratio, c->big, c->vel, c->gain);
        } else if (c->type == CMD_REL) {
            for (i = 0; i < SFX_NV; i++)
                if (vo[i].on && vo[i].id == c->id)
                    vo[i].held = 0;
        } else if (c->type == CMD_ALLOFF) {
            for (i = 0; i < SFX_NV; i++)
                vo[i].held = 0;
        }
        __asm__ volatile("" ::: "memory");
        cq_r++;
    }
}

static inline __attribute__((always_inline)) int16_t s16(float x)
{
    int32_t v = (int32_t)(x * 8192.0f);
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

/* ------------------------------------------------------------- the sequencer --- */
static seq_t seq_q, seq;
static volatile uint32_t seq_qn, seq_seen;
static float seq_pos;                    /* samples into the current step */
static volatile int32_t seq_cur = -1;
#define SEQ_ID 40u                       /* the tracks' voices: ids 40 .. 47 */
void sfx_seq(const seq_t *q)
{
    seq_q = *q;
    __asm__ volatile("" ::: "memory");
    seq_qn++;
}
int32_t sfx_seq_step(void) { return seq_cur; }

/* a step: each track that has it starts its sound, d samples into this block (its old voice let go first) */
static PLAT_RAM_CODE void seq_fire(uint32_t step, uint32_t d)
{
    uint32_t t, i;
    for (t = 0; t < SEQ_TRACKS; t++) {
        const seq_track_t *tr = &seq.t[t];
        voice_t *v;
        if (!tr->s || !(tr->steps >> step & 1u))
            continue;
        for (i = 0; i < SFX_NV; i++)
            if (vo[i].on && vo[i].id == SEQ_ID + t)
                vo[i].held = 0;
        v = voice_free();
        voice_start(v, tr->s, SEQ_ID + t, 1.0f, tr->big, 100u, tr->trim * (float)tr->vol * (0.6f / 14.0f));
        v->held = 0;                     /* (held sounds: one step, then they let go: a bed wants steps in a row) */
        if ((tr->s->l[0].fl | tr->s->l[1].fl | tr->s->l[2].fl) & (LF_HOLD | LF_LOOP)) {
            uint32_t k, len = 1;         /* a held sound holds to the track's next step */
            for (k = 1; k < SEQ_STEPS && !(tr->steps >> ((step + k) % SEQ_STEPS) & 1u); k++)
                len++;
            v->held = 1;
            v->hold_steps = (float)len;  /* (counted down in seq_clock) */
        }
        v->delay = d;
    }
}

static PLAT_RAM_CODE void seq_clock(uint32_t n)
{
    float step_len, swing_d;
    uint32_t i;
    if (seq_qn != seq_seen) {
        uint8_t was = seq.run;
        const volatile uint8_t *f = (const volatile uint8_t *)&seq_q;
        uint8_t *t = (uint8_t *)&seq;
        uint32_t b;
        seq_seen = seq_qn;
        for (b = 0; b < sizeof seq; b++)
            t[b] = f[b];
        if (seq.run && !was) {           /* start: step 0 now */
            seq_pos = 0.0f;
            seq_cur = 0;
            seq_fire(0, 0);
        } else if (!seq.run && was) {
            seq_cur = -1;
            for (i = 0; i < SFX_NV; i++)
                if (vo[i].on && vo[i].id >= SEQ_ID && vo[i].id < SEQ_ID + SEQ_TRACKS)
                    vo[i].held = 0;
        }
    }
    if (!seq.run)
        return;
    step_len = SR * 60.0f / (float)(seq.bpm < 30u ? 30u : seq.bpm) * 0.25f;
    swing_d = step_len * (float)seq.swing / 20.0f * 0.33f;
    if (seq_pos + (float)n >= step_len) {      /* a step starts in this block */
        uint32_t d = (uint32_t)(step_len - seq_pos), nx = ((uint32_t)seq_cur + 1u) % SEQ_STEPS;
        seq_pos -= step_len;
        seq_cur = (int32_t)nx;
        for (i = 0; i < SFX_NV; i++) {   /* held beds: one step less to go */
            voice_t *v = &vo[i];
            if (v->on && v->held && v->id >= SEQ_ID && v->id < SEQ_ID + SEQ_TRACKS && (v->hold_steps -= 1.0f) <= 0.0f)
                v->held = 0;
        }
        seq_fire(nx, d + ((nx & 1u) ? (uint32_t)swing_d : 0u));
    }
    seq_pos += (float)n;
}

PLAT_RAM_CODE void sfx_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, k, j, c0;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f * 0.9f;
    const space_t *sp;
    float dist, cut, send, wet_lp, dist_g;
    if (conf_seq != conf_seen) {
        uint8_t old_space = conf.space;
        conf_seen = conf_seq;
        {                                /* (byte by byte: a struct copy would call memcpy, in the flash) */
            const volatile uint8_t *f = (const volatile uint8_t *)&conf_q;
            uint8_t *t = (uint8_t *)&conf;
            uint32_t b;
            for (b = 0; b < sizeof conf; b++)
                t[b] = f[b];
        }
        if (conf.space >= NSPACE)
            conf.space = 0;
        if (conf.space != old_space)
            space_apply();
    }
    take_commands();
    seq_clock(n > 256u ? 256u : n);
    sp = &SPACE[conf.space];
    if (n > 256u)
        n = 256u;
    for (i = 0; i < n; i++)
        bus_l[i] = bus_r[i] = 0.0f;
    /* the voices, in control steps of CR samples */
    nvoices = 0;
    for (k = 0; k < SFX_NV; k++) {
        voice_t *v = &vo[k];
        if (!v->on)
            continue;
        nvoices++;
        for (c0 = 0; c0 < n; c0 += CR) {
            uint32_t m = n - c0 < CR ? n - c0 : CR, alive = 0;
            float fp = 1.0f, pan = v->pan, vg = v->gain;
            if (v->delay) {              /* a step later in this block (or the next) */
                v->delay = v->delay > m ? v->delay - m : 0u;
                continue;
            }
            if (v->fly) {                /* a flyby: up in pitch coming, down going, left to right, loudest passing */
                float u = fm_clampf(v->t / v->fly_T * 2.0f - 1.0f, -1.0f, 1.0f);
                fp = fm_exp2f(-(1.7f / 12.0f) * fm_tanhf(3.0f * u));
                pan = 0.9f * fm_tanhf(2.2f * u);
                vg *= 0.3f + 0.7f / (1.0f + 7.0f * u * u);
            }
            if (v->sweep_T > 0.0f)
                pan = -0.9f + 1.8f * fm_clampf(v->t / v->sweep_T, 0.0f, 1.0f);
            for (j = 0; j < SFX_NL; j++) {
                const sfx_layer_t *ld = &v->s->l[j];
                layer_st *s = &v->L[j];
                if (s->st == 3)
                    continue;
                if (s->st)
                    layer_control(ld, s, v, fp, pan);
                alive |= (uint32_t)layer_run(ld, s, v, bus_l + c0, bus_r + c0, m, vg);
            }
            v->t += (float)m / SR;
            if (!alive) {
                v->on = 0;
                break;
            }
        }
    }
    /* the master bus */
    dist = (float)conf.dist / 20.0f;
    cut = 18000.0f / (1.0f + dist * 6.0f);
    if (conf.muffle)
        cut = fm_minf(cut, 650.0f);
    if (conf.space == SP_UNDERWATER)
        cut = fm_minf(cut, 480.0f);
    c_lp1 = one_pole(cut);
    send = sp->verb * (0.7f + 0.9f * dist) + (conf.slowmo ? 0.15f : 0.0f);
    wet_lp = conf.muffle ? 0.3f : 1.0f;
    (void)wet_lp;
    if (sp->color == CO_PHONE) { c_hp1 = one_pole(320.0f); c_lp2 = one_pole(3300.0f); }
    else if (sp->color == CO_RADIO) { c_hp1 = one_pole(480.0f); c_lp2 = one_pole(3000.0f); }
    else if (sp->color == CO_WALKIE) { c_hp1 = one_pole(650.0f); c_lp2 = one_pole(2400.0f); }
    else if (sp->color == CO_MEGA) { c_hp1 = one_pole(750.0f); c_lp2 = one_pole(4200.0f); }
    if (conf.oldfilm) { c_hp2 = one_pole(260.0f); c_lp3 = one_pole(3800.0f); }
    dist_g = 1.0f / (1.0f + dist * 2.2f);
    for (i = 0; i < n; i++) {
        float l = bus_l[i], r = bus_r[i], m, wl, wr;
        /* distance, the muffle: darker */
        lp1l += (l - lp1l) * c_lp1;
        lp1r += (r - lp1r) * c_lp1;
        l = lp1l * dist_g;
        r = lp1r * dist_g;
        /* through a phone, a radio, a walkie-talkie, a megaphone: band-limited, driven, mono */
        if (sp->color >= CO_PHONE && sp->color <= CO_MEGA) {
            float d = sp->color == CO_WALKIE ? 7.0f : sp->color == CO_RADIO ? 3.0f : sp->color == CO_MEGA ? 4.0f : 2.0f;
            m = (l + r) * 0.5f;
            hp_l += (m - hp_l) * c_hp1;
            m -= hp_l;
            lp2l += (m - lp2l) * c_lp2;
            lp2r += (lp2l - lp2r) * c_lp2;
            m = fm_tanhf(lp2r * d) / fm_tanhf(d) * 0.8f;
            if (sp->color == CO_RADIO || sp->color == CO_WALKIE)
                m += nrand() * (sp->color == CO_WALKIE ? 0.012f : 0.006f);
            l = r = m;
        } else if (sp->color == CO_TUNNEL) {   /* a metal pipe: a short comb */
            float y = tun_buf[(tun_w + TUN_N - 397u) & (TUN_N - 1u)];
            m = (l + r) * 0.5f + y * 0.62f;
            tun_buf[tun_w] = m;
            tun_w = (tun_w + 1u) & (TUN_N - 1u);
            l = l * 0.6f + y * 0.5f;
            r = r * 0.6f + y * 0.5f;
        }
        /* old film: mono, thin, crackling, a little wobble */
        if (conf.oldfilm) {
            m = (l + r) * 0.5f;
            hp_r += (m - hp_r) * c_hp2;
            m -= hp_r;
            lp2l += (m - lp2l) * c_lp3;
            m = fm_tanhf(lp2l * 1.6f) * 0.75f;
            film_ph += 1.0f / SR;
            if (frand() < 18.0f / SR)
                m += (0.04f + 0.08f * frand()) * (urand() & 1u ? 1.0f : -1.0f);
            m += nrand() * 0.004f;
            l = r = m;
        }
        /* the echo */
        if (echo_d) {
            uint32_t rd = echo_w >= echo_d ? echo_w - echo_d : echo_w + ECHO_N - echo_d;
            float y = (float)echo_buf[rd] / 8192.0f;
            echo_lp += (y - echo_lp) * 0.35f;
            echo_buf[echo_w] = s16((l + r) * 0.5f + echo_lp * sp->echo_fb);
            l += echo_lp * sp->echo_mix;
            r += echo_lp * sp->echo_mix * 0.85f;
        } else
            echo_buf[echo_w] = 0;
        if (++echo_w >= ECHO_N)
            echo_w = 0;
        /* the room: pre-delay, then 8 lines through a Hadamard matrix */
        wl = wr = 0.0f;
        if (send > 0.0f) {
            float in, y[FDN_N], a0, a1, a2, a3, b0, b1, b2, b3;
            pre_buf[pre_w] = s16((l + r) * 0.5f * send);
            in = (float)pre_buf[pre_w >= pre_d ? pre_w - pre_d : pre_w + PRE_N - pre_d] * (1.0f / 8192.0f);
            for (k = 0; k < FDN_N; k++) {
                uint32_t rd = fdn_w[k] >= fdn_len[k] ? fdn_w[k] - fdn_len[k] : fdn_w[k] + fdn_cap[k] - fdn_len[k];
                float x = (float)fdn_buf[fdn_off[k] + rd] / 8192.0f;
                fdn_lp[k] += (x - fdn_lp[k]) * fdn_damp;
                y[k] = fdn_lp[k];
            }
            wl = (y[0] + y[2] + y[4] + y[6]) * 0.5f;
            wr = (y[1] + y[3] + y[5] + y[7]) * 0.5f;
            /* the fast Walsh-Hadamard transform, scaled to keep the energy */
            a0 = y[0] + y[1]; a1 = y[0] - y[1]; a2 = y[2] + y[3]; a3 = y[2] - y[3];
            b0 = y[4] + y[5]; b1 = y[4] - y[5]; b2 = y[6] + y[7]; b3 = y[6] - y[7];
            y[0] = a0 + a2; y[2] = a0 - a2; y[1] = a1 + a3; y[3] = a1 - a3;
            y[4] = b0 + b2; y[6] = b0 - b2; y[5] = b1 + b3; y[7] = b1 - b3;
            for (k = 0; k < 4u; k++) {
                float p = y[k], q = y[k + 4u];
                y[k] = (p + q) * 0.35355339f;
                y[k + 4u] = (p - q) * 0.35355339f;
            }
            for (k = 0; k < FDN_N; k++) {
                fdn_buf[fdn_off[k] + fdn_w[k]] = s16(y[k] * fdn_g[k] + in * ((k & 1u) ? -0.5f : 0.5f));
                if (++fdn_w[k] >= fdn_cap[k])
                    fdn_w[k] = 0;
            }
        } else
            pre_buf[pre_w] = 0;
        if (++pre_w >= PRE_N)
            pre_w = 0;
        l += wl;
        r += wr;
        /* make-up gain, then a soft limiter: loud, never harsh */
        l = fm_tanhf(l * 3.0f);
        r = fm_tanhf(r * 3.0f);
        m = fm_fabsf(l) > fm_fabsf(r) ? fm_fabsf(l) : fm_fabsf(r);
        if (m > level_pk)
            level_pk = m;
        gain_now += (gain - gain_now) * 0.004f;
        lr[2 * i] = (int32_t)(l * gain_now);
        lr[2 * i + 1] = (int32_t)(r * gain_now);
    }
    level_out = (uint32_t)(fm_clampf(level_pk, 0.0f, 1.0f) * 255.0f);
    level_pk *= 0.85f;
}

uint32_t sfx_level(void) { return level_out; }
uint32_t sfx_voices(void) { return nvoices; }
