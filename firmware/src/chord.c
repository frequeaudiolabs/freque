/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Chord keys (SCL > CHORD: P_CHRD, P_VOIC): one key, MIDI note or arp input plays a chord. Included by seq.c
 * after kb_map; runs in the audio ISR with the rest of the note input.
 *   CHRD OFF; DIA3 / DIA7: the triad / seventh of the track's scale (ROOT, SCALE) built on the key, every tone
 *        in key (a key outside the scale takes the scale note below it, as QNT SNAP does; CHR builds on the
 *        major scale of ROOT); MAJ MIN DOM7 MAJ7 MIN7 SUS4 POW: that shape on the key, whatever the scale.
 *   VOIC CLOSE (root position); OPEN (the second tone an octave up: 1-5-3); INV1 / INV2 (the lowest tone, then
 *        the next, an octave up); +OCT (the root an octave down added; a seventh drops its fifth). At most
 *        CHORD_MAX notes, notes outside 0..127 left out.
 * The key is mapped first (kb_map: QNT SNAP / WHITE, TRN, the octave), the chord is built on the note it gives.
 * MONO / LEGATO / UNISON parts play the chord's root only; a kit (the DRUM engine, slices: an
 * engine that maps the keys itself) ignores CHRD. Every source keeps the notes it started (kb_chord for a
 * key, mchord for a MIDI note) and its release ends exactly those, so CHRD / VOIC changed while it is held
 * leave nothing hanging. A note several sources hold sounds once and ends with the last of them. */
/* (SEL redesign) the chord keys: with POLY 2..4 one key plays a chord on it (the key is the root); POLY 1 = no chord.
 * CHORD picks the type (the Freque Step Sequencer's tables): POLY 3 the triad of the type, POLY 4 its four-note
 * form, POLY 2 the first two tones of the triad. At most CHORD_MAX notes, notes outside 0..127 left out.
 * The key is mapped first (kb_map: the scale, the octave), the chord is built on the note it gives. A key outside
 * the SCALE (kb_map KB_SILENT) plays nothing. MONO / LEGATO / UNISON parts play the chord's root only; a kit (the
 * DRUM engine, slices: an engine that maps the keys itself) ignores the chords. */
#define CHORD_MAX 4u
#define CHORD_TYPES 10u
#define MCHORD_N 24u                     /* MIDI notes held as chords at once (more: their root alone) */

/* maj min 7th mj7 mn7 6th ss4 dim aug ad9 */
static const int8_t CHORD3[CHORD_TYPES][3] = {
    {0, 4, 7}, {0, 3, 7}, {0, 4, 10}, {0, 4, 11}, {0, 3, 10}, {0, 4, 9}, {0, 5, 7}, {0, 3, 6}, {0, 4, 8}, {0, 4, 14},
};
static const int8_t CHORD4[CHORD_TYPES][4] = {
    {0, 4, 7, 12}, {0, 3, 7, 10}, {0, 4, 10, 14}, {0, 4, 7, 11}, {0, 3, 10, 14},
    {0, 4, 9, 14}, {0, 5, 7, 10}, {0, 3, 6, 9},   {0, 4, 8, 10},  {0, 4, 7, 14},
};
/* POLY (1..4): P_VOIC holds POLY - 1 */
#define POLY_OF(t) ((uint32_t)clamp((t)->p[P_VOIC], 0, 3) + 1u)

static uint8_t kb_chord[KB_N][CHORD_MAX], kb_chn[KB_N];   /* the notes key k started (kb_chn 0: none) */
typedef struct { uint8_t id, ch, src, n, note[CHORD_MAX]; } mchord_t;   /* id: track + 1, 0 = free */
static mchord_t mchord[MCHORD_N];
/* the last chord played per track (the CHORD page shows it): its root, notes, and the shape's tones above the
 * root (bit i = i semitones, 0..11) */
static struct { uint8_t root, n, note[CHORD_MAX]; uint16_t mask; uint8_t gen; } chord_last[NTRK];

/* 1 = the track's keys are a kit: no chords */
static int chord_kit(const track_t *t)
{
    const engine_t *e = ENGINES[eng_idx(t->eng_req)];
    return e->oneshot || (e->keys && e->keys(t, 0) >= 0);
}

/* the chord on note `root` as track t plays it now -> out (ascending), the number of notes (1..CHORD_MAX);
 * *rp its root, *maskp its tones above the root (bit i: i semitones; 0 = no chord). The root alone when POLY is 1,
 * on a kit, or for MONO / LEGATO / UNISON with the ARP off ((2.0.3) the ARP plays a note at a time anyway: its
 * chord whole) */
