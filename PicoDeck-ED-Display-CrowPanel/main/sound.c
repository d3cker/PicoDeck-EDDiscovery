#include "sound.h"

#include <math.h>
#include <stdatomic.h>
#include <stdint.h>

#include "board.h"
#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "panel_io.h"
#include "settings.h"
#include "teletype.h"
#ifdef SHIP_PANEL
#include "ship_sfx.h"
_Static_assert(TELETYPE_RATE == SHIP_SFX_RATE, "use the I2S sample rate");
#endif

static const char *TAG = "sound";

/* ---- Buzzer ------------------------------------------------------------- */

/*
 * The STC8 generates the tone and only knows "on" and "off", so the effects
 * differ in rhythm. A gate time switches the tone quickly while it is on,
 * which makes it sound rough.
 */
typedef struct {
    uint16_t on_ms;
    uint16_t off_ms;
    uint8_t gate_ms; /* 0: steady tone */
} beep_t;

/* ---- Speaker ------------------------------------------------------------ */

#define SAMPLE_RATE TELETYPE_RATE
#define CHUNK_FRAMES 128
/* Peak level; the NS4168 is loud at full scale. */
#define SPEAKER_LEVEL 0.35f

typedef enum { WAVE_SINE, WAVE_SQUARE, WAVE_SAW } wave_t;

typedef struct {
    uint16_t from_hz; /* 0: silence */
    uint16_t to_hz;
    uint16_t ms;
    wave_t wave;
    bool decay; /* fade out like a bell instead of holding the level */
} note_t;

/* ---- Effects ------------------------------------------------------------ */

#define MAX_STEPS 13

typedef struct {
    const char *name;
    sound_group_t group;
    beep_t beeps[MAX_STEPS]; /* ends at on_ms == 0 */
    note_t notes[MAX_STEPS]; /* ends at ms == 0 */
} effect_t;

