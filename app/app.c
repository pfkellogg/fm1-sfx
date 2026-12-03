/* SPDX-License-Identifier: MIT
 * Copyright (C) 2026 Patrick Kellogg (aikellogg.com). Built on fm1-base by Charles Vestal (MPL-2.0), from its
 * template. The pictures are Noto Color Emoji (Google, SIL Open Font License 1.1). */
/* BIG SCREEN SFX: sound effects for people making movies. 14 banks of 16 sounds, all made as they play, so no two hits
 * are the same. Plug the FM-1 into the computer: it is a USB sound card, so your video editor records what you play,
 * in time with the picture.
 *
 *   keys      the bank's sounds: each white key its own; a black key the bigger one of the white key to its left
 *   PRESETS   the bank           OCT- / OCT+  the bank, one down / up
 *   SELECT    one sound across all the keys, in pitch (turn back to MAP: every key its own sound)
 *   ALGORITHM the space: dry, room, hall, cave, church, outdoors, canyon, stadium, tunnel, phone, radio,
 *             walkie-talkie, megaphone, underwater
 *   KNOB 1    distance (close .. far)       KNOB 2  pitch (bigger .. smaller)
 *   KNOB 3    length (shorter .. longer)    KNOB 4  variation (each hit more different)
 *   FX        SLOW-MO        LFO   FLYBY (a Doppler pass, left to right)     ENV   BOOM (a trailer hit under it)
 *   EDIT      MUFFLE (behind a wall)        GLO   OLD FILM                   SEL   PAN (center, left, right, random,
 *   ARP       LATCH (beds keep going)       SEQ   SLATE (a beep, then the clap: to sync)              a sweep)
 *   REC       record a cue pass             PLAY  play it back                 HOME  the key map, then the controls
 *   SAVE      keeps the settings, the cue pass and the pattern
 *
 * SEQ (a tap) opens the SEQUENCER: 8 tracks of 16 steps, a sound effect on each track.
 *   white keys  the 16 steps of the track: on / off       black keys, OCT- / OCT+  the track (it plays)
 *   PRESETS     the track's bank          SELECT  its sound          PLAY  start / stop the loop
 *   KNOB 1 tempo  KNOB 2 swing  KNOB 3 the track's volume  KNOB 4 variation      REC  clear the track
 *   SEQ (a tap) back to the keys, the loop still playing: play over it.  SEQ held a second: the SLATE
 *
 * Screen (best practice for FM-1 Big Screen): flat colours, bands drawn only when they change. */
#include "fastmath.h"
#include "sfx.h"
#include "icons.h"
#ifdef SFX_NO_TRIMS
#define TRIM(b, i) 1.0f
#else
#define TRIM(b, i) SND_TRIM[b][i]
#endif

/* ---------------------------------------------------------------- settings --- */
#define SET_MAGIC 0x53465831u            /* "SFX1" */
typedef struct {
    uint32_t magic;
    uint8_t bank, sel;                   /* sel 0: MAP, 1..16: that sound across the keys */
    uint8_t latch, rsv;
    sfx_conf_t c;
} settings_t;
static settings_t set;
static uint8_t set_dirty;

/* ----------------------------------------------------------------- the cue --- */
#define CUE_MAX 460u
typedef struct {
    uint32_t t;                          /* ms from the start */
    uint8_t key, vel, bank, sel;         /* vel 0: a release */
} cue_ev_t;
typedef struct {
    uint32_t magic, n;
    cue_ev_t ev[CUE_MAX];
} cue_t;
#define CUE_MAGIC 0x43554531u            /* "CUE1" */
static cue_t cue;
static uint8_t recording, cue_playing;
static uint32_t cue_t0, cue_i;

/* ------------------------------------------------------------- the pattern --- */
#define PAT_MAGIC 0x50415431u            /* "PAT1" */
typedef struct {
    uint32_t magic;
    struct { uint8_t bank, snd, big, vol; uint16_t steps, rsv; } t[SEQ_TRACKS];
    uint16_t bpm;
    uint8_t swing, track;
} pat_t;
static pat_t pat;
static uint8_t seq_mode, seq_run;
static void pat_defaults(void)
{
    /* a foley beat: a kick for the bass drum, a slap for the snare, gravel for the hi-hat, a pop, a dog, a laser */
    static const uint8_t D[SEQ_TRACKS][2] = {{2, 1}, {2, 2}, {0, 2}, {10, 3}, {5, 0}, {3, 0}, {13, 0}, {4, 0}};
    static const uint16_t ST[SEQ_TRACKS] = {0x1111, 0x1010, 0x5555, 0x8080, 0x0800, 0x4000, 0, 0};
    uint32_t t;
    pat.magic = PAT_MAGIC;
    for (t = 0; t < SEQ_TRACKS; t++) {
        pat.t[t].bank = D[t][0];
        pat.t[t].snd = D[t][1];
        pat.t[t].big = 0;
        pat.t[t].vol = 14;
        pat.t[t].steps = ST[t];
        pat.t[t].rsv = 0;
    }
    pat.bpm = 104;
    pat.swing = 4;
    pat.track = 0;
}
static void pat_load(void)
{
    uint32_t t;
    if (plat_store_load(OBJ_PAT, &pat, sizeof pat) != (int)sizeof pat || pat.magic != PAT_MAGIC || pat.track >= SEQ_TRACKS
        || pat.bpm < 40u || pat.bpm > 240u || pat.swing > 20u) {
        pat_defaults();
        return;
    }
    for (t = 0; t < SEQ_TRACKS; t++)
        if (pat.t[t].bank >= NBANK || pat.t[t].snd >= NSND || pat.t[t].vol > 20u)
            pat_defaults();
}

