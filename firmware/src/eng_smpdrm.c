/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Freque Audio Labs (Skiff: SMP-DRM) */
/* SMP-DRM: the SAMPLE engine's player on DRUM's lanes: a drum track (seq.c drum_track) of eight lanes, KICK SNARE CLAP HAT CL
 * HAT OP TOM RIM BELL, each lane one hit of the LOFI KIT (assets/lofi-kit/): the sequence screen's lanes, EDIT's LANE MIXER
 * (a LEVEL and a PAN a lane, the mutes), the closed hat choking the open one, the kick the duck's source: all DRUM's, by
 * drum_engine(). General MIDI notes 35..81 find their lane and the semitones from its pitch as DRUM-X's do (DX_GM): the toms
 * and congas at their pitches on TOM, and so on.
 * KIT A and B are two sets of eight of the 16 hits (SD_KIT: the zone of the lane); EDIT's PITCH, BITS, CUTOFF, HOLD and DRIVE are
 * SAMPLE's (the SP-1200's grit: BITS 40 is 12 bit, HOLD no interpolation). The other half of the pair is SMP-SYN: the SAMPLE
 * engine, a sound a key with its own sequence and EDIT screens (user sets, melodic sets).
 * A voice plays one lane; its SAMPLE state is in s[0..7] (so the lane is the note's, drum_lane(v->note), not s[0] as DRUM's:
 * voice.c voice_lane, from ph[2]). A lane's one sounding voice is the lane's owner: a hit on a lane that rings takes its voice again. */
typedef struct {
    uint8_t owner;               /* the voice playing the lane: index + 1, 0 = none */
    int8_t st;                   /* its semitones from the zone's pitch (the GM map) */
    uint8_t choke;               /* a closed hat has struck: the open hat's voice goes in this block */
    uint8_t rsv;
} sd_lane_t;

/* the zone (the n-th wav of assets/lofi-kit/, in file-name order: tools/make_lofi_kit.py) of each lane */
static const uint8_t SD_KIT[2][DV_NLANE] = {
    {0, 2, 4, 6, 8, 10, 5, 12},          /* A: KICK, SNARE, CLAP, CHAT, OHAT, TOMMID, RIM, COWBELL */
    {1, 3, 4, 7, 14, 9, 13, 15},         /* B: KICK2, SNARE2, CLAP, PHAT, CRASH, TOMLO, SHAKER, CONGA */
};
static const char *const N_SDKIT[] = {"A", "B"};

static sd_lane_t *sd_kit_of(const track_t *t)
{
    return t >= &trk[0] && t < &trk[NPART] ? (sd_lane_t *)eng_part(t) : 0;
}

/* a hit on a lane that rings takes its voice again (voice.c voice_alloc) */
static voice_t *sd_reuse(track_t *t, uint32_t note)
{
    sd_lane_t *K = sd_kit_of(t);
    uint32_t lane = drum_lane(note), owner = K ? K[lane].owner : 0;
    voice_t *v;
    if (!owner || owner > NVOICE)
        return 0;
    v = &t->v[owner - 1u];
    return v->active && drum_lane(v->note) == lane ? v : 0;
}

static void sd_note_on(track_t *t, voice_t *v)
{
    sd_lane_t *K = sd_kit_of(t), *L;
    uint32_t i = (uint32_t)(v - t->v), lane, nz = SMP_SETS[0].nz, kit = (uint32_t)t->p[P_E0] & 1u;
    if (!K || i >= NVOICE)
        return;
    lane = drum_lane(v->note);
    L = &K[lane];
    L->st = DX_GM[dx_gm_ix(v->note)][1];
    v->ph[2] = lane;                                                   /* the lane, for voice.c's lane pan (s[0..7] are the decoder's) */
    L->owner = (uint8_t)(i + 1u);
    L->choke = 0;
    v->s[4] = (int32_t)(SMP_SETS[0].z0 + (nz ? SD_KIT[kit][lane] % nz : 0u));
    v->s[5] = v->env ? clamp(v->s[7] + v->s[5], -32767, 32767) : 0;   /* struck while it still sounds: from where it was */
    v->ph[0] = 0;
    v->ph[1] = 0;
    v->s[0] = 0;
    v->s[1] = 0;
    v->s[2] = v->s[3] = 0;
    v->s[6] = smp_set_missing(0) ? 2 : 0;                              /* 2: no sample data (the sine) */
    v->s[7] = 0;
    v->env_out = v->vel * 258;                                         /* the hit starts at its level */
    v->env = 1 << 24;                                                  /* held at full: a key-off must not end it */
    if (lane == DV_HATC)                                               /* a closed hat chokes the open one */
        K[DV_HATO].choke = 1;
}

