#include "ship_sfx.h"

#include <math.h>

/* Time in the event lists is in milliseconds. Pitch scales all three
 * main resonances of a moving part together. */
typedef struct {
    int ms;
    float pitch, force;
} hit_t;

static const hit_t CORE[] = {
    {8, .83f, .92f}, {54, 1.68f, .33f}, {202, .62f, 1.16f},
    {260, 1.25f, .32f}, {437, 1.8f, .48f}, {469, 1.28f, .42f}, {0}
};
static const hit_t BAYS[] = {
    {9, 1.4f, .54f}, {46, .74f, .68f}, {621, .82f, .33f},
    {724, .49f, 1.21f}, {788, 1.5f, .52f}, {868, 1.32f, .24f}, {0}
};
static const hit_t GUNS[] = {
    {6, 1.29f, .86f}, {49, 1.9f, .41f}, {92, 1.7f, .36f},
    {127, 1.52f, .38f}, {154, 1.37f, .40f}, {177, 1.3f, .46f},
    {202, .83f, .98f}, {330, .75f, 1.18f}, {362, 1.6f, .69f}, {0}
};
static const hit_t UTILITY[] = {
    {7, 1.82f, .48f}, {518, 1.7f, .49f}, {0}
};

typedef struct {
    float low, band;
} filter_t;

typedef struct {
    float phase, hz, level, decay, sweep;
} resonance_t;

typedef struct {
    sound_t sound;
    uint32_t seed;
    int pos, length, next_bubble, next_mode;
    const hit_t *hit;
    filter_t wind, body, hiss, shell;
    float flutter, rotor, fan, gate, strike;
    resonance_t modes[8];
} voice_t;

static voice_t s_voice;
/* Two short reflections in the same compartment. The first 512 samples
 * overwrite the previous effect before it can enter the mix. */
static float s_room[512];

static float reflect(float sample) {
    int i = s_voice.pos;
    float wall = i >= 293 ? s_room[(i - 293) & 511] : 0;
    float roof = i >= 487 ? s_room[(i - 487) & 511] : 0;
    float wet = .31f * wall - .24f * roof;
    s_room[i & 511] = sample + wet;
    return sample + .88f * wet;
}

static float noise(void) {
    s_voice.seed ^= s_voice.seed << 13;
    s_voice.seed ^= s_voice.seed >> 17;
    s_voice.seed ^= s_voice.seed << 5;
    return (float)(int32_t)s_voice.seed / 2147483648.0f;
}

static float ramp(float t, float start, float end) {
    if (t <= start) return 0;
    if (t >= end) return 1;
    float x = (t - start) / (end - start);
    return x * x * (3 - 2 * x);
}

static float band(filter_t *f, float input, float freq, float damping) {
    f->low += freq * f->band;
    f->band += freq * (input - f->low - damping * f->band);
    return f->band;
}

/* A smooth, slightly grainy rotor, with phase in turns. */
static float rotor(float *phase, float hz) {
    *phase += hz / SHIP_SFX_RATE;
    if (*phase >= 1) *phase -= 1;
    float x = *phase * 2 - 1;
    return 4 * x * (1 - fabsf(x));
}

static void excite(float hz, float level, float ms, float sweep) {
    resonance_t *m = &s_voice.modes[s_voice.next_mode++ % 8];
    *m = (resonance_t){.hz = hz, .level = level, .sweep = sweep,
                       .decay = expf(-1000 / (ms * SHIP_SFX_RATE))};
}

static float resonate(void) {
    float value = 0;
    for (int i = 0; i < 8; ++i) {
        resonance_t *m = &s_voice.modes[i];
        if (m->level < .0001f) continue;
        value += m->level * rotor(&m->phase, m->hz);
        m->hz += m->sweep;
        m->level *= m->decay;
    }
    return value;
}

void ship_sfx_start(sound_t sound, uint32_t seed) {
    static const int ms[SOUND_COUNT] = {
        [SOUND_FLIGHT] = 1550, [SOUND_DRIVE] = 1250, [SOUND_POWER] = 1380,
        [SOUND_CORE] = 730, [SOUND_BAYS] = 1120, [SOUND_GUNS] = 610,
        [SOUND_UTILITY] = 630
    };
    static const hit_t *const hits[SOUND_COUNT] = {
        [SOUND_CORE] = CORE, [SOUND_BAYS] = BAYS, [SOUND_GUNS] = GUNS,
        [SOUND_UTILITY] = UTILITY
    };
    if ((unsigned)sound >= SOUND_COUNT) sound = SOUND_TOUCH;
    s_voice = (voice_t){
        .sound = sound, .seed = seed ? seed : 1,
        .length = ms[sound] * SHIP_SFX_RATE / 1000,
        .hit = hits[sound], .next_bubble = SHIP_SFX_RATE / 25
    };
}