/* ------------------------------------------------------------------- sound --- */
static const uint8_t WHITE[16] = PLAT_WHITE_KEYS;
static const uint8_t BLACK[11] = PLAT_BLACK_KEYS;
static uint8_t black_of[NKEYS];
static int8_t white_of[NKEYS];           /* key -> its white index (a black key: the white to its left) */
static uint8_t is_black[NKEYS];

static void sound_for(uint32_t key, uint32_t bank, uint32_t sel, const sfx_t **s, float *ratio, int *big)
{
    if (sel) {                           /* one sound in pitch: C4 (key 7) as made */
        *s = &BANKS[bank].snd[sel - 1u];
        *ratio = fm_exp2f(((float)key - 7.0f) / 12.0f);
        *big = 0;
    } else {
        *s = &BANKS[bank].snd[white_of[key]];
        *ratio = 1.0f;
        *big = is_black[key];
    }
}

static volatile int32_t shown_snd = -1;  /* the last sound played (for the screen): bank << 8 | index, big << 16 */
static uint32_t latched;                 /* keys latched on */
static uint32_t held_keys;               /* keys down now (the panel's and MIDI's) */

static void play_key(uint32_t key, uint32_t vel, uint32_t bank, uint32_t sel, int from_cue)
{
    const sfx_t *s;
    float ratio;
    int big;
    if (key >= NKEYS)
        return;
    if (set.latch && (latched >> key & 1u) && !from_cue) {   /* LATCH: a latched key pressed again lets go */
        latched &= ~(1u << key);
        sfx_release(key);
        return;
    }
    sound_for(key, bank, sel, &s, &ratio, &big);
    sfx_key(key, s, ratio, big, vel, TRIM(bank, sel ? sel - 1u : (uint32_t)white_of[key]));
    if (set.c.boom)
        sfx_key(32u + key, &SND_BOOM, 1.0f, big, vel, 1.0f);
    if (set.latch)
        latched |= 1u << key;
    shown_snd = (int32_t)(bank << 8 | (sel ? sel - 1u : (uint32_t)white_of[key]) | (uint32_t)(sel ? 0 : big) << 16);
    if (recording && cue.n < CUE_MAX && !from_cue) {
        if (!cue.n)
            cue_t0 = plat_ms();
        cue.ev[cue.n].t = plat_ms() - cue_t0;
        cue.ev[cue.n].key = (uint8_t)key;
        cue.ev[cue.n].vel = (uint8_t)vel;
        cue.ev[cue.n].bank = (uint8_t)bank;
        cue.ev[cue.n].sel = (uint8_t)sel;
        cue.n++;
    }
}

static void release_key(uint32_t key, int from_cue)
{
    if (key >= NKEYS)
        return;
    if (!(set.latch && (latched >> key & 1u)))
        sfx_release(key);
    sfx_release(32u + key);
    if (recording && cue.n && cue.n < CUE_MAX && !from_cue) {
        cue.ev[cue.n].t = plat_ms() - cue_t0;
        cue.ev[cue.n].key = (uint8_t)key;
        cue.ev[cue.n].vel = 0;
        cue.ev[cue.n].bank = set.bank;
        cue.ev[cue.n].sel = set.sel;
        cue.n++;
    }
}

static void pat_dirty(void);
static void seq_push(void)
{
    seq_t q;
    uint32_t t;
    for (t = 0; t < SEQ_TRACKS; t++) {
        q.t[t].s = &BANKS[pat.t[t].bank].snd[pat.t[t].snd];
        q.t[t].trim = TRIM(pat.t[t].bank, pat.t[t].snd);
        q.t[t].steps = pat.t[t].steps;
        q.t[t].big = pat.t[t].big;
        q.t[t].vol = pat.t[t].vol;
    }
    q.bpm = pat.bpm;
    q.swing = pat.swing;
    q.run = seq_run;
    sfx_seq(&q);
}
static void track_preview(void)
{
    uint32_t t = pat.track;
    sfx_key(30u, &BANKS[pat.t[t].bank].snd[pat.t[t].snd], 1.0f, pat.t[t].big, 100u,
            TRIM(pat.t[t].bank, pat.t[t].snd) * (float)pat.t[t].vol / 14.0f);
    shown_snd = (int32_t)((uint32_t)pat.t[t].bank << 8 | pat.t[t].snd | (uint32_t)pat.t[t].big << 16);
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12) { PLAT_FAR(sfx_render)(lr, n, master_q12); }

void app_panic(void)
{
    sfx_panic();
    latched = 0;
}

/* ---------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    uint32_t i;
    for (i = 0; i < sizeof set; i++)
        ((uint8_t *)&set)[i] = 0;
    set.magic = SET_MAGIC;
    set.c.len = 10;
    set.c.var = 6;
    set.c.space = SP_ROOM;
}

static void settings_load(void)
{
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC || set.bank >= NBANK
        || set.sel > NSND || set.c.space >= NSPACE || set.c.pan >= NPAN || set.c.dist > 20u || set.c.len > 20u
        || set.c.var > 20u || set.c.pitch < -12 || set.c.pitch > 12)
        settings_defaults();
}

static void cue_load(void)
{
    if (plat_store_load(OBJ_CUE, &cue, sizeof cue) < 8 || cue.magic != CUE_MAGIC || cue.n > CUE_MAX)
        cue.n = 0;
    cue.magic = CUE_MAGIC;
}

void app_init(void)
{
    uint32_t k, w = 0;
    for (k = 0; k < NKEYS; k++) {
        if (w < 16u && WHITE[w] == k) {
            white_of[k] = (int8_t)w++;
            is_black[k] = 0;
        } else {
            white_of[k] = (int8_t)(w ? w - 1u : 0u);
            is_black[k] = 1;
        }
        black_of[k] = 255;
    }
    for (k = 0; k < 11u; k++)
        black_of[BLACK[k]] = (uint8_t)k;
    sfx_init();
    touch_on(1);                         /* velocity from the keys: a soft tap, a quieter hit */
    settings_load();
    cue_load();
    pat_load();
    sfx_set(&set.c);
    seq_push();
}

