/* SPDX-License-Identifier: GPL-3.0-only */
/* (Micro) MICROSTEP: a step of a track played as up to 16 parts of its own, each a note (pitch, velocity, length in parts).
 * A step with no division (MIC_DIV 0) plays as ever. Set to N parts (SEQ held, KNOB 1) a step that holds a note starts as
 * one long note over all N, which the micro page (SEQ page 2) edits; the notes of a step play from its first part on,
 * one at a time (seq.c seq_micro). Only the first MIC_STEPS steps of each track have it: the data is a fixed table
 * (6 x 16 x 16 x 3 B) kept with the track, not (yet) with the pattern. Included by seq.c after follow.c */
#define MIC_STEPS 16u
#define MIC_MAX 16u
typedef struct {
    uint8_t note;                /* the pitch */
    uint8_t vel;                 /* 0: no note starts here */
    uint8_t len;                 /* its length in parts, 1.. (to the end of the step at most) */
} mic_t;
typedef struct {                                 /* a track's steps in parts (the working copy; the launch queue's too: launch.c) */
    mic_t d[MIC_STEPS][MIC_MAX];
    uint8_t div[MIC_STEPS];                      /* parts of the step: 0 none (the step as ever), else 1..MIC_MAX */
    uint16_t made;                               /* bit i: step i was empty and the division gave it its note (back to empty at 0 parts) */
} mic_set_t;
static mic_set_t mic[NTRK];
static uint8_t mic_run[NTRK], mic_step[NTRK], mic_next[NTRK];   /* the step playing in parts, the next part to start */
static uint8_t mic_cur;                          /* the part the micro page has selected */
static uint32_t micro_gate;                      /* seq_step: the gate of a part (0: the step's own) */

/* a project loaded or started: no step in parts (phase 1: they are not stored with it) */
static void mic_clear_all(void)
{
    memset(mic, 0, sizeof mic);
    memset(mic_run, 0, sizeof mic_run);
    mic_cur = 0;
}
static uint32_t mic_on(const track_t *t, uint32_t i) { return i < MIC_STEPS && mic[trk_index(t)].div[i] != 0u; }
static uint32_t mic_divs(const track_t *t, uint32_t i) { return i < MIC_STEPS ? mic[trk_index(t)].div[i] : 0u; }

/* the part j's note of step i started here? (a note starts at its part), else -1: the one that covers j, or MIC_MAX */
static uint32_t mic_at(const track_t *t, uint32_t i, uint32_t j)
{
    const mic_t *m = mic[trk_index(t)].d[i % MIC_STEPS];
    uint32_t d = mic_divs(t, i), q;
    if (j < d && m[j].vel)
        return j;
    for (q = 0; q < j && q < d; q++)                 /* one that started before and still sounds */
        if (m[q].vel && q + m[q].len > j)
            return q;
    return MIC_MAX;
}

/* step i of t into n parts (0: none, the step as ever). From none: a note step becomes one long note over all of them;
 * from another number: its notes keep their place and length in proportion (a note landing on one's place is dropped) */
static void mic_set_div(track_t *t, uint32_t i, uint32_t n)
{
    mic_t *m, old[MIC_MAX];
    uint8_t *dv;
    uint32_t d, j, q;
    if (i >= MIC_STEPS)
        return;
    m = mic[trk_index(t)].d[i];
    dv = &mic[trk_index(t)].div[i];
    d = *dv;
    n = n > MIC_MAX ? MIC_MAX : n;
    if (n == d)
        return;
    memcpy(old, m, sizeof old);
    memset(m, 0, sizeof old);
    *dv = (uint8_t)n;
    if (!n) {
        if (mic[trk_index(t)].made >> i & 1u) {      /* the step the division made: empty again */
            step_t *s = &t->step[i];
            s->n = 0;
            s->time = ST_REST;
            s->flags = 0;
            s->vel = 0;
            s->hit = s->acc = 0;
            s->probability = 0;
            s->cond = 0;
        }
        mic[trk_index(t)].made &= (uint16_t)~(1u << i);
        return;
    }
    if (!d) {                                        /* the step's note, long (an empty step gets C4, velocity 96) */
        step_t *s = &t->step[i];
        if (!(s->time == ST_NOTE && s->n)) {
            s->n = 1;
            s->time = ST_NOTE;
            s->flags = 0;
            s->hit = s->acc = 0;
            s->probability = 0;
            s->cond = 0;
            s->note[0] = 60;
            s->vel = 96;
            mic[trk_index(t)].made |= (uint16_t)(1u << i);
        }
        m[0].note = s->note[0];
        m[0].vel = (uint8_t)(s->vel ? s->vel : 96u);
        m[0].len = (uint8_t)n;
        mic_cur = 0;
        return;
    }
    for (j = 0; j < d; j++) {
        if (!old[j].vel)
            continue;
        q = j * n / d;
        if (m[q].vel)
            continue;
        m[q] = old[j];
        m[q].len = (uint8_t)clamp((int32_t)(old[j].len * n / d), 1, (int32_t)(n - q));
    }
    if (mic_cur >= n)
        mic_cur = (uint8_t)(n - 1u);
}