/* the voice's amplitude: the hit's, not the ADSR (held at full so a release never ends it). A voice that plays no lane any
 * more, or whose sample has ended, ends here */
static int32_t sd_amp(track_t *t, voice_t *v, int32_t adsr)
{
    const sd_lane_t *K = sd_kit_of(t);
    uint32_t i = (uint32_t)(v - t->v);
    (void)adsr;
    if (!v->active)
        return 0;
    if (!K || i >= NVOICE || K[drum_lane(v->note)].owner != i + 1u || v->s[6] == 1) {
        v->active = v->gate = 0;
        v->stage = 0;
        v->env = 0;
        return 0;
    }
    v->env = 1 << 24;
    return 32767;
}

static void sd_render(track_t *t, voice_t *v, int32_t *out, uint32_t n, const vmod_t *m)
{
    sd_lane_t *K = sd_kit_of(t), *L;
    uint32_t i = (uint32_t)(v - t->v), lane = drum_lane(v->note);
    vmod_t m2, ml, mz;
    int choke = 0;
    if (!K || i >= NVOICE)
        return;
    L = &K[lane];
    if (L->owner != i + 1u)
        return;
    m2 = *m;
    m2.pitch16 = smp_zone((uint32_t)v->s[4])->root16 + L->st * 16;   /* the zone at its own pitch (+ the lane's GM offset); EDIT PITCH is sample_render's */
    m = vmod_level(&m2, &ml, clamp(t->p[P_LN0 + lane], 0, 127));     /* the lane's LEVEL, as DRUM's */
    if (L->choke) {                                                  /* choked: out within this block (a ramp to 0) */
        L->choke = 0;
        choke = 1;
    }
    if (choke || ((drum_mute[(uint32_t)(t - trk) % NTRK] >> lane) & 1u)) {   /* a muted lane rings on unheard, as DRUM's */
        mz = *m;
        mz.amp1 = 0;
        if (!choke)
            mz.amp0 = 0;
        m = &mz;
    }
    sample_render(t, v, out, n, m);
    if (choke)
        v->s[6] = 1;                                                 /* (sd_amp ends the voice) */
}

/* {KIT, PITCH, BITS, -, CUTOFF, HOLD, DRIVE, -}: SAMPLE's */
#define SDP(nm, kit, bits, cut, hold, drv, fx3) \
    {nm, {kit, 0, bits, 0, cut, hold, drv, 0}, {0, 100, 127, 100}, 0, 0, FX(0, 0, 0, fx3), TAG(PT_DRUM)}
static const preset_t SMPDRM_PRESETS[] = {
    SDP("SP KIT", 0, 40, 118, 1, 0, 20),         /* 12 bit, no interpolation: the SP-1200's way */
    SDP("SP KIT B", 1, 40, 118, 1, 0, 20),
    SDP("CLEAN KIT", 0, 0, 127, 0, 0, 20),
    SDP("DUSTY KIT", 0, 70, 96, 1, 24, 25),
    SDP("CRUSH KIT", 0, 100, 80, 1, 40, 25),
    SDP("TAPE KIT", 0, 40, 70, 0, 18, 30),
};

static const engine_t ENG_SMPDRM = {
    .name = "SMP-DRM",
    .page_title = {"KIT", "TONE"},
    .edit = {
        {"KIT", N_SDKIT, 0, 1, 0, F_ENUM, 0},
        {"PITCH", 0, -24, 24, 0, F_SEMI, 0},
        {"BITS", 0, 0, 127, 0, F_INT, 0},
        {"-", 0, 0, 0, 0, F_INT, 0},
        {"CUTOFF", 0, 0, 127, 127, F_INT, 0},
        {"HOLD", N_HOLD, 0, 1, 0, F_ENUM, 0},
        {"DRIVE", 0, 0, 127, 0, F_PCT, 0},
        {"-", 0, 0, 0, 0, F_INT, 0},
    },
    .presets = SMPDRM_PRESETS,
    .npresets = NELEM(SMPDRM_PRESETS),
    .note_on = sd_note_on,
    .render = sd_render,
    .amp = sd_amp,
    .knob = {P_E1, P_E2, P_E4, P_E6},          /* PITCH BITS CUTOFF DRIVE */
    .poly = DV_NLANE,
    .oneshot = 1,
    .keys = drum_keys,
};