/* ---------------------------------------------------------------------- UI --- */
enum { R_HEAD = 1, R_BANK = 2, R_STAGE = 4, R_KEYS = 8, R_FOOT = 16, R_ALL = 31 };
static struct {
    char msg[2][28];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t redraw, page, msg_shown;     /* page 0 play, 1 key map, 2 controls */
    int32_t seen_snd;
    uint32_t seen_level, level_t, seen_keys;
    uint8_t seen_rec, seen_play;
    uint32_t seq_t;                      /* SEQ went down (0: not held) */
    uint8_t seq_held;                    /* its hold already gave the slate */
    int32_t seen_step;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}
static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[64];
    for (i = 0; i < 27u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 27u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1500u;
    ui.redraw |= R_HEAD;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}
void app_redraw(void) { ui.redraw = R_ALL; }

static void pat_dirty(void)
{
    set_dirty = 1;
    seq_push();
}
static void track_say(void)
{
    char t[8];
    t[0] = 'T';
    int_text((int32_t)pat.track + 1, t + 1);
    app_say(t, BANKS[pat.t[pat.track].bank].snd[pat.t[pat.track].snd].name);
}

static void changed(uint8_t bands)
{
    set_dirty = 1;
    sfx_set(&set.c);
    ui.redraw |= bands;
}

static void toggle(uint8_t *f, const char *name)
{
    *f = (uint8_t)!*f;
    changed(R_FOOT);
    app_say(name, *f ? "ON" : "OFF");
}

static void bank_step(int32_t d)
{
    set.bank = (uint8_t)((set.bank + NBANK + (uint32_t)(d > 0 ? 1 : NBANK - 1)) % NBANK);
    set.sel = 0;
    changed(R_ALL);
    app_say("BANK", BANKS[set.bank].name);
}

static void pct_say(const char *what, uint32_t v)
{
    char t[12];
    int_text((int32_t)(v * 5u), t);
    text_cat(t, "%");
    app_say(what, t);
}

static void cue_play_toggle(void)
{
    if (cue_playing) {
        cue_playing = 0;
        sfx_all_off();
        latched = 0;
        app_say("CUE", "STOPPED");
    } else if (cue.n) {
        if (recording)
            recording = 0;
        sfx_all_off();
        latched = 0;
        cue_playing = 1;
        cue_i = 0;
        cue_t0 = plat_ms();
        app_say("CUE", "PLAYING");
    } else
        app_say("CUE", "EMPTY: PRESS REC");
    ui.redraw |= R_HEAD | R_FOOT;
}

static void cue_tick(void)
{
    uint32_t now = plat_ms() - cue_t0;
    while (cue_playing && cue_i < cue.n && cue.ev[cue_i].t <= now) {
        const cue_ev_t *e = &cue.ev[cue_i++];
        if (e->vel)
            play_key(e->key, e->vel, e->bank, e->sel, 1);
        else
            release_key(e->key, 1);
    }
    if (cue_playing && cue_i >= cue.n && now > (cue.n ? cue.ev[cue.n - 1u].t : 0u) + 1500u) {
        cue_playing = 0;
        sfx_all_off();
        ui.redraw |= R_HEAD | R_FOOT;
        app_say("CUE", "DONE");
    }
}