/* the micro page's edits of the selected step i, on the part under mic_cur: a note there is the one starting at it or
 * covering it, an empty part makes a new one (the step's note or C4, 1 part, 96) the first turn */
static mic_t *mic_pick(track_t *t, uint32_t i, uint32_t make)
{
    uint32_t d = mic_divs(t, i), j = mic_cur, q;
    mic_t *m = mic[trk_index(t)].d[i % MIC_STEPS];
    if (!d)
        return 0;
    if (j >= d)
        j = d - 1u;
    q = mic_at(t, i, j);
    if (q < MIC_MAX)
        return &m[q];
    if (!make)
        return 0;
    m[j].note = t->step[i].n ? t->step[i].note[0] : 60u;
    m[j].vel = 96;
    m[j].len = 1;
    return &m[j];
}
static void mic_pitch(track_t *t, uint32_t i, int32_t s)
{
    mic_t *m = mic_pick(t, i, 1);
    if (m)
        m->note = (uint8_t)clamp((int32_t)m->note + s, 0, 127);
}
static void mic_vel(track_t *t, uint32_t i, int32_t s)
{
    mic_t *m = mic_pick(t, i, 1);
    if (!m)
        return;
    s = (int32_t)m->vel + s;
    m->vel = (uint8_t)clamp(s, 0, 127);               /* 0: the note is gone */
}
static void mic_length(track_t *t, uint32_t i, int32_t s)
{
    mic_t *m = mic_pick(t, i, 1);
    uint32_t j, d = mic_divs(t, i);
    if (!m)
        return;
    j = (uint32_t)(m - mic[trk_index(t)].d[i % MIC_STEPS]);
    m->len = (uint8_t)clamp((int32_t)m->len + s, 1, (int32_t)(d - j));
}
static void mic_start(track_t *t, uint32_t i, int32_t s)   /* the note one part later (s > 0) or earlier, into a free place */
{
    mic_t *m = mic_pick(t, i, 0), *a = mic[trk_index(t)].d[i % MIC_STEPS];
    uint32_t j, d = mic_divs(t, i);
    int32_t nj;
    if (!m)
        return;
    j = (uint32_t)(m - a);
    nj = (int32_t)j + (s > 0 ? 1 : -1);
    if (nj < 0 || nj >= (int32_t)d || a[nj].vel)
        return;
    a[nj] = *m;
    a[nj].len = (uint8_t)clamp((int32_t)a[nj].len, 1, (int32_t)d - nj);
    memset(m, 0, sizeof *m);
    mic_cur = (uint8_t)nj;
}

/* ---- (Micro, phase 2) kept with the pattern (bank.c): a pattern's record is BK_REC bytes whose motion area holds up to 64
 * events of 4 bytes, the first r[7] & 127 of them used. The steps in parts go into the end of that area, which the
 * events before do not need: a stream grown down from the record's last byte,
 *   S[0] 'M', S[1] L (the bytes after the header), S[2] the xor of them, then L bytes: for each step in parts, in order,
 *   (step << 4 | parts - 1), (notes | made << 7), and for each note (part << 4 | length - 1), pitch, velocity.
 * A record without it (every one written before: those bytes are 0) has no step in parts. What does not fit beside the
 * events (about 85 notes with none, fewer with the automation's) is left out, the later steps first, and mic_big says so
 * ("MICRO TOO BIG"); the events always keep their place ---- */