static uint32_t chord_make(const track_t *t, uint32_t root, uint8_t *out, int32_t *rp, uint16_t *maskp)
{
    uint32_t poly = POLY_OF(t), ty = (uint32_t)clamp(t->p[P_CHRD], 0, (int32_t)CHORD_TYPES - 1), i, m = 0;
    int32_t r = (int32_t)root, x;
    uint16_t mask = 0;
    *rp = r;
    *maskp = 0;
    if (poly < 2u || chord_kit(t)) {
        out[0] = (uint8_t)root;
        return 1;
    }
    for (i = 0; i < poly; i++)
        mask |= (uint16_t)(1u << ((uint32_t)(poly == 4u ? CHORD4[ty][i] : CHORD3[ty][i]) % 12u));
    *maskp = mask;
    if (trk_vmode(t) != V_POLY && !t->p[P_AMODE]) {     /* one voice: the root (the ARP: all of it) */
        out[0] = (uint8_t)clamp(r, 0, 127);
        return 1;
    }
    for (i = 0; i < poly && m < CHORD_MAX; i++) {       /* inside 0..127, each note once */
        x = r + (poly == 4u ? CHORD4[ty][i] : CHORD3[ty][i]);
        if (x < 0 || x > 127 || (m && out[m - 1u] == (uint8_t)x))
            continue;
        out[m++] = (uint8_t)x;
    }
    if (!m) {
        out[0] = (uint8_t)clamp(r, 0, 127);
        return 1;
    }
    return m;
}

/* chord_make for a note played now: a chord is kept in chord_last (the CHORD page shows it) */
static uint32_t chord_build(track_t *t, uint32_t root, uint8_t *out)
{
    int32_t r;
    uint16_t mask;
    uint32_t m = chord_make(t, root, out, &r, &mask), i, k = trk_index(t);
    if (m > 1u) {
        chord_last[k].root = (uint8_t)clamp(r, 0, 127);
        chord_last[k].mask = mask;
        chord_last[k].n = (uint8_t)m;
        for (i = 0; i < CHORD_MAX; i++)
            chord_last[k].note[i] = i < m ? out[i] : 0u;
        chord_last[k].gen++;
    }
    return m;
}

/* a chord's name from its root and tones (bit i: i semitones above the root): "C", "Cm7", "F#m7b5", "Gsus4",
 * "A5" -> b (12 bytes) */
static void chord_name(char *b, uint32_t root, uint32_t mask)
{
    uint32_t mi = (mask >> 3) & 1u, ma = (mask >> 4) & 1u, b5 = (mask >> 6) & 1u, p5 = (mask >> 7) & 1u;
    uint32_t s5 = (mask >> 8) & 1u, d7 = (mask >> 9) & 1u, m7 = (mask >> 10) & 1u, M7 = (mask >> 11) & 1u;
    const char *q, *x = "";
    str_cpy(b, N_NOTE[root % 12u], 12);
    if (mi && !ma && b5 && !p5)
        q = d7 ? "dim7" : m7 ? "m7b5" : "dim";
    else if (ma && !mi && s5 && !p5)
        q = m7 ? "+7" : M7 ? "+M7" : "aug";
    else if (ma && !mi)
        q = m7 ? "7" : M7 ? "maj7" : d7 ? "6" : "";
    else if (mi)
        q = m7 ? "m7" : M7 ? "mM7" : d7 ? "m6" : "m";
    else if ((mask >> 5) & 1u) {                        /* no third: suspended */
        q = m7 ? "7" : "";
        x = "sus4";
    } else if ((mask >> 2) & 1u) {
        q = m7 ? "7" : "";
        x = "sus2";
    } else
        q = "5";
    str_cpy(b + str_len(b), q, 12 - str_len(b));
    str_cpy(b + str_len(b), x, 12 - str_len(b));
}

/* the MIDI note (ch, src) of track id - 1 that plays a chord, 0 = none */
static mchord_t *mchord_of(uint32_t ch, uint32_t src, uint32_t id)
{
    uint32_t i;
    for (i = 0; i < MCHORD_N; i++)
        if (mchord[i].id == id && mchord[i].ch == ch && mchord[i].src == src)
            return &mchord[i];
    return 0;
}

/* a MIDI-held chord of track id - 1 sounds note */
static int mchord_held(uint32_t id, uint32_t note)
{
    uint32_t i, j;
    for (i = 0; i < MCHORD_N; i++)
        if (mchord[i].id == id)
            for (j = 0; j < mchord[i].n; j++)
                if (mchord[i].note[j] == note)
                    return 1;
    return 0;
}

static void mchord_forget(uint32_t track)               /* panic: the track's MIDI chords are gone */
{
    uint32_t i;
    for (i = 0; i < MCHORD_N; i++)
        if (mchord[i].id == track + 1u)
            mchord[i].id = 0;
}