static void midi_poll(void)
{
    /* MIDI in, from the main loop (fm1-base queues it): notes play the keys, a program change picks the bank */
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit) && seq_mode) {   /* the sequencer: a step, or a track */
            if (!is_black[k]) {
                uint32_t w = (uint32_t)white_of[k];
                pat.t[pat.track].steps ^= (uint16_t)(1u << w);
                pat_dirty();
                app_say(pat.t[pat.track].steps >> w & 1u ? "STEP ON" : "STEP OFF", BANKS[pat.t[pat.track].bank].snd[pat.t[pat.track].snd].name);
            } else if (black_of[k] < SEQ_TRACKS) {
                pat.track = black_of[k];
                track_preview();
                track_say();
            }
            ui.redraw |= R_STAGE | R_FOOT;
        } else if (seq_mode) {
            ;                            /* (a key let go: nothing, in the sequencer) */
        } else if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            play_key(k, v ? v : 100u, set.bank, set.sel, 0);   /* (no MIDI note out: a computer's app would answer
                                                                 * it with a piano of its own) */
            ui.redraw |= R_STAGE | R_KEYS;
        } else if (!(keys & bit) && (ui.keys & bit)) {
            release_key(k, 0);
            ui.redraw |= R_KEYS;
        }
    }
    held_keys = keys;
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        switch (k) {
        case B_OCTDN:
        case B_OCTUP:
            if (seq_mode) {
                pat.track = (uint8_t)((pat.track + SEQ_TRACKS + (k == B_OCTUP ? 1u : SEQ_TRACKS - 1u)) % SEQ_TRACKS);
                track_preview();
                track_say();
                ui.redraw |= R_STAGE | R_FOOT;
            } else
                bank_step(k == B_OCTUP ? 1 : -1);
            break;
        case B_FX: toggle(&set.c.slowmo, "SLOW-MO"); break;
        case B_LFO: toggle(&set.c.flyby, "FLYBY"); break;
        case B_ENV: toggle(&set.c.boom, "BOOM"); break;
        case B_EDIT: toggle(&set.c.muffle, "MUFFLE"); break;
        case B_GLO: toggle(&set.c.oldfilm, "OLD FILM"); break;
        case B_SEL:
            set.c.pan = (uint8_t)((set.c.pan + 1u) % NPAN);
            changed(R_FOOT);
            app_say("PAN", PAN_NAME[set.c.pan]);
            break;
        case B_ARP:
            set.latch = (uint8_t)!set.latch;
            if (!set.latch && latched) {   /* latch off: everything latched lets go */
                uint32_t j;
                for (j = 0; j < NKEYS; j++)
                    if (latched >> j & 1u)
                        sfx_release(j);
                latched = 0;
            }
            changed(R_FOOT);
            app_say("LATCH", set.latch ? "ON: PRESS AGAIN TO STOP" : "OFF");
            break;
        case B_SEQ:                      /* a tap: the sequencer in or out (on release); held a second: the slate */
            ui.seq_t = plat_ms();
            ui.seq_held = 0;
            break;
        case B_REC:
            if (seq_mode) {
                pat.t[pat.track].steps = 0;
                pat_dirty();
                app_say("TRACK CLEARED", BANKS[pat.t[pat.track].bank].snd[pat.t[pat.track].snd].name);
                ui.redraw |= R_STAGE;
                break;
            }
            if (recording) {
                recording = 0;
                {
                    char t[16];
                    int_text((int32_t)cue.n, t);
                    text_cat(t, " EVENTS");
                    app_say("CUE RECORDED", t);
                }
            } else {
                cue_playing = 0;
                recording = 1;
                cue.n = 0;
                app_say("RECORDING", "PLAY YOUR CUE");
            }
            ui.redraw |= R_HEAD | R_FOOT;
            break;
        case B_PLAY:
            if (seq_mode) {
                seq_run = (uint8_t)!seq_run;
                seq_push();
                app_say("SEQUENCER", seq_run ? "PLAYING" : "STOPPED");
                ui.redraw |= R_HEAD | R_STAGE | R_FOOT;
            } else
                cue_play_toggle();
            break;
        case B_HOME:
            ui.page = (uint8_t)((ui.page + 1u) % 3u);
            ui.redraw = R_ALL;
            break;
        case B_SAVE:
            cue.magic = CUE_MAGIC;
            if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0
                && plat_store_save(OBJ_CUE, &cue, 8u + cue.n * sizeof(cue_ev_t)) == 0
                && plat_store_save(OBJ_PAT, &pat, sizeof pat) == 0) {
                set_dirty = 0;
                app_say("SAVED", "SETTINGS, CUE, PATTERN");
            } else
                app_say("SAVE", "FAILED");
            break;
        default:
            break;
        }
    }
    if (ui.seq_t) {                      /* SEQ: held a second, the slate; let go sooner, the sequencer in or out */
        if (btn >> B_SEQ & 1u) {
            if (!ui.seq_held && plat_ms() - ui.seq_t >= 800u) {
                ui.seq_held = 1;
                sfx_key(31u, &SND_SLATE, 1.0f, 0, 120u, 1.0f);
                shown_snd = -2;
                ui.redraw |= R_STAGE;
                app_say("SLATE", "BEEP... CLAP!");
            }
        } else {
            if (!ui.seq_held) {
                seq_mode = (uint8_t)!seq_mode;
                ui.page = 0;
                ui.redraw = R_ALL;
                app_say(seq_mode ? "SEQUENCER" : "KEYS", seq_mode ? "WHITE KEYS: STEPS" : seq_run ? "THE LOOP PLAYS ON" : "A SOUND EACH");
            }
            ui.seq_t = 0;
        }
    }
    for (k = 0; k < NE; k++) {
        char t[20];
        if ((e = plat_enc((int)k)) == 0)
            continue;
        if (seq_mode && (k == EN_PRESET || k == EN_SELECT || k == EN_K1 || k == EN_K2 || k == EN_K3)) {
            uint8_t *bk = &pat.t[pat.track].bank, *sn = &pat.t[pat.track].snd;
            if (k == EN_PRESET) {
                *bk = (uint8_t)((*bk + NBANK + (e > 0 ? 1u : NBANK - 1u)) % NBANK);
                *sn = 0;
                track_preview();
                track_say();
            } else if (k == EN_SELECT) {
                int32_t x = (int32_t)*bk * (int32_t)NSND + *sn + (e > 0 ? 1 : -1);   /* on into the next bank */
                x = (x + (int32_t)(NBANK * NSND)) % (int32_t)(NBANK * NSND);
                *bk = (uint8_t)(x / (int32_t)NSND);
                *sn = (uint8_t)(x % (int32_t)NSND);
                track_preview();
                track_say();
            } else if (k == EN_K1) {
                pat.bpm = (uint16_t)clamp((int32_t)pat.bpm + 2 * e, 40, 240);
                int_text((int32_t)pat.bpm, t);
                text_cat(t, " BPM");
                app_say("TEMPO", t);
            } else if (k == EN_K2) {
                pat.swing = (uint8_t)clamp((int32_t)pat.swing + e, 0, 20);
                pct_say("SWING", pat.swing);
            } else {
                pat.t[pat.track].vol = (uint8_t)clamp((int32_t)pat.t[pat.track].vol + e, 0, 20);
                pct_say("TRACK VOLUME", pat.t[pat.track].vol);
            }
            pat_dirty();
            ui.redraw |= R_STAGE | R_FOOT;
            continue;
        }
        switch (k) {
        case EN_PRESET: bank_step(e); break;
        case EN_SELECT:
            set.sel = (uint8_t)clamp((int32_t)set.sel + (e > 0 ? 1 : -1), 0, (int32_t)NSND);
            changed(R_STAGE | R_FOOT | R_KEYS);
            app_say(set.sel ? "IN PITCH" : "KEYS", set.sel ? BANKS[set.bank].snd[set.sel - 1u].name : "MAP: A SOUND EACH");
            if (set.sel)
                shown_snd = (int32_t)(set.bank << 8 | (set.sel - 1u));
            break;
        case EN_ALGO:
            set.c.space = (uint8_t)((set.c.space + NSPACE + (e > 0 ? 1u : NSPACE - 1u)) % NSPACE);
            changed(R_FOOT);
            app_say("SPACE", SPACE_NAME[set.c.space]);
            break;
        case EN_K1:
            set.c.dist = (uint8_t)clamp((int32_t)set.c.dist + e, 0, 20);
            changed(R_FOOT);
            pct_say("DISTANCE", set.c.dist);
            break;
        case EN_K2:
            set.c.pitch = (int8_t)clamp(set.c.pitch + e, -12, 12);
            changed(R_FOOT);
            t[0] = 0;
            if (set.c.pitch > 0)
                text_cat(t, "+");
            int_text(set.c.pitch, t + (set.c.pitch > 0));
            text_cat(t, set.c.pitch < 0 ? " BIGGER" : set.c.pitch > 0 ? " SMALLER" : " AS MADE");
            app_say("PITCH", t);
            break;
        case EN_K3:
            set.c.len = (uint8_t)clamp((int32_t)set.c.len + e, 0, 20);
            changed(R_FOOT);
            pct_say("LENGTH", set.c.len);
            break;
        case EN_K4:
            set.c.var = (uint8_t)clamp((int32_t)set.c.var + e, 0, 20);
            changed(R_FOOT);
            pct_say("VARIATION", set.c.var);
            break;
        default:
            break;
        }
    }
    {
        uint32_t pkt;
        int port;
        (void)midi_poll;
        while (plat_midi_in(&pkt, &port)) {   /* MIDI in: notes play the keys (folded onto them), a program the bank */
            uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24;
            uint32_t key = (d1 + 27u * 4u - 53u) % 27u;
            if ((st & 0xF0u) == 0x90u && d2)
                play_key(key, d2, set.bank, set.sel, 0), ui.redraw |= R_STAGE;
            else if ((st & 0xF0u) == 0x80u || (st & 0xF0u) == 0x90u)
                release_key(key, 0);
            else if ((st & 0xF0u) == 0xC0u && d1 < NBANK) {
                set.bank = (uint8_t)d1;
                set.sel = 0;
                changed(R_ALL);
            }
        }
    }
    cue_tick();
    ui.keys = keys;
    ui.btn = btn;
    {
        uint32_t lit = (cue_playing ? 1u << B_PLAY : 0u) | (recording ? 1u << B_REC : 0u) | (set_dirty ? 1u << B_SAVE : 0u)
            | (set.c.slowmo ? 1u << B_FX : 0u) | (set.c.flyby ? 1u << B_LFO : 0u) | (set.c.boom ? 1u << B_ENV : 0u)
            | (set.c.muffle ? 1u << B_EDIT : 0u) | (set.c.oldfilm ? 1u << B_GLO : 0u) | (set.c.pan ? 1u << B_SEL : 0u)
            | (set.latch ? 1u << B_ARP : 0u) | (ui.page ? 1u << B_HOME : 0u) | btn;
        plat_glow(1);
        plat_play_red(recording);
        if (seq_mode) {                  /* the sequencer: the track's steps on the white keys, the playhead, the track */
            uint32_t kl = 0, w;
            int32_t st = sfx_seq_step();
            for (w = 0; w < SEQ_STEPS; w++)
                if ((pat.t[pat.track].steps >> w & 1u) ^ (st == (int32_t)w))
                    kl |= 1u << WHITE[w];
            kl |= 1u << BLACK[pat.track];
            lit = (lit & ~(1u << B_PLAY)) | (seq_run ? 1u << B_PLAY : 0u) | 1u << B_SEQ;
            plat_leds(lit, kl | keys);
        } else
            plat_leds(lit | (recording ? 1u << B_PLAY : 0u) | (seq_run ? 1u << B_SEQ : 0u), keys | latched);
    }
}
void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ drawing --- */
#define C_FILM RGB(18, 18, 22)
#define C_HOLE RGB(70, 70, 78)
#define C_AMBER RGB(255, 196, 64)
#define C_CREAM RGB(245, 236, 214)
#define C_RED RGB(230, 40, 40)
#define C_GREEN RGB(60, 210, 90)
#define C_PANEL RGB(32, 32, 38)
#define C_MUTE RGB(120, 120, 130)