#define MIC_TAG 0x4Du
#define MIC_MOT_AT 632u                          /* where the record's events start (bank.c BK_MOT, asserted there) */
static uint8_t mic_big;                          /* a stream left something out: the UI says so once (mic_big_sig) */
static uint32_t mic_big_sig;
static uint32_t mic_room(const uint8_t *r, uint32_t rec)    /* the bytes of the record the events leave free */
{
    return rec - (MIC_MOT_AT + (uint32_t)(r[7] & 127u) * 4u);
}
/* the set m into the stream whose S[0] is *s, room bytes of it free (zeroed first) */
static void mic_put_s(uint8_t *s, uint32_t room, const mic_set_t *m)
{
    uint32_t len = 0, i, j, c, x = 0, h = 2166136261u, cut = 0, z = room < 253u ? room : 253u;
    memset(s - z + 1u, 0, z);
    if (room < 3u)
        return;
    for (i = 0; i < MIC_STEPS; i++) {
        uint32_t d = m->div[i], n = 0, size;
        if (!d)
            continue;
        for (j = 0; j < d; j++)
            n += m->d[i][j].vel != 0u;
        size = 2u + 3u * n;
        if (3u + len + size > room || len + size > 253u) {
            cut = 1;                                 /* (this and every later step: left out) */
            break;
        }
        s[-(int32_t)(3u + len++)] = (uint8_t)(i << 4 | (d - 1u));
        s[-(int32_t)(3u + len++)] = (uint8_t)(n | ((m->made >> i) & 1u) << 7);
        for (j = 0; j < d; j++)
            if (m->d[i][j].vel) {
                s[-(int32_t)(3u + len++)] = (uint8_t)(j << 4 | (m->d[i][j].len - 1u));
                s[-(int32_t)(3u + len++)] = m->d[i][j].note;
                s[-(int32_t)(3u + len++)] = m->d[i][j].vel;
            }
    }
    if (len) {
        for (c = 0; c < len; c++)
            x ^= s[-(int32_t)(3u + c)];
        s[0] = MIC_TAG;
        s[-1] = (uint8_t)len;
        s[-2] = (uint8_t)x;
    }
    if (cut) {                                       /* (say so once for the same data) */
        for (i = 0; i < MIC_STEPS; i++)
            for (j = 0; j < MIC_MAX; j++)
                h = (h ^ m->d[i][j].note ^ (uint32_t)m->d[i][j].vel << 8 ^ (uint32_t)m->d[i][j].len << 16) * 16777619u;
        if (h != mic_big_sig) {
            mic_big_sig = h;
            mic_big = 1;
        }
    }
}
/* stream *src (S[0], room bytes) into the stream *dst (S[0], room bytes, zero) whole, when it holds together and fits */
static void mic_copy_s(uint8_t *dst, uint32_t droom, const uint8_t *src, uint32_t sroom)
{
    uint32_t len, x = 0, c;
    if (sroom < 5u || src[0] != MIC_TAG)
        return;
    len = src[-1];
    if (3u + len > sroom)
        return;
    for (c = 0; c < len; c++)
        x ^= src[-(int32_t)(3u + c)];
    if (x != src[-2])
        return;
    if (3u + len > droom) {
        mic_big = 1;                                 /* (the automation grew over it: left out) */
        return;
    }
    memcpy(dst - 2u - len, src - 2u - len, 3u + len);
}
/* the stream *s (S[0], room bytes) into m (m all 0 when there is none, or one that does not hold together) */
static void mic_get_s(mic_set_t *m, const uint8_t *s, uint32_t room)
{
    uint32_t len, x = 0, c, i, n, at = 0;
    memset(m, 0, sizeof *m);
    if (room < 5u || s[0] != MIC_TAG)
        return;
    len = s[-1];
    if (3u + len > room)
        return;
    for (c = 0; c < len; c++)
        x ^= s[-(int32_t)(3u + c)];
    if (x != s[-2])
        return;
    while (at < len) {
        uint32_t hd, nb, d, st;
        if (at + 2u > len)
            goto bad;
        hd = s[-(int32_t)(3u + at++)];
        nb = s[-(int32_t)(3u + at++)];
        st = hd >> 4;
        d = (hd & 15u) + 1u;
        n = nb & 127u;
        if (n > d || at + 3u * n > len || m->div[st])
            goto bad;
        m->div[st] = (uint8_t)d;
        m->made = (uint16_t)(m->made | (nb >> 7) << st);
        for (i = 0; i < n; i++) {
            uint32_t pj = s[-(int32_t)(3u + at)] >> 4, pl = (s[-(int32_t)(3u + at)] & 15u) + 1u;
            if (pj >= d || pj + pl > d || m->d[st][pj].vel || !s[-(int32_t)(3u + at + 2u)])
                goto bad;
            m->d[st][pj].len = (uint8_t)pl;
            m->d[st][pj].note = s[-(int32_t)(3u + at + 1u)] & 127u;
            m->d[st][pj].vel = s[-(int32_t)(3u + at + 2u)] & 127u;
            at += 3u;
        }
    }
    return;
bad:
    memset(m, 0, sizeof *m);                         /* (not a stream we wrote: no steps in parts) */
}
/* the same on a pattern record (BK_REC bytes, its events in place: the room is what they leave) */
static void mic_put(uint8_t *r, uint32_t rec, const mic_set_t *m) { mic_put_s(r + rec - 1u, mic_room(r, rec), m); }
static void mic_get(mic_set_t *m, const uint8_t *r, uint32_t rec) { mic_get_s(m, r + rec - 1u, mic_room(r, rec)); }
static void mic_copy(uint8_t *dst, const uint8_t *src, uint32_t rec)
{
    mic_copy_s(dst + rec - 1u, mic_room(dst, rec), src + rec - 1u, mic_room(src, rec));
}
/* the launch queue keeps the pattern waiting as its stream alone (MIC_Q bytes: the most a record's has) */
#define MIC_Q 256u
static uint8_t mic_swap_buf[MIC_Q];