static const effect_t EFFECTS[SOUND_COUNT] = {
    [SOUND_LETTER] = {"letter", SOUND_GROUP_LETTERS,
        {{0}}, {{0}}}, /* see teletype_on_...() */
    [SOUND_LINE] = {"line", SOUND_GROUP_LETTERS, {{0}}, {{0}}},
    [SOUND_TOUCH] = {"touch", SOUND_GROUP_TOUCH,
        {{0}}, /* see click_on_buzzer() */
        {{1200, 300, 14, WAVE_SINE, true}}},
#ifdef SHIP_PANEL
    /* With no speaker, use only short mechanical clicks on the STC8. */
    [SOUND_FLIGHT] = {"flight", SOUND_GROUP_FLIGHT,
        {{1, 24}, {1, 17}, {2, 12}, {1, 20}, {1, 34}}},
    [SOUND_DRIVE] = {"drive", SOUND_GROUP_DRIVE,
        {{1, 48}, {1, 32}, {1, 20}, {2, 15}, {2, 9}, {3, 0}}},
    [SOUND_POWER] = {"coolant", SOUND_GROUP_POWER,
        {{2, 35}, {1, 18}, {2, 52}, {1, 12}, {1, 28}, {2, 0}}},
    [SOUND_CORE] = {"core", SOUND_GROUP_CORE,
        {{3, 52}, {1, 58}, {3, 0}}},
    [SOUND_BAYS] = {"bays", SOUND_GROUP_BAYS,
        {{2, 36}, {1, 16}, {1, 23}, {1, 47}, {4, 0}}},
    [SOUND_GUNS] = {"hardpoints", SOUND_GROUP_GUNS,
        {{2, 20}, {1, 17}, {1, 15}, {2, 45}, {4, 0}}},
    [SOUND_UTILITY] = {"utility", SOUND_GROUP_GUNS,
        {{1, 8}, {1, 13}, {1, 6}, {1, 19}, {1, 5}, {1, 0}}},
#else
    /* A burst of data, then "got it" */
    [SOUND_SCAN] = {"scan", SOUND_GROUP_SCAN,
        {{12, 28, 0}, {12, 28, 0}, {12, 14, 0}, {12, 14, 0}, {12, 14, 0},
         {12, 70, 0}, {35, 45, 0}, {110, 0, 0}},
        {{880, 880, 32, WAVE_SQUARE, false}, {1175, 1175, 32, WAVE_SQUARE, false},
         {988, 988, 32, WAVE_SQUARE, false}, {1319, 1319, 32, WAVE_SQUARE, false},
         {880, 880, 32, WAVE_SQUARE, false}, {0, 0, 40, WAVE_SINE, false},
         {440, 1319, 110, WAVE_SAW, false}, {1319, 1319, 70, WAVE_SINE, true},
         {1760, 1760, 260, WAVE_SINE, true}}},
    [SOUND_ROUTE_CLEARED] = {"route cleared", SOUND_GROUP_JUMPS,
        {{90, 40, 3}, {40, 0, 3}},
        {{784, 784, 90, WAVE_SINE, true}, {523, 523, 160, WAVE_SINE, true}}},
    [SOUND_ROUTE] = {"route", SOUND_GROUP_JUMPS,
        {{30, 50, 0}, {90, 0, 0}},
        {{523, 523, 80, WAVE_SINE, true}, {784, 784, 80, WAVE_SINE, true},
         {1047, 1047, 220, WAVE_SINE, true}}},
    /* Charge-up, then a click into the next system. */
    [SOUND_JUMP] = {"jump", SOUND_GROUP_JUMPS,
        {{15, 65, 0}, {15, 45, 0}, {15, 25, 0}, {15, 10, 0}, {130, 0, 0}},
        {{110, 1300, 380, WAVE_SAW, false}, {0, 0, 30, WAVE_SINE, false},
         {1568, 1568, 90, WAVE_SINE, true}, {1047, 1047, 260, WAVE_SINE, true}}},
    [SOUND_ARRIVED] = {"arrived", SOUND_GROUP_JUMPS,
        {{70, 50, 0}, {70, 50, 0}, {70, 50, 0}, {280, 0, 0}},
        {{523, 523, 110, WAVE_SINE, true}, {659, 659, 110, WAVE_SINE, true},
         {784, 784, 110, WAVE_SINE, true}, {1047, 1047, 450, WAVE_SINE, true}}},
    [SOUND_SHIELDS_UP] = {"shields up", SOUND_GROUP_SHIELDS,
        {{120, 20, 4}, {120, 20, 2}, {120, 0, 0}},
        {{180, 1050, 420, WAVE_SINE, false},
         {1319, 1319, 300, WAVE_SINE, true}}},
    [SOUND_LOW_FUEL] = {"low fuel", SOUND_GROUP_LOW_FUEL,
        {{220, 120, 0}, {90, 420, 0}, {220, 120, 0}, {90, 0, 0}},
        {{659, 659, 200, WAVE_SQUARE, true}, {440, 440, 320, WAVE_SQUARE, true},
         {0, 0, 200, WAVE_SINE, false},
         {659, 659, 200, WAVE_SQUARE, true}, {440, 440, 320, WAVE_SQUARE, true}}},
    [SOUND_DANGER] = {"danger", SOUND_GROUP_DANGER,
        {{50, 40, 0}, {50, 40, 0}, {50, 220, 0},
         {50, 40, 0}, {50, 40, 0}, {50, 0, 0}},
        {{988, 988, 60, WAVE_SQUARE, false}, {0, 0, 35, WAVE_SINE, false},
         {988, 988, 60, WAVE_SQUARE, false}, {0, 0, 35, WAVE_SINE, false},
         {988, 988, 60, WAVE_SQUARE, false}, {0, 0, 200, WAVE_SINE, false},
         {988, 988, 60, WAVE_SQUARE, false}, {0, 0, 35, WAVE_SINE, false},
         {988, 988, 60, WAVE_SQUARE, false}, {0, 0, 35, WAVE_SINE, false},
         {988, 988, 60, WAVE_SQUARE, false}}},
    [SOUND_OVERHEAT] = {"overheat", SOUND_GROUP_OVERHEAT,
        {{160, 60, 5}, {160, 60, 0}, {160, 60, 5}, {160, 60, 0},
         {160, 60, 5}, {160, 0, 0}},
        {{932, 932, 170, WAVE_SQUARE, false}, {622, 622, 170, WAVE_SQUARE, false},
         {932, 932, 170, WAVE_SQUARE, false}, {622, 622, 170, WAVE_SQUARE, false},
         {932, 932, 170, WAVE_SQUARE, false}, {622, 622, 170, WAVE_SQUARE, false}}},
    [SOUND_SHIELDS_DOWN] = {"shields down", SOUND_GROUP_SHIELDS,
        {{200, 20, 0}, {200, 20, 2}, {200, 20, 4}, {250, 0, 8}},
        {{1300, 140, 520, WAVE_SAW, false}, {0, 0, 40, WAVE_SINE, false},
         {110, 70, 350, WAVE_SQUARE, true}}},
    [SOUND_INTERDICT] = {"interdict", SOUND_GROUP_INTERDICT,
        {{300, 0, 2}, {150, 60, 0}, {300, 0, 2}, {150, 60, 0},
         {300, 0, 2}, {150, 60, 0}, {450, 0, 0}},
        {{350, 1250, 260, WAVE_SAW, false}, {1250, 350, 260, WAVE_SAW, false},
         {350, 1250, 260, WAVE_SAW, false}, {1250, 350, 260, WAVE_SAW, false},
         {350, 1250, 260, WAVE_SAW, false}, {1250, 350, 260, WAVE_SAW, false},
         {350, 1400, 450, WAVE_SAW, false}}},
#endif
};