static uint8_t icon_px[ICON_S * ICON_S];
static int32_t icon_have = -1;
static void icon_decode(uint32_t id)
{
    uint32_t i = ICON_OFF[id], end = ICON_OFF[id + 1u], o = 0;
    if ((int32_t)id == icon_have)
        return;
    while (i < end && o < ICON_S * ICON_S) {
        uint32_t b = ICON_DATA[i++], n = (b >> 4) + 1u, c = b & 15u;
        while (n-- && o < ICON_S * ICON_S)
            icon_px[o++] = (uint8_t)c;
    }
    icon_have = (int32_t)id;
}
/* the picture at (x, y) on the canvas, size px square (nearest: 64, 32, 24 ...) */
static void icon_draw(uint32_t id, int32_t x, int32_t y, int32_t size)
{
    int32_t u, v;
    icon_decode(id);
    for (v = 0; v < size; v++) {
        const uint8_t *row = icon_px + (uint32_t)(v * ICON_S / size) * ICON_S;
        for (u = 0; u < size; u++) {
            uint32_t c = row[u * ICON_S / size];
            if (c)
                cv_pset(x + u, y + v, ICON_PAL[id][c]);
        }
    }
}

static void draw_head(void)
{
    uint32_t now = plat_ms(), x;
    cv_begin(240, 24, C_FILM);
    for (x = 4; x < 240u; x += 14u) {    /* the film's sprocket holes */
        cv_rect((int32_t)x, 1, 7, 3, C_HOLE);
        cv_rect((int32_t)x, 20, 7, 3, C_HOLE);
    }
    if (now < ui.msg_until) {
        int32_t w = text_w(&FONT_XS, ui.msg[0]) + 6 + text_w(&FONT_XS, ui.msg[1]);
        int32_t x0 = (240 - w) / 2 > 2 ? (240 - w) / 2 : 2;
        x0 = cv_text(x0, 4, &FONT_XS, ui.msg[0], C_AMBER);
        cv_text(x0 + 6, 4, &FONT_XS, ui.msg[1], C_CREAM);
    } else {
        const char *t = "BIG SCREEN SFX";
        cv_text((240 - text_w(&FONT_XS, t)) / 2, 4, &FONT_XS, t, C_AMBER);
    }
    if (recording) {                     /* REC: a red dot */
        cv_rect(6, 7, 9, 9, C_RED);
        cv_text(18, 4, &FONT_XS, "REC", C_RED);
    } else if (cue_playing) {
        int32_t i;
        for (i = 0; i < 9; i++)
            cv_rect(6 + i / 2, 7 + i / 2, 1, 9 - 2 * (i / 2), C_GREEN);
        cv_line(6, 7, 6, 15, C_GREEN);
        cv_text(18, 4, &FONT_XS, "CUE", C_GREEN);
    }
    cv_blit(0, 0);
}