/* The turbine whine follows the slower rotor, with a little slip. */
static float engine(float t, float air, float rumble) {
    bool drive = s_voice.sound == SOUND_DRIVE;
    float speed = drive ? ramp(t, .02f, .78f) : 1 - ramp(t, .18f, 1.32f);
    float hz = drive ? 99 + 128 * speed : 121 + 52 * speed;
    float spin = rotor(&s_voice.rotor, hz + 11 * s_voice.flutter);
    float fan = rotor(&s_voice.fan, hz * 2.07f + 32 * s_voice.flutter);
    float whoosh = band(&s_voice.wind, air, .075f + .27f * speed, .62f);
    float body = .68f * rumble + .10f * spin + .057f * fan;
    if (!drive)
        return ramp(t, 0, .39f) * (1 - ramp(t, .49f, 1.55f)) *
               (.90f + 1.6f * s_voice.flutter) * (body + .40f * whoosh);
    /* Spool up under load, then vent pressure as the clutch disengages. */
    float spool = ramp(t, 0, .22f) * (1 - ramp(t, .72f, .86f));
    float vent = ramp(t, .72f, .79f) * (1 - ramp(t, .8f, 1.25f));
    return spool * (body + .14f * spin * fan + .39f * whoosh) +
           vent * (.4f * whoosh + .6f * rumble);
}

static float coolant(float t, float rumble) {
    /* Overlapping bubbles rise in pitch as the air pockets collapse. */
    if (s_voice.pos >= s_voice.next_bubble && t < 1.12f) {
        float size = .5f + .5f * noise();
        float hz = 275 + 810 * size * size;
        excite(hz, .34f - .17f * size, 29 - 17 * size, hz * .00037f);
        excite(hz * 1.92f, .05f, 9, hz * .0006f);
        s_voice.next_bubble += (int)((.039f + .027f * noise()) * SHIP_SFX_RATE);
    }
    float pump = rotor(&s_voice.rotor, 153 + 24 * s_voice.flutter);
    return ramp(t, 0, .045f) * (1 - ramp(t, .97f, 1.38f)) *
           (.52f * rumble + .052f * pump + resonate());
}

static float mechanical(float t, float air, float rumble) {
    const hit_t *hit = s_voice.hit;
    if (hit->ms && s_voice.pos >= hit->ms * SHIP_SFX_RATE / 1000) {
        float pitch = hit->pitch * (1 + .05f * noise());
        s_voice.strike = hit->force;
        excite(361 * pitch, .42f * hit->force, 13, 0);
        excite(1372 * pitch, .18f * hit->force, 8, 0);
        excite(3119 * pitch, .10f * hit->force, 11, 0);
        ++s_voice.hit;
    }
    float shell = band(&s_voice.shell, air, .246f, .20f);
    float value = resonate() + s_voice.strike * (.51f * air + .81f * shell +
                                                 1.65f * rumble);
    s_voice.strike *= .992f;
    float hiss = band(&s_voice.hiss, air, .71f, .76f);
    if (s_voice.sound == SOUND_BAYS) {
        float slide = ramp(t, .05f, .19f) * (1 - ramp(t, .54f, .73f));
        float wheel = rotor(&s_voice.rotor, 27 + 17 * slide);
        value += slide * ((.14f + .052f * wheel) * hiss + .64f * rumble);
    } else if (s_voice.sound == SOUND_GUNS) {
        value += ramp(t, .012f, .062f) * (1 - ramp(t, .19f, .32f)) *
                 (.19f * hiss + .48f * rumble);
    } else if (s_voice.sound == SOUND_UTILITY) {
        /* Short bursts of band-limited radio static and a closing relay. */
        if (!(s_voice.pos % 113)) s_voice.gate = noise() > -.31f ? .34f : .042f;
        value += ramp(t, .012f, .03f) * (1 - ramp(t, .43f, .51f)) *
                 s_voice.gate * band(&s_voice.wind, air, .43f, .43f);
    } else {
        float motor = rotor(&s_voice.rotor, 31 + 16 * ramp(t, .1f, .38f));
        value += ramp(t, .1f, .16f) * (1 - ramp(t, .25f, .5f)) *
                 (.58f + .47f * motor) * (.17f * shell + .85f * rumble);
    }
    return value;
}

int ship_sfx_render(int16_t *stereo, int frames, bool fade_out) {
    int remaining = s_voice.length - s_voice.pos;
    if (frames > remaining) frames = remaining;
    for (int i = 0; i < frames; ++i, ++s_voice.pos) {
        float t = (float)s_voice.pos / SHIP_SFX_RATE;
        float air = noise();
        float rumble = band(&s_voice.body, air, .064f, .55f);
        s_voice.flutter += .004f * (air - s_voice.flutter);
        float v;
        if (s_voice.sound == SOUND_FLIGHT || s_voice.sound == SOUND_DRIVE)
            v = engine(t, air, rumble);
        else if (s_voice.sound == SOUND_POWER) v = coolant(t, rumble);
        else v = reflect(mechanical(t, air, rumble));
        /* Leave headroom for the tiny speaker, even on overlapping impacts. */
        v = .36f * v / (.61f + fabsf(v));
        int left = s_voice.length - s_voice.pos;
        if (left < 220) v *= (float)(left - 1) / 220;
        if (fade_out) v *= (float)(frames - i - 1) / frames;
        stereo[2 * i] = stereo[2 * i + 1] = (int16_t)(32767 * v);
    }
    return frames;
}