static TaskHandle_t s_task;
static atomic_uint s_pending;
static atomic_int s_playing = -1;
static i2s_chan_handle_t s_i2s;
static atomic_int s_click_us = 500;
/* The rattle of letters goes on until none came for this time, which is longer
 * than a frame of the display. */
#define RATTLE_HOLD_MS 55u
static atomic_uint s_letter_ms;

static bool enabled(sound_t sound) {
    return g_settings.sound_on &&
           (g_settings.sound_groups & (1u << EFFECTS[sound].group));
}

/* A more important sound is waiting, or this one was just turned off. */
static bool interrupted(sound_t sound) {
#ifdef SHIP_PANEL
    return atomic_load(&s_pending) != 0 || !enabled(sound);
#else
    return (atomic_load(&s_pending) >> (sound + 1)) != 0 || !enabled(sound);
#endif
}

static unsigned time_ms(void) { return (unsigned)(esp_timer_get_time() / 1000); }

static bool rattling(void) {
    return !interrupted(SOUND_LETTER) &&
           time_ms() - atomic_load(&s_letter_ms) < RATTLE_HOLD_MS;
}

static void buzzer_off(void) {
    /* Must not fail: the buzzer would continue. */
    for (int i = 0; i < 20 && !panel_buzzer_set(false); ++i)
        vTaskDelay(pdMS_TO_TICKS(5));
}

/* A pulse of a few periods is heard as the click of a key, not as a tone. */
static void click_on_buzzer(int us) {
    if (panel_buzzer_set(true)) esp_rom_delay_us(us);
    buzzer_off();
}

/* Uneven clicks, as no two type bars are the same */
static void teletype_on_buzzer(sound_t sound) {
    if (sound == SOUND_LETTER) {
        while (rattling()) {
            click_on_buzzer(400 + (int)(esp_random() % 600u));
            vTaskDelay(pdMS_TO_TICKS(16));
        }
        return;
    }
    for (int i = 0; i < 3 && !interrupted(sound); ++i) {
        click_on_buzzer(400);
        vTaskDelay(pdMS_TO_TICKS(11));
    }
    click_on_buzzer(2500);
}

static void play_on_buzzer(sound_t sound) {
    if (sound < SOUND_TOUCH) {
        teletype_on_buzzer(sound);
        return;
    }
    if (sound == SOUND_TOUCH) {
        click_on_buzzer(atomic_load(&s_click_us));
        return;
    }
    for (const beep_t *beep = EFFECTS[sound].beeps;
         beep < EFFECTS[sound].beeps + MAX_STEPS && beep->on_ms &&
         !interrupted(sound); ++beep) {
        TickType_t wake = xTaskGetTickCount();
        if (!beep->gate_ms) {
            if (!panel_buzzer_set(true)) break;
            vTaskDelayUntil(&wake, pdMS_TO_TICKS(beep->on_ms));
        } else {
            bool on = true;
            for (int ms = 0; ms < beep->on_ms; ms += beep->gate_ms) {
                if (!panel_buzzer_set(on)) break;
                on = !on;
                vTaskDelayUntil(&wake, pdMS_TO_TICKS(beep->gate_ms));
            }
        }
        buzzer_off();
        if (beep->off_ms) vTaskDelayUntil(&wake, pdMS_TO_TICKS(beep->off_ms));
    }
}