static void draw_bank(void)
{
    const sfx_bank_t *b = &BANKS[set.bank];
    char t[12], n[6];
    cv_begin(240, 34, C_PANEL);
    cv_rect(0, 0, 5, 34, b->ink);
    icon_draw(ICON_BANK(set.bank), 9, 1, 32);
    cv_text(46, 8, &FONT_B, b->name, b->ink);
    t[0] = 0;
    int_text((int32_t)set.bank + 1, n);
    text_cat(t, n);
    text_cat(t, "/");
    int_text((int32_t)NBANK, n);
    text_cat(t, n);
    cv_text(236 - text_w(&FONT_XS, t), 10, &FONT_XS, t, C_MUTE);
    cv_blit(0, 24);
}

/* the stage: the sound just played, its picture big and its name */
static void name_lines(const char *s, char *a, char *b)
{
    uint32_t i, sp = 0, n = 0;
    for (i = 0; s[i]; i++)
        if (s[i] == ' ' && i <= 10u)
            sp = i;
    n = i;
    if (n <= 10u || !sp) {
        for (i = 0; i <= n; i++)
            a[i] = s[i];
        b[0] = 0;
        return;
    }
    for (i = 0; i < sp; i++)
        a[i] = s[i];
    a[sp] = 0;
    for (i = sp + 1u; i <= n; i++)
        b[i - sp - 1u] = s[i];
}
static void draw_stage(void)
{
    int32_t s = shown_snd;
    char a[24], b[24];
    cv_begin(240, 96, C_FILM);
    if (s == -2) {
        icon_draw(ICON_SLATE, 8, 16, 64);
        cv_text(84, 22, &FONT_M, "SLATE", C_CREAM);
        cv_text(84, 54, &FONT_XS, "sync: beep, then clap", C_MUTE);
    } else if (s < 0) {
        icon_draw(ICON_BANK(set.bank), 8, 16, 64);
        cv_text(84, 18, &FONT_B, "PLAY A KEY", C_CREAM);
        cv_text(84, 40, &FONT_XS, "HOME: the key map", C_MUTE);
        cv_text(84, 56, &FONT_XS, "SEQ: the slate", C_MUTE);
    } else {
        uint32_t bk = (uint32_t)s >> 8 & 0xFFu, i = (uint32_t)s & 0xFFu, big = (uint32_t)s >> 16 & 1u;
        const char *nm = BANKS[bk].snd[i].name;
        const felucca_font_t *f = &FONT_M;
        icon_draw(ICON_SND(bk, i), 8, 16, 64);
        name_lines(nm, a, b);
        if (text_w(f, a) > 150 || (b[0] && text_w(f, b) > 150))
            f = &FONT_B;
        cv_text(84, b[0] ? 12 : 26, f, a, C_CREAM);
        if (b[0])
            cv_text(84, 12 + f->h + 2, f, b, C_CREAM);
        if (big)
            cv_text(84, 70, &FONT_XS, "BIGGER (black key)", BANKS[bk].ink);
        else if (set.sel)
            cv_text(84, 70, &FONT_XS, "IN PITCH ACROSS THE KEYS", BANKS[bk].ink);
        else
            cv_text(84, 70, &FONT_XS, BANKS[bk].name, BANKS[bk].ink);
    }
    {                                    /* the level meter, along the bottom */
        uint32_t lv = sfx_level(), w = lv * 228u / 255u;
        cv_rect(6, 90, 228, 4, C_PANEL);
        cv_rect(6, 90, (int32_t)w, 4, lv > 230u ? C_RED : C_AMBER);
        ui.seen_level = lv;
    }
    cv_blit(0, 58);
}

/* the FM-1's 27 keys, each white key in the bank's colour while it sounds */
static void draw_keys(void)
{
    uint32_t k, w = 0;
    const sfx_bank_t *b = &BANKS[set.bank];
    uint32_t on = held_keys | latched;
    cv_begin(240, 44, C_FILM);
    for (k = 0; k < NKEYS; k++) {
        if (is_black[k])
            continue;
        cv_rect((int32_t)(w * 15u), 2, 14, 40, (on >> k & 1u) ? b->ink : C_CREAM);
        w++;
    }
    w = 0;
    for (k = 0; k < NKEYS; k++) {
        if (!is_black[k]) {
            w++;
            continue;
        }
        cv_rect((int32_t)(w * 15u) - 5, 2, 9, 24, (on >> k & 1u) ? b->ink : RGB(30, 30, 30));
    }
    ui.seen_keys = on;
    cv_blit(0, 154);
}

static void chip(int32_t x, int32_t y, const char *s, int on)
{
    int32_t w = text_w(&FONT_T, s) + 6;
    cv_rect(x, y, w, 13, on ? C_AMBER : C_PANEL);
    cv_text(x + 3, y, &FONT_T, s, on ? C_FILM : C_MUTE);
}
static void draw_foot(void)
{
    char t[48], n[8];
    int32_t x = 2;
    cv_begin(240, 42, C_FILM);
    chip(x, 2, "SLOW-MO", set.c.slowmo); x += 49;
    chip(x, 2, "FLYBY", set.c.flyby); x += 37;
    chip(x, 2, "BOOM", set.c.boom); x += 33;
    chip(x, 2, "MUFFLE", set.c.muffle); x += 43;
    chip(x, 2, "FILM", set.c.oldfilm); x += 31;
    chip(x, 2, "LATCH", set.latch);
    t[0] = 0;
    text_cat(t, SPACE_NAME[set.c.space]);
    text_cat(t, "  PAN ");
    text_cat(t, PAN_NAME[set.c.pan]);
    if (set.sel)
        text_cat(t, "  IN PITCH");
    cv_text(4, 15, &FONT_T, t, C_CREAM);
    t[0] = 0;
    text_cat(t, "DIST ");
    int_text((int32_t)set.c.dist * 5, n); text_cat(t, n);
    text_cat(t, "  PITCH ");
    if (set.c.pitch > 0) text_cat(t, "+");
    int_text(set.c.pitch, n); text_cat(t, n);
    text_cat(t, "  LEN ");
    int_text((int32_t)set.c.len * 5, n); text_cat(t, n);
    text_cat(t, "  VAR ");
    int_text((int32_t)set.c.var * 5, n); text_cat(t, n);
    if (cue.n) {
        text_cat(t, "  CUE ");
        int_text((int32_t)cue.n, n); text_cat(t, n);
    }
    cv_text(4, 28, &FONT_T, t, C_MUTE);
    cv_blit(0, 198);
}

/* HOME, page 1: the key map: every white key's sound, picture and name, two columns of eight */
static void draw_map(void)
{
    uint32_t half, i;
    const sfx_bank_t *b = &BANKS[set.bank];
    for (half = 0; half < 2u; half++) {
        cv_begin(240, 108, C_FILM);
        for (i = 0; i < 8u; i++) {
            uint32_t s = half * 4u + (i % 4u) + (i / 4u) * 8u;   /* left column 1..8, right 9..16 */
            int32_t col = (int32_t)(i / 4u), row = (int32_t)(i % 4u);
            int32_t x = col * 120 + 2, y = row * 27;
            char num[4];
            icon_draw(ICON_SND(set.bank, s), x, y + 1, 24);
            num[0] = (char)('A' + (char)(WHITE[s] >= 7u ? (WHITE[s] - 7u) : 0));
            (void)num;
            cv_text(x + 27, y + 6, &FONT_T, b->snd[s].name, s == ((uint32_t)shown_snd & 0xFFu) ? b->ink : C_CREAM);
        }
        cv_blit(0, 24 + half * 108u);
    }
    (void)i;
}

/* HOME, page 2: the controls */
static void draw_help(void)
{
    static const char *const H[] = {
        "KEYS  white: a sound each", "      black: the bigger one",
        "PRESETS / OCT-+  the bank", "SELECT  one sound in pitch",
        "ALGO  the space (14)", "K1 distance   K2 pitch",
        "K3 length     K4 variation", "FX slow-mo  LFO flyby",
        "ENV boom   EDIT muffle", "GLO old film  SEL pan",
        "ARP latch  SEQ sequencer", "SEQ held: the slate", "REC a cue  PLAY it  SAVE",
        "SEQUENCER: white keys steps", "black keys / OCT: the track", "PRESETS SELECT: its sound",
        "K1 tempo K2 swing K3 volume", "PLAY loop  REC clear track"};
    uint32_t half, i;
    for (half = 0; half < 2u; half++) {
        cv_begin(240, 108, C_FILM);
        for (i = 0; i < 9u; i++) {
            uint32_t k = half * 9u + i;
            if (k < sizeof H / sizeof H[0])
                cv_text(6, (int32_t)(i * 12u), &FONT_T, H[k], k < 2u || k >= 13u ? C_AMBER : C_CREAM);
        }
        cv_blit(0, 24 + half * 108u);
    }
}