static void speaker_open(void) {
    if (s_i2s) return;
    i2s_chan_config_t channel =
        I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.dma_desc_num = 4;
    channel.dma_frame_num = CHUNK_FRAMES;
    channel.auto_clear = true; /* silence between effects */
    ESP_ERROR_CHECK(i2s_new_channel(&channel, &s_i2s, NULL));
    const i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_I2S_BCLK,
            .ws = PIN_I2S_LRCLK,
            .dout = PIN_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_i2s, &config));
#ifdef PANEL_IO_DRIVE_CAPABILITY
    /* BCLK also runs to the USB bridge's auto-download circuit. */
    ESP_ERROR_CHECK(gpio_set_drive_capability(PIN_I2S_BCLK,
                                              PANEL_IO_DRIVE_CAPABILITY));
    ESP_ERROR_CHECK(gpio_set_drive_capability(PIN_I2S_DOUT,
                                              PANEL_IO_DRIVE_CAPABILITY));
#endif
    ESP_ERROR_CHECK(i2s_channel_enable(s_i2s));
#if PANEL_TOUCH_RESISTIVE
    /* Wins against the pen interrupt while the touch panel is measured */
    gpio_set_drive_capability(PIN_I2S_LRCLK, GPIO_DRIVE_CAP_3);
#endif
    panel_amplifier_set(true);
}

static void speaker_close(void) {
    /* Without a buzzer the amplifier is always on. It needs silence as a signal,
     * because it makes noise when its inputs are open. */
    if (!s_i2s || !PANEL_HAS_BUZZER) return;
    panel_amplifier_set(false);
    ESP_ERROR_CHECK(i2s_channel_disable(s_i2s));
    ESP_ERROR_CHECK(i2s_del_channel(s_i2s));
    s_i2s = NULL;
}

static float wave_value(wave_t wave, float phase) {
    float sine = sinf(phase * 6.2831853f);
    switch (wave) {
    /* Softened, so that small speakers do not rattle. */
    case WAVE_SQUARE: return 0.7f * tanhf(4.0f * sine);
    case WAVE_SAW: return 0.6f * (2.0f * phase - 1.0f) + 0.3f * sine;
    default: return sine;
    }
}

static bool speaker_write(const int16_t *samples, int frames) {
    size_t written;
    if (i2s_channel_write(s_i2s, samples, frames * 2 * sizeof(int16_t),
                          &written, 200) == ESP_OK) return true;
    ESP_LOGW(TAG, "Speaker output failed");
    return false;
}

static void teletype_on_speaker(sound_t sound) {
    /* Internal RAM is scarce. */
    static struct {
        float mono[TELETYPE_PART_FRAMES];
        int16_t stereo[TELETYPE_PART_FRAMES * 2];
    } *buffer;
    if (!buffer) buffer = heap_caps_malloc(sizeof(*buffer), MALLOC_CAP_SPIRAM);
    if (!buffer) return;
    bool letters = sound == SOUND_LETTER;
    int frames;
    for (int part = 0; letters ? rattling() : !interrupted(sound); ++part) {
        frames = letters ? teletype_render(TELETYPE_LETTER, 0, buffer->mono)
                         : teletype_render(TELETYPE_LINE, part, buffer->mono);
        if (!frames) return;
        for (int i = 0; i < frames; ++i)
            buffer->stereo[2 * i] = buffer->stereo[2 * i + 1] =
                (int16_t)(32767.0f * buffer->mono[i]);
        if (!speaker_write(buffer->stereo, frames)) return;
    }
}

static void play_on_speaker(sound_t sound) {
    if (sound < SOUND_TOUCH) {
        teletype_on_speaker(sound);
        return;
    }
    static int16_t chunk[CHUNK_FRAMES * 2];
#ifdef SHIP_PANEL
    if (sound > SOUND_TOUCH) {
        ship_sfx_start(sound, esp_random());
        while (true) {
            bool fade = interrupted(sound);
            int n = ship_sfx_render(chunk, CHUNK_FRAMES, fade);
            if (!n || !speaker_write(chunk, n) || fade) break;
        }
        return;
    }
#endif
    const int ramp = SAMPLE_RATE / 250; /* 4 ms, avoids clicks */
    float phase = 0;
    for (const note_t *note = EFFECTS[sound].notes;
         note < EFFECTS[sound].notes + MAX_STEPS && note->ms; ++note) {
        int total = note->ms * SAMPLE_RATE / 1000;
        for (int done = 0; done < total;) {
            if (interrupted(sound)) return;
            int frames = total - done < CHUNK_FRAMES ? total - done
                                                     : CHUNK_FRAMES;
            for (int i = 0; i < frames; ++i, ++done) {
                float progress = (float)done / (float)total;
                float level = note->from_hz ? SPEAKER_LEVEL : 0;
                if (note->decay) level *= expf(-4.0f * progress);
                if (done < ramp) level *= (float)done / ramp;
                if (total - done < ramp) level *= (float)(total - done) / ramp;
                /* Equal steps in pitch rather than in hertz. */
                float hz = note->from_hz == note->to_hz ? note->from_hz
                    : note->from_hz * powf((float)note->to_hz / note->from_hz,
                                           progress);
                phase += hz / SAMPLE_RATE;
                if (phase >= 1.0f) phase -= 1.0f;
                int16_t value =
                    (int16_t)(32767.0f * level * wave_value(note->wave, phase));
                chunk[2 * i] = chunk[2 * i + 1] = value;
            }
            if (!speaker_write(chunk, frames)) return;
        }
    }
}

static void sound_task(void *context) {
    (void)context;
    if (!PANEL_HAS_BUZZER) speaker_open();
    while (true) {
#ifdef SHIP_PANEL
        unsigned pending = atomic_exchange(&s_pending, 0);
#else
        unsigned pending = atomic_load(&s_pending);
#endif
        if (!pending) {
            atomic_store(&s_playing, -1);
            if (!g_settings.sound_on || !g_settings.sound_speaker)
                speaker_close();
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
            continue;
        }
        sound_t sound = (sound_t)(31 - __builtin_clz(pending));
        atomic_store(&s_playing, sound);
#ifndef SHIP_PANEL
        atomic_fetch_and(&s_pending, ~(1u << sound));
#endif
        if (!enabled(sound)) continue;
        bool speaker = g_settings.sound_speaker;
        if (sound > SOUND_TOUCH)
            ESP_LOGI(TAG, "%s on %s", EFFECTS[sound].name,
                     speaker ? "speaker" : "buzzer");
        if (speaker) {
            speaker_open();
            play_on_speaker(sound);
        } else {
            speaker_close();
            play_on_buzzer(sound);
        }
    }
}

void sound_init(void) {
    /* The buzzer keeps its state if only the ESP32 was reset. */
    panel_buzzer_set(false);
    panel_amplifier_set(false);
    xTaskCreatePinnedToCore(sound_task, "sound", 4096, NULL, 6, &s_task, 0);
}

void sound_set_click_us(int us) {
    if (us >= 0 && us <= 20000) atomic_store(&s_click_us, us);
}

void sound_play(sound_t sound) {
#ifdef SHIP_PANEL
    if (!s_task || (unsigned)sound >= SOUND_COUNT) return;
    /* A new section replaces the previous one, even if it is muted. */
    atomic_store(&s_pending, 1u << sound);
#else
    if (!s_task || !enabled(sound)) return;
    /* A late click after another sound would only confuse. */
    if (sound <= SOUND_TOUCH && atomic_load(&s_playing) > SOUND_TOUCH) return;
    if (sound == SOUND_LETTER) atomic_store(&s_letter_ms, time_ms());
    atomic_fetch_or(&s_pending, 1u << sound);
#endif
    xTaskNotifyGive(s_task);
}