/* the sequencer: 8 tracks (a picture, 16 steps), the playhead; two bands of four tracks */
static void draw_seq(void)
{
    uint32_t half, r, w;
    int32_t st = sfx_seq_step();
    for (half = 0; half < 2u; half++) {
        cv_begin(240, 80, C_FILM);
        for (r = 0; r < 4u; r++) {
            uint32_t t = half * 4u + r;
            int32_t y = (int32_t)(r * 20u);
            const sfx_bank_t *b = &BANKS[pat.t[t].bank];
            if (t == pat.track)
                cv_rect(0, y, 240, 20, C_PANEL);
            icon_draw(ICON_SND(pat.t[t].bank, pat.t[t].snd), 4, y + 1, 18);
            for (w = 0; w < SEQ_STEPS; w++) {
                int32_t x = 26 + (int32_t)w * 13;
                uint16_t c = (pat.t[t].steps >> w & 1u) ? b->ink : (w % 4u == 0u ? RGB(62, 62, 70) : RGB(40, 40, 46));
                if (!pat.t[t].vol && (pat.t[t].steps >> w & 1u))
                    c = RGB(90, 90, 96);
                cv_rect(x, y + 3, 11, 14, c);
                if ((int32_t)w == st) {      /* the playhead */
                    cv_rect(x - 1, y + 1, 13, 2, C_CREAM);
                    cv_rect(x - 1, y + 17, 13, 2, C_CREAM);
                }
            }
            if (t == pat.track)
                cv_rect(0, y, 2, 20, b->ink);
        }
        cv_blit(0, 24 + half * 80u);
    }
    ui.seen_step = st;
}
static void draw_seq_foot(void)
{
    char t[48], n[8];
    const sfx_bank_t *b = &BANKS[pat.t[pat.track].bank];
    cv_begin(240, 56, C_FILM);
    t[0] = 'T';
    int_text((int32_t)pat.track + 1, t + 1);
    text_cat(t, "  ");
    text_cat(t, b->snd[pat.t[pat.track].snd].name);
    cv_text(4, 1, &FONT_B, t, C_CREAM);
    cv_text(4, 18, &FONT_T, b->name, b->ink);
    t[0] = 0;
    int_text((int32_t)pat.bpm, n); text_cat(t, n);
    text_cat(t, " BPM  SWING ");
    int_text((int32_t)pat.swing * 5, n); text_cat(t, n);
    text_cat(t, "  VOL ");
    int_text((int32_t)pat.t[pat.track].vol * 5, n); text_cat(t, n);
    cv_text(4, 30, &FONT_T, t, C_MUTE);
    cv_text(4, 42, &FONT_T, seq_run ? "PLAYING   SEQ: back to the keys" : "PLAY: start   SEQ: back to the keys",
            seq_run ? C_GREEN : C_MUTE);
    cv_blit(0, 184);
}

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_FILM);
    ui.redraw = R_ALL;
    ui.seen_snd = -3;
}

void app_frame(void)
{
    uint32_t now = plat_ms();
    input();
    if (ann_on() && ann_where()) {
        char t[80];
        t[0] = 0;
        text_cat(t, "BIG SCREEN SFX. BANK ");
        text_cat(t, BANKS[set.bank].name);
        text_cat(t, ". SPACE ");
        text_cat(t, SPACE_NAME[set.c.space]);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(now);
    if (ui.msg_until && now >= ui.msg_until && ui.msg_shown) {
        ui.msg_shown = 0;
        ui.redraw |= R_HEAD;
    }
    if (now < ui.msg_until)
        ui.msg_shown = 1;
    if (recording != ui.seen_rec || cue_playing != ui.seen_play) {
        ui.seen_rec = recording;
        ui.seen_play = cue_playing;
        ui.redraw |= R_HEAD;
    }
    if (shown_snd != ui.seen_snd) {
        ui.seen_snd = shown_snd;
        ui.redraw |= ui.page == 1u ? R_STAGE : R_STAGE;
    }
    if (ui.page == 0u && now - ui.level_t >= 66u) {   /* the meter, ~15 times a second while it moves */
        uint32_t lv = sfx_level();
        if (lv != ui.seen_level && (lv > 8u || ui.seen_level > 8u)) {
            ui.level_t = now;
            ui.redraw |= R_STAGE;
        }
    }
    if ((held_keys | latched) != ui.seen_keys)
        ui.redraw |= R_KEYS;
    if (ui.redraw & R_HEAD)
        draw_head();
    if (seq_mode && ui.page == 0u) {
        if (sfx_seq_step() != ui.seen_step)
            ui.redraw |= R_STAGE;
        if (ui.redraw & (R_STAGE | R_BANK | R_KEYS))
            draw_seq();
        if (ui.redraw & R_FOOT)
            draw_seq_foot();
    } else if (ui.page == 0u) {
        if (ui.redraw & R_BANK)
            draw_bank();
        if (ui.redraw & R_STAGE)
            draw_stage();
        if (ui.redraw & R_KEYS)
            draw_keys();
        if (ui.redraw & R_FOOT)
            draw_foot();
    } else if (ui.redraw & (R_BANK | R_STAGE | R_FOOT | R_KEYS)) {
        if (ui.page == 1u)
            draw_map();
        else
            draw_help();
    }
    ui.redraw = 0;
}

int app_file_busy(void) { return cue_playing || recording; }
void app_file_changed(uint32_t obj)
{
    if (obj == OBJ_SETTINGS) {
        settings_load();
        sfx_set(&set.c);
    } else if (obj == OBJ_CUE)
        cue_load();
    ui.redraw = R_ALL;
}

int app_expect(const char *what, int *got)
{
    static const char *const N[] = {"bank", "sel", "space", "voices", "rec", "cue", "playing", "latch"};
    int v[8];
    uint32_t i;
    v[0] = set.bank;
    v[1] = set.sel;
    v[2] = set.c.space;
    v[3] = (int)sfx_voices();
    v[4] = recording;
    v[5] = (int)cue.n;
    v[6] = cue_playing;
    v[7] = set.latch;
    for (i = 0; i < 8u; i++) {
        const char *a = N[i], *b = what;
        while (*a && *a == *b)
            a++, b++;
        if (!*a && !*b) {
            *got = v[i];
            return 1;
        }
    }
    return 0;
}
