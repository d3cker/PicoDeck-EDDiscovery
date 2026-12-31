#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "fx.h"
#include "gfx.h"
#include "painter.h"
#include "setup_ui.h"
#include "solid.h"

#define TAB_TOP 428
#define CONTENT_TOP 53
#define WHITE_LIGHT RGB565(255, 255, 255)

#define TOUR_STEP_MS 9000u
#define VISIT_MS 8000u
#define VISIT_TOUCH_MS 10000u
#define CALLOUT_MS 3000u
/* The hint takes turns with the signals. */
#define HINT_CYCLE_MS 15000u
#define HINT_MS 5000u
#define ARRIVAL_MS 11000u
#define ARRIVAL_READ_MS 4000u
#define HYPERSPACE_LIMIT_MS 90000u

typedef enum {
    TAB_SYSTEM = 0,
    TAB_BODIES,
    TAB_MATERIALS,
    TAB_FORCES,
    TAB_VALUE,
    TAB_SETUP,
    TAB_COUNT,
} tab_t;

typedef enum { SCENE_PAGES = 0, SCENE_HYPERSPACE, SCENE_ARRIVAL } scene_t;

static const struct {
    const char *tab;
    const char *title;
} NAMES[TAB_COUNT] = {
    {"SYSTEM", "SYSTEM"}, {"BODIES", "BODIES"}, {"MATS", "MATERIALS"},
    {"FORCES", "FORCES"}, {"VALUE", "VALUE"},   {"SETUP", "SETUP"},
};

typedef struct {
    int x, y, width, height;
} area_t;

/* Buttons on the page of a body */
static const area_t BUTTON_PREVIOUS = {372, 380, 130, 42};
static const area_t BUTTON_VIEW = {512, 380, 130, 42};
static const area_t BUTTON_NEXT = {652, 380, 130, 42};
static const area_t BUTTON_TOUR = {668, 62, 116, 40};
static const area_t BUTTON_UP = {722, 60, 66, 178};
static const area_t BUTTON_DOWN = {722, 244, 66, 178};

static const system_info_t *s_info;
static void (*s_play)(ui_sound_t sound);
static bool s_wifi;
static websocket_state_t s_websocket;
static uint32_t s_now;
static uint32_t s_last_touch;

static tab_t s_tab;
static int s_detail = -1; /* body that is shown on top of a tab */
static int s_detail_id;
static bool s_show_materials;
static uint32_t s_detail_since;
static uint32_t s_revealed_at; /* 0 while the globe is being painted */
static const globe_t *s_globe;
static uint32_t s_globe_key;
static bool s_tour;
static uint32_t s_tour_next;
/* A body that was just scanned is shown for a moment. */
static bool s_visit;
static uint32_t s_visit_end;
static int s_first_row;
/* A station or another signal on top of a tab; ends by itself if just found */
static int s_place_shown = -1;
static uint32_t s_place_since;
static bool s_place_visit;
static uint32_t s_place_news;

static scene_t s_scene;
static uint32_t s_scene_since;
static bool s_hyperspace_flag;
static bool s_jump_dismissed;
static char s_system[sizeof(((system_info_t *)0)->name)];
static uint32_t s_system_since;
static bool s_discovery_played;
static bool s_arrival_typed; /* all facts are on the screen */
static uint32_t s_arrival_typed_at;

/* Prepared whenever the scan changes */
static uint32_t s_scan_generation;
static char s_known_system[sizeof(((system_info_t *)0)->name)];
static int s_known_ids[MAX_BODIES]; /* scanned bodies of that system */
static int s_known_count;
static int s_main_star = -1;
static int s_orbit[MAX_BODIES]; /* bodies around the main star, inside first */
static int s_orbit_count;
static int s_best_body[ELEMENT_COUNT];
static float s_best_percent[ELEMENT_COUNT];
static int s_elements[ELEMENT_COUNT];
static int s_element_count;
static int s_first_material; /* on the page MATERIALS */
static int s_by_value[MAX_BODIES];
static int s_value_count;
static int64_t s_value_total, s_value_possible;
static int s_landable, s_scanned;
static int s_moons[MAX_BODIES];
static int s_moon_count;
static struct {
    int16_t host;   /* the planet, also for a moon of a moon; -1 if unknown */
    uint8_t number; /* place around the host */
} s_moon[MAX_BODIES];

/* Positions on the map, for drawing and touching */
static struct {
    int16_t x, y, radius;
    bool front;
} s_place[MAX_BODIES];

/* ---- Helpers ------------------------------------------------------------ */

static bool inside(const area_t *area, int x, int y) {
    return x >= area->x && x < area->x + area->width && y >= area->y &&
           y < area->y + area->height;
}

/* Nothing in these rows belongs to the current strip. */
static bool hidden(int top, int bottom) {
    return bottom <= fx_top() || top >= fx_bottom();
}

static uint32_t since(uint32_t start) { return s_now - start; }

static void button(const area_t *area, const char *label, uint16_t color,
                   bool filled) {
    if (hidden(area->y, area->y + area->height)) return;
    gfx_rect(area->x, area->y, area->width, area->height,
             filled ? color : COLOR_PANEL);
    gfx_outline(area->x, area->y, area->width, area->height, 2, color);
    gfx_text_centered(area->x, area->y + (area->height - 21) / 2, area->width,
                      label, 3, filled ? COLOR_BLACK : color);
}

/* In the largest size that fits; cut off if even size 2 does not. */
static int text_fit(int x, int y, int width, const char *text, int scale,
                    uint16_t color) {
    if (!text || !text[0]) text = "-";
    while (scale > 2 && gfx_text_width(text, scale) > width) --scale;
    gfx_text_clipped(x, y, text, scale, color, x, width, false);
    return gfx_text_width(text, scale);
}

static void label_value(int x, int y, int width, const char *label,
                        const char *value, uint16_t color) {
    if (hidden(y, y + 42)) return;
    gfx_text(x, y, label, 2, COLOR_MUTED);
    text_fit(x, y + 18, width, value, 3, color);
}

/* One line in size 2 that moves to and fro if it is too long. */
static void value_scroll(int x, int y, int width, const char *text,
                         uint16_t color) {
    int overflow = gfx_text_width(text, 2) - width;
    int offset = 0;
    if (overflow > 0) {
        /* Waits a second at both ends */
        int phase = (int)(s_now / 20u % (unsigned)(2 * overflow + 100));
        offset = phase < 50 ? 0 : phase < 50 + overflow ? phase - 50
                 : phase < 100 + overflow ? overflow
                                          : 2 * overflow + 100 - phase;
    }
    gfx_text_clipped(x - offset, y, text, 2, color, x, width, false);
}

static int pill(int x, int y, const char *text, uint16_t color) {
    int width = gfx_text_width(text, 2) + 16;
    gfx_rect(x, y, width, 24, color);
    gfx_text(x + 8, y + 5, text, 2, COLOR_BLACK);
    return x + width + 8;
}

static void format_credits(char *text, size_t size, int64_t credits) {
    if (credits >= 10000000)
        snprintf(text, size, "%.1fM", credits / 1e6);
    else if (credits >= 1000000)
        snprintf(text, size, "%.2fM", credits / 1e6);
    else if (credits >= 10000)
        snprintf(text, size, "%.0fK", credits / 1e3);
    else
        snprintf(text, size, "%d", (int)credits);
}

static void format_distance(char *text, size_t size, float ls) {
    if (ls >= 3155760.0f)
        snprintf(text, size, "%.2f LY", ls / 31557600.0f);
    else if (ls >= 100000)
        snprintf(text, size, "%.0fK LS", ls / 1000);
    else
        snprintf(text, size, ls < 100 ? "%.1f LS" : "%.0f LS", ls);
}

static void format_days(char *text, size_t size, float days) {
    if (days <= 0) snprintf(text, size, "-");
    else if (days < 2) snprintf(text, size, "%.1f HOURS", days * 24);
    else if (days < 1000) snprintf(text, size, "%.1f DAYS", days);
    else snprintf(text, size, "%.1f YEARS", days / 365.25f);
}

/* ---- Prepared lists ----------------------------------------------------- */

static int by_distance(const void *a, const void *b) {
    float x = s_info->bodies[*(const int *)a].distance_ls;
    float y = s_info->bodies[*(const int *)b].distance_ls;
    return (x > y) - (x < y);
}

static int by_value(const void *a, const void *b) {
    const body_t *x = &s_info->bodies[*(const int *)a];
    const body_t *y = &s_info->bodies[*(const int *)b];
    int vx = x->value > x->value_mapped ? x->value : x->value_mapped;
    int vy = y->value > y->value_mapped ? y->value : y->value_mapped;
    return (vy > vx) - (vy < vx);
}

static int by_rarity(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    if (g_elements[x].grade != g_elements[y].grade)
        return g_elements[y].grade - g_elements[x].grade;
    return (s_best_percent[y] > s_best_percent[x]) -
           (s_best_percent[y] < s_best_percent[x]);
}

static void open_body(int index) {
    if (index < 0 || index >= s_info->body_count) return;
    s_detail = index;
    s_detail_id = s_info->bodies[index].id;
    s_detail_since = s_now;
    s_visit = false;
    s_place_shown = -1;
}

static void open_place(int index) {
    if (index < 0 || index >= s_info->place_count) return;
    s_place_shown = index;
    s_place_since = s_now;
    s_place_visit = false;
    s_detail = -1;
    s_visit = false;
}

/* The pilot looks at the map, or did not touch the panel for a while. */
static bool free_for_visit(void) {
    if (s_scene != SCENE_PAGES || s_info->jumping || s_tab != TAB_SYSTEM ||
        s_tour) return false;
    bool opened = (s_detail >= 0 && !s_visit) ||
                  (s_place_shown >= 0 && !s_place_visit);
    return !opened || since(s_last_touch) >= VISIT_TOUCH_MS;
}

/* Returns the body that was scanned since the last call. -1 if there is none, or
 * if there are several: a nav beacon reports the whole system at once. Either way
 * there is a sound for what is new. */
static int newly_scanned(void) {
    if (!s_info->scan_answers) return -1;
    /* What was known before the arrival is not new. */
    bool first = strcmp(s_known_system, s_info->name) != 0;
    if (first) {
        strcpy(s_known_system, s_info->name);
        s_known_count = 0;
    }
    int found = -1, count = 0;
    for (int i = 0; i < s_info->body_count; ++i) {
        const body_t *body = &s_info->bodies[i];
        if (body->kind == BODY_UNKNOWN || body->class_only || body->id < 0)
            continue;
        int k = 0;
        while (k < s_known_count && s_known_ids[k] != body->id) ++k;
        if (k < s_known_count) continue;
        if (s_known_count < MAX_BODIES) s_known_ids[s_known_count++] = body->id;
        /* The game scans the main star by itself on arrival. */
        if (i == s_main_star) continue;
        found = i;
        ++count;
    }
    if (first || !count) return -1;
    s_play(UI_SOUND_SCAN);
    return count == 1 ? found : -1;
}

static void visit_new_place(void) {
    if (s_place_news == s_info->place_news) return;
    s_place_news = s_info->place_news;
    s_play(UI_SOUND_SCAN);
    if (!free_for_visit()) return;
    open_place(s_info->new_place);
    s_place_visit = true;
}

/* Shows it for a moment, unless the pilot is busy with something else. */
static void visit_new_body(void) {
    int index = newly_scanned();
    if (index < 0 || !free_for_visit()) return;
    open_body(index);
    s_show_materials = false;
    s_visit = true;
    s_visit_end = s_now + VISIT_MS;
}

static void scan_changed(void) {
    s_main_star = -1;
    s_orbit_count = s_element_count = s_value_count = 0;
    s_landable = s_scanned = 0;
    s_value_total = s_value_possible = 0;
    for (int i = 0; i < ELEMENT_COUNT; ++i) {
        s_best_body[i] = -1;
        s_best_percent[i] = 0;
    }
    const body_t *star = system_info_main_star(s_info);
    if (star) s_main_star = (int)(star - s_info->bodies);
    for (int i = 0; i < s_info->body_count; ++i) {
        const body_t *body = &s_info->bodies[i];
        if (body->kind != BODY_UNKNOWN && !body->class_only) ++s_scanned;
        if (body->landable) ++s_landable;
        if (!body->moon && i != s_main_star) s_orbit[s_orbit_count++] = i;
        if (body->value > 0) s_by_value[s_value_count++] = i;
        s_value_total += body->value;
        s_value_possible += !body->mapped && body->value_mapped > body->value
                                ? body->value_mapped : body->value;
        for (int m = 0; m < body->material_count; ++m) {
            int element = body->materials[m].element;
            if (body->materials[m].percent <= s_best_percent[element]) continue;
            s_best_percent[element] = body->materials[m].percent;
            s_best_body[element] = i;
        }
    }
    for (int i = 0; i < ELEMENT_COUNT; ++i)
        if (s_best_body[i] >= 0) s_elements[s_element_count++] = i;
    qsort(s_orbit, (size_t)s_orbit_count, sizeof(int), by_distance);
    qsort(s_by_value, (size_t)s_value_count, sizeof(int), by_value);
    qsort(s_elements, (size_t)s_element_count, sizeof(int), by_rarity);

    s_moon_count = 0;
    for (int i = 0; i < s_info->body_count; ++i) {
        if (!s_info->bodies[i].moon) continue;
        int host = i;
        for (int depth = 0; depth < 4 && host >= 0 &&
                            s_info->bodies[host].moon; ++depth)
            host = system_info_find_body(s_info, s_info->bodies[host].parent_id);
        if (host >= 0 && s_info->bodies[host].moon) host = -1;
        s_moon[i].host = (int16_t)host;
        s_moon[i].number = 0;
        for (int k = 0; k < s_moon_count; ++k)
            if (s_moon[s_moons[k]].host == host) ++s_moon[i].number;
        s_moons[s_moon_count++] = i;
    }

    if (s_detail >= 0) s_detail = system_info_find_body(s_info, s_detail_id);
    visit_new_body();
}

/* ---- Globe -------------------------------------------------------------- */

static bool compact_star(const body_t *body) {
    return body->kind == BODY_STAR &&
           (body->star_class[0] == 'N' || body->star_class[0] == 'D');
}

static int globe_radius(const body_t *body, int radius) {
    if (compact_star(body)) return radius * 2 / 5;
    if (body->look.ring_outer > 1) {
        int limit = (int)(radius * 1.38f / body->look.ring_outer);
        return limit < radius ? limit : radius;
    }
    return body->kind == BODY_STAR ? radius * 4 / 5 : radius;
}

/* Asks for the globe and starts the scan effect once it is there. */
static void want_globe(const body_t *body, int radius) {
    globe_style_t style = body->look;
    style.radius = globe_radius(body, radius);
    uint32_t key = fx_hash(style.seed + (uint32_t)style.radius * 977u +
                           (uint32_t)style.kind * 31u + style.haze +
                           (style.lava ? 5000u : 0)) | 1u;
    if (key != s_globe_key) {
        s_globe_key = key;
        s_revealed_at = 0;
        painter_request(key, &style);
    }
    s_globe = painter_get(key);
    if (s_globe && !s_revealed_at) s_revealed_at = s_now | 1u;
}

static void wire_globe(int cx, int cy, int radius) {
    if (hidden(cy - radius, cy + radius + 1)) return;
    int turn = (int)(s_now / 6u);
    fx_ellipse(cx, cy, radius, radius, COLOR_ACCENT, 26, 1);
    for (int i = 0; i < 4; ++i) {
        int width = radius * abs(fx_cos(turn + i * 128)) / 1024;
        fx_ellipse(cx, cy, width, radius, COLOR_ACCENT, 12, 1);
    }
    for (int i = 1; i < 4; ++i) {
        int height = radius * fx_cos(i * 64) / 1024;
        int width = radius * fx_sin(i * 64) / 1024;
        fx_line(cx - width, cy - height, cx + width, cy - height, COLOR_ACCENT, 12);
        fx_line(cx - width, cy + height, cx + width, cy + height, COLOR_ACCENT, 12);
    }
    fx_line(cx - radius, cy, cx + radius, cy, COLOR_ACCENT, 12);
}

static void draw_jets(int cx, int cy, int length) {
    int angle = 256 + fx_sin((int)(s_now / 2u)) * 60 / 1024;
    for (int i = -3; i <= 3; ++i) {
        int dx = length * fx_cos(angle + i * 3) / 1024;
        int dy = length * fx_sin(angle + i * 3) / 1024;
        unsigned light = (unsigned)(20 - abs(i) * 5);
        fx_line(cx, cy, cx + dx, cy + dy, RGB565(150, 200, 255), light);
        fx_line(cx, cy, cx - dx, cy - dy, RGB565(150, 200, 255), light);
    }
}

static void draw_globe(const body_t *body, int cx, int cy, int radius) {
    radius = globe_radius(body, radius);
    if (!s_globe) {
        wire_globe(cx, cy, radius);
        if (!hidden(cy - 8, cy + 8))
            gfx_text_centered(cx - radius, cy - 7, 2 * radius, "SCANNING", 2,
                              COLOR_ACCENT);
        return;
    }
    int reveal = (int)(since(s_revealed_at) * 256u / 900u);
    if (reveal > 256) reveal = 256;
    if (body->look.kind == GLOBE_STAR) {
        if (body->star_class[0] == 'N') draw_jets(cx, cy, 170);
        fx_corona(cx & ~1, cy & ~1, radius < 60 ? 60 : radius, body->color,
                  s_now, (unsigned)reveal / 8u);
        reveal = 256;
    }
    /* One turn takes half a minute, whatever the day is like. */
    globe_draw(s_globe, cx, cy, (int)(s_now / 28u), reveal, COLOR_ACCENT);
}

/* ---- Header and tabs ---------------------------------------------------- */

static void header(const char *title) {
    if (!hidden(0, CONTENT_TOP)) {
        const char *status = "RECONNECT";
        uint16_t color = COLOR_ACCENT;
        if (!s_wifi) {
            status = "WI-FI OFF";
            color = COLOR_BAD;
        } else if (s_websocket == WS_OPEN) {
            status = "ONLINE";
            color = COLOR_GOOD;
        }
        gfx_rect(0, 0, LCD_WIDTH, 50, COLOR_PANEL);
        gfx_text(16, 15, "ED INFO", 3, COLOR_ACCENT);
        gfx_text_centered(0, 15, LCD_WIDTH, title, 3, COLOR_WHITE);
        gfx_text(LCD_WIDTH - 16 - gfx_text_width(status, 3), 15, status, 3,
                 color);
        gfx_rect(0, 50, LCD_WIDTH, 3, COLOR_ACCENT);
    }
    if (hidden(TAB_TOP, LCD_HEIGHT)) return;
    int width = LCD_WIDTH / TAB_COUNT;
    for (int i = 0; i < TAB_COUNT; ++i) {
        bool active = i == (int)s_tab;
        gfx_rect(i * width + 2, TAB_TOP, width - 4, LCD_HEIGHT - TAB_TOP,
                 active ? COLOR_ACCENT : COLOR_PANEL);
        gfx_text_centered(i * width, TAB_TOP + 16, width, NAMES[i].tab, 3,
                          active ? COLOR_BLACK : COLOR_ACCENT);
    }
}

static void waiting(const char *text, const char *hint) {
    int cx = LCD_WIDTH / 2, cy = 220;
    int angle = (int)(s_now / 4u);
    for (int i = 1; i <= 3; ++i)
        fx_ellipse(cx, cy, i * 36, i * 36, COLOR_ACCENT, 12, i);
    for (int i = 0; i < 40; ++i)
        fx_line(cx, cy, cx + 108 * fx_cos(angle - i * 3) / 1024,
                cy + 108 * fx_sin(angle - i * 3) / 1024, COLOR_ACCENT,
                (unsigned)(20 - i / 2));
    gfx_text_centered(0, 350, LCD_WIDTH, text, 3, COLOR_WHITE);
    gfx_text_centered(0, 384, LCD_WIDTH, hint, 2, COLOR_MUTED);
}

/* ---- SYSTEM ------------------------------------------------------------- */

#define MAP_X 400
#define MAP_Y 240

static bool is_giant(const body_t *body) {
    return body->look.kind >= GLOBE_GAS_1 && body->look.kind <= GLOBE_WATER_GIANT;
}

static int orbit_width(int index) {
    int count = s_orbit_count < 4 ? 4 : s_orbit_count;
    /* Leaves room for the circle of bodies that are not scanned */
    int room = system_info_missing(s_info) ? 262 : 292;
    return 84 + (index + 1) * room / count;
}

static int orbit_height(int width) { return width * 29 / 100; }

static void place_bodies(void) {
    for (int k = 0; k < s_orbit_count; ++k) {
        int i = s_orbit[k];
        const body_t *body = &s_info->bodies[i];
        /* Outer ones are slower, as in reality; the start is random. */
        int angle = (int)(body->look.seed & 1023u) + k * 377 +
                    (int)(s_now / (30u + 14u * (unsigned)k));
        int width = orbit_width(k);
        s_place[i].x = (int16_t)(MAP_X + width * fx_cos(angle) / 1024);
        s_place[i].y =
            (int16_t)(MAP_Y + orbit_height(width) * fx_sin(angle) / 1024);
        s_place[i].front = fx_sin(angle) > 0;
        s_place[i].radius = body->kind == BODY_STAR ? 11
                            : is_giant(body) ? 11
                            : body->radius_km > 5000 ? 8 : 6;
        if (s_orbit_count > 14) s_place[i].radius -= 2;
    }
    if (s_main_star >= 0) {
        s_place[s_main_star].x = MAP_X;
        s_place[s_main_star].y = MAP_Y;
        s_place[s_main_star].radius = 30;
        s_place[s_main_star].front = false;
    }
    for (int k = 0; k < s_moon_count; ++k) {
        int i = s_moons[k], host = s_moon[i].host;
        if (host < 0) {
            s_place[i].radius = 0;
            continue;
        }
        int number = s_moon[i].number;
        int distance = s_place[host].radius + 7 + (number % 4) * 4;
        int angle = (int)(s_info->bodies[i].look.seed & 1023u) +
                    (int)(s_now / (7u + 3u * (unsigned)(number % 12)));
        s_place[i].x = (int16_t)(s_place[host].x + distance * fx_cos(angle) / 1024);
        s_place[i].y =
            (int16_t)(s_place[host].y + distance * fx_sin(angle) * 45 / 102400);
        s_place[i].front = s_place[host].front;
        s_place[i].radius = 2;
    }
}

static void draw_map_body(int i) {
    int x = s_place[i].x, y = s_place[i].y, radius = s_place[i].radius;
    if (!radius || hidden(y - radius * 3, y + radius * 3)) return;
    const body_t *body = &s_info->bodies[i];
    if (body->kind == BODY_STAR) {
        fx_glow(x, y, radius * 5 / 2, body->color, 24);
        fx_ball(x, y, radius * 3 / 5, body->color, true);
        return;
    }
    fx_ball(x, y, radius, body->color, false);
    if (body->look.ring_outer > 0)
        fx_ellipse(x, y, radius * 2, radius * 2 / 3, body->color, 24, 1);
}

static void draw_callout(int i) {
    const body_t *body = &s_info->bodies[i];
    int x = s_place[i].x, y = s_place[i].y;
    int phase = (int)(s_now % CALLOUT_MS);
    int size = 16 + (phase < 300 ? (300 - phase) / 10 : 0);
    /* Corners around the body */
    if (!hidden(y - size, y + size + 1)) {
        for (int sx = -1; sx <= 1; sx += 2)
            for (int sy = -1; sy <= 1; sy += 2) {
                fx_line(x + sx * size, y + sy * size, x + sx * (size - 7),
                        y + sy * size, COLOR_DETAIL, 32);
                fx_line(x + sx * size, y + sy * size, x + sx * size,
                        y + sy * (size - 7), COLOR_DETAIL, 32);
            }
    }
    if (phase < 250) return;
    int name = gfx_text_width(body->name, 2), type = gfx_text_width(body->type, 2);
    int width = (name > type ? name : type) + 12;
    /* Outwards, so that the text does not cover the star */
    int left = x < MAP_X ? x - 26 - width : x + 26;
    int top = y - 21;
    if (left < 6 || left + width > LCD_WIDTH - 6) {
        left = left < 6 ? 6 : LCD_WIDTH - 6 - width;
        top = y < MAP_Y ? y - 64 : y + 22;
        /* Not on the texts above and below the map */
        if (top < (left < 220 ? 154 : 118)) top = y + 22;
        else if (top + 42 > 352) top = y - 64;
    }
    if (hidden(top, top + 42)) return;
    fx_shade(left, top, width, 42, 26);
    gfx_rect(left, top, 2, 42, COLOR_DETAIL);
    gfx_text(left + 8, top + 3, body->name, 2, COLOR_WHITE);
    gfx_text(left + 8, top + 23, body->type, 2, COLOR_DETAIL);
}

/* Bodies that were only counted. Nobody knows where they are, so they share a
 * dotted circle outside of all orbits and light up as the beam passes. */
static void draw_contacts(void) {
    int count = system_info_missing(s_info);
    if (!count) return;
    if (count > 40) count = 40;
    const int width = 384, height = 108;
    if (hidden(MAP_Y - height - 8, MAP_Y + height + 9)) return;
    int beam = (int)(s_now / 5u) & 1023;
    for (int i = 0; i < 64; ++i)
        fx_ball(MAP_X + width * fx_cos(i * 16) / 1024,
                MAP_Y + height * fx_sin(i * 16) / 1024, 1,
                fx_mix(COLOR_BLACK, COLOR_ACCENT, 12), true);
    for (int i = 0; i < 24; ++i)
        fx_line(MAP_X, MAP_Y, MAP_X + width * fx_cos(beam - i * 3) / 1024,
                MAP_Y + height * fx_sin(beam - i * 3) / 1024, COLOR_ACCENT,
                (unsigned)(8 - i / 3));
    for (int i = 0; i < count; ++i) {
        int angle = 100 + i * 1024 / count;
        int behind = (beam - angle) & 1023;
        unsigned light = behind < 640 ? 32u - (unsigned)behind / 32u : 12u;
        int x = MAP_X + width * fx_cos(angle) / 1024;
        int y = MAP_Y + height * fx_sin(angle) / 1024;
        gfx_text(x - 5, y - 7, "?", 2, fx_mix(COLOR_BLACK, COLOR_DETAIL, light));
    }
}

static const struct {
    const char *name;
    const char *many; /* these are only counted on the map */
} PLACE_KINDS[PLACE_KIND_COUNT] = {
    [PLACE_STATION] = {"STATION", NULL},
    [PLACE_OTHER] = {"STATION OR INSTALLATION", NULL},
    [PLACE_MEGASHIP] = {"MEGASHIP", NULL},
    [PLACE_BEACON] = {"BEACON", NULL},
    [PLACE_CARRIER] = {"CARRIER", "CARRIERS"},
    [PLACE_MINING] = {"MINING SITE", "MINING SITES"},
    [PLACE_CONFLICT] = {"CONFLICT ZONE", "CONFLICT ZONES"},
};

/* The most important ones first; -1 after the last one. */
static int place_in_order(int number) {
    for (int kind = 0; kind < PLACE_KIND_COUNT; ++kind)
        for (int i = 0; i < s_info->place_count; ++i)
            if ((int)s_info->places[i].kind == kind && number-- == 0) return i;
    return -1;
}

/* "EDEN CITY, NAV BEACON, 4 CARRIERS" */
static void list_places(char *text, size_t capacity) {
    size_t length = 0;
    int counts[PLACE_KIND_COUNT] = {0};
    text[0] = 0;
    for (int n = 0, i; (i = place_in_order(n)) >= 0; ++n) {
        const place_t *place = &s_info->places[i];
        counts[place->kind] += place->count;
        if (PLACE_KINDS[place->kind].many || length + 60 > capacity) continue;
        length += (size_t)snprintf(text + length, capacity - length, "%s%s",
                                   length ? ", " : "", place->name);
    }
    for (int kind = 0; kind < PLACE_KIND_COUNT; ++kind) {
        if (!PLACE_KINDS[kind].many || !counts[kind] || length + 60 > capacity)
            continue;
        length += (size_t)snprintf(text + length, capacity - length, "%s%d %s",
                                   length ? ", " : "", counts[kind],
                                   counts[kind] == 1 ? PLACE_KINDS[kind].name
                                                     : PLACE_KINDS[kind].many);
    }
    if (!length)
        snprintf(text, capacity, "%d FOUND, EDDISCOVERY DOES NOT NAME THEM",
                 s_info->signal_count);
}

/* Bodies without data. The class of the main star is enough for the map. */
static int unscanned(void) {
    int total = s_info->expected_bodies > s_info->body_count
                    ? s_info->expected_bodies : s_info->body_count;
    bool class_only = s_main_star >= 0 && s_info->bodies[s_main_star].class_only;
    int count = total - s_scanned - (class_only ? 1 : 0);
    return count > 0 ? count : 0;
}

/* What the pilot can do to get the missing data; NULL if nothing is missing. */
static const char *scan_hint(void) {
    if (!s_info->expected_bodies)
        return s_scanned > 1 ? NULL : "HONK TO COUNT THE BODIES";
    if (!unscanned()) return NULL;
    beacon_t beacon = system_info_nav_beacon(s_info);
    /* The game does not report bodies again that it knew before. */
    if (s_info->all_found)
        return beacon == BEACON_PRESENT
                   ? "THE GAME KNOWS THEM, SCAN THE NAV BEACON FOR THEIR DATA"
               : beacon == BEACON_UNKNOWN
                   ? "THE GAME KNOWS THEM, LOOK FOR A NAV BEACON TO GET THE DATA"
                   : "THE GAME KNOWS THEM, BUT DID NOT REPORT THEIR DATA";
    return beacon == BEACON_PRESENT
               ? "SCAN THEM WITH THE FSS SCANNER OR THE NAV BEACON"
               : "SCAN THEM WITH THE FSS SCANNER";
}

static void draw_system(void) {
    fx_starfield(s_now, TAB_TOP);
    draw_contacts();
    /* More lines than this would only be a gray area. */
    int lines = s_orbit_count > 30 ? 0 : s_orbit_count;
    for (int k = 0; k < lines; ++k) {
        int width = orbit_width(k);
        fx_ellipse(MAP_X, MAP_Y, width, orbit_height(width), COLOR_ACCENT,
                   s_orbit_count > 14 ? 7 : 11, 1);
    }
    for (int k = 0; k < s_orbit_count; ++k)
        if (!s_place[s_orbit[k]].front) draw_map_body(s_orbit[k]);
    for (int k = 0; k < s_moon_count; ++k)
        if (!s_place[s_moons[k]].front) draw_map_body(s_moons[k]);
    if (s_main_star >= 0) {
        const body_t *star = &s_info->bodies[s_main_star];
        int pulse = fx_sin((int)(s_now / 5u)) * 5 / 1024;
        fx_glow(MAP_X, MAP_Y, 74 + pulse, star->color, 28);
        if (star->look.kind == GLOBE_BLACK_HOLE) {
            fx_ellipse(MAP_X, MAP_Y, 44, 14, star->color, 32, 1);
            fx_ball(MAP_X, MAP_Y, 16, RGB565(8, 8, 8), false);
        } else {
            fx_ball(MAP_X, MAP_Y, compact_star(star) ? 10 : 22, star->color, true);
        }
    }
    for (int k = 0; k < s_moon_count; ++k)
        if (s_place[s_moons[k]].front) draw_map_body(s_moons[k]);
    for (int k = 0; k < s_orbit_count; ++k)
        if (s_place[s_orbit[k]].front) draw_map_body(s_orbit[k]);
    if (s_orbit_count)
        draw_callout(s_orbit[(s_now / CALLOUT_MS) % (unsigned)s_orbit_count]);

    /* Name and summary */
    if (!hidden(56, 152)) {
        text_fit(16, 62, 630, s_info->name, 5, COLOR_WHITE);
        char line[96];
        const body_t *star = s_main_star >= 0 ? &s_info->bodies[s_main_star] : NULL;
        int known = s_info->body_count;
        int total = s_info->expected_bodies > known ? s_info->expected_bodies : known;
        if (star && !s_scanned && s_info->expected_bodies)
            snprintf(line, sizeof(line), "CLASS %s STAR  %d BODIES FOUND  NONE SCANNED",
                     star->star_class, total);
        else if (star && !s_scanned)
            snprintf(line, sizeof(line), "CLASS %s STAR  NOTHING SCANNED YET",
                     star->star_class);
        else if (star)
            snprintf(line, sizeof(line), "CLASS %s STAR  %d OF %d BODIES  %d LANDABLE",
                     star->star_class, s_scanned, total, s_landable);
        else
            snprintf(line, sizeof(line), s_info->expected_bodies
                                             ? "%d BODIES FOUND  NONE SCANNED"
                                             : "NO SCAN DATA YET", total);
        gfx_text(16, 104, line, 2, COLOR_DETAIL);
        button(&BUTTON_TOUR, "TOUR", s_info->body_count ? COLOR_ACCENT : COLOR_MUTED,
               false);
        if (star && star->undiscovered && (s_now / 500u) % 4u)
            pill(16, 126, "FIRST DISCOVERY", COLOR_GOOD);
    }
    if (hidden(352, TAB_TOP)) return;
    fx_shade(0, 352, LCD_WIDTH, TAB_TOP - 352, 20);
    const char *hint = scan_hint();
    bool signals = s_info->place_count || s_info->signal_count;
    if (hidden(356, 376)) {
        /* Not in this strip */
    } else if (hint && (!signals || s_now % HINT_CYCLE_MS < HINT_MS)) {
        gfx_text(16, 358, hint, 2, COLOR_ACCENT);
    } else if (signals) {
        static char places[1024];
        list_places(places, sizeof(places));
        gfx_text(16, 358, "SIGNALS", 2, COLOR_MUTED);
        value_scroll(112, 358, 672, places, COLOR_DETAIL);
    }
    char value[16];
    format_credits(value, sizeof(value), s_value_total);
    strcat(value, " CR");
    label_value(16, 382, 190, "ALLEGIANCE", s_info->allegiance, COLOR_WHITE);
    label_value(214, 382, 190, "ECONOMY", s_info->economy, COLOR_WHITE);
    label_value(412, 382, 190, "SECURITY", s_info->security, COLOR_WHITE);
    label_value(610, 382, 180, "SCAN VALUE", value, COLOR_DETAIL);
}

/* ---- One body ----------------------------------------------------------- */

static void draw_facts(const body_t *body) {
    struct {
        const char *label;
        char value[44];
    } facts[8];
    int count = 0;
#define FACT(name, ...) do { \
        facts[count].label = (name); \
        snprintf(facts[count++].value, sizeof(facts[0].value), __VA_ARGS__); \
    } while (0)
    char text[24];
    if (body->class_only) {
        FACT("CLASS", "%s", body->star_class);
        FACT("FUEL SCOOP", "%s", body->star_class[0] == '?' ? "-"
             : star_class_scoopable(body->star_class) ? "YES" : "NO");
    } else if (body->kind == BODY_STAR) {
        FACT("CLASS", "%s %s", body->star_class, body->luminosity);
        FACT("TEMPERATURE", "%.0f K", body->temperature);
        FACT("MASS", "%.2f SUNS", body->mass);
        FACT("RADIUS", "%.2f SUNS", body->radius_km / 695700.0f);
        if (body->age >= 1000) FACT("AGE", "%.1f GY", body->age / 1000);
        else FACT("AGE", "%.0f MY", body->age);
        format_days(text, sizeof(text), body->day);
        FACT("ONE TURN", "%s", text);
        format_distance(text, sizeof(text), body->distance_ls);
        FACT("DISTANCE", "%s", text);
        FACT("FUEL SCOOP", "%s", star_class_scoopable(body->star_class) ? "YES" : "NO");
    } else {
        FACT("GRAVITY", body->gravity < 10 ? "%.2f G" : "%.1f G", body->gravity);
        FACT("TEMPERATURE", "%.0f K", body->temperature);
        FACT("RADIUS", "%.0f KM", body->radius_km);
        format_distance(text, sizeof(text), body->distance_ls);
        FACT("DISTANCE", "%s", text);
        format_days(text, sizeof(text), body->day);
        FACT("DAY", "%s", text);
        format_days(text, sizeof(text), body->year);
        FACT("ORBIT", "%s", text);
        char air[44];
        strlcpy(air, body->atmosphere[0] ? body->atmosphere : "NONE", sizeof(air));
        /* "thin argon atmosphere" under the label ATMOSPHERE */
        char *end = strstr(air, " atmosphere");
        if (end) *end = 0;
        if (strstr(air, "suitable for")) strcpy(air, "BREATHABLE");
        FACT("ATMOSPHERE", "%s", air);
        strlcpy(air, body->volcanism[0] ? body->volcanism : "NONE", sizeof(air));
        end = strstr(air, " volcanism");
        if (end) *end = 0;
        FACT("VOLCANISM", "%s", air);
    }
#undef FACT
    for (int i = 0; i < count; ++i) {
        /* One after the other */
        if (since(s_detail_since) < 150u + (uint32_t)i * 70u) break;
        label_value(372 + (i & 1) * 212, 126 + (i / 2) * 46, 200,
                    facts[i].label, facts[i].value,
                    i < 2 ? COLOR_ACCENT : COLOR_WHITE);
    }
    int x = 372;
    if (body->undiscovered) x = pill(x, 318, "FIRST!", COLOR_GOOD);
    if (body->landable) x = pill(x, 318, "LANDABLE", COLOR_ACCENT);
    if (body->terraformable) x = pill(x, 318, "TERRAFORM", COLOR_DETAIL);
    if (body->biological) x = pill(x, 318, "LIFE", COLOR_GOOD);
    if (body->geological) x = pill(x, 318, "GEO", COLOR_DETAIL);
    if (body->mapped) x = pill(x, 318, "MAPPED", COLOR_GOOD);
    if (body->ring_count && body->kind == BODY_PLANET)
        x = pill(x, 318, "RINGS", COLOR_DETAIL);
    if (body->value > 0 && !hidden(348, 372)) {
        char now[16], later[16], line[64];
        format_credits(now, sizeof(now), body->value);
        format_credits(later, sizeof(later), body->value_mapped);
        if (!body->mapped && body->value_mapped > body->value)
            snprintf(line, sizeof(line), "VALUE %s CR, MAPPED %s CR", now, later);
        else
            snprintf(line, sizeof(line), "VALUE %s CR", now);
        gfx_text(372, 351, line, 2, COLOR_MUTED);
    }
}

static uint16_t grade_color(int grade) {
    return grade >= 4 ? COLOR_DETAIL : grade == 3 ? COLOR_ACCENT
           : grade == 2 ? COLOR_WHITE : COLOR_MUTED;
}

static void draw_material_bars(const body_t *body) {
    if (!body->material_count) {
        gfx_text(372, 140, body->kind == BODY_PLANET && body->landable
                               ? "SCAN IT TO SEE THE MATERIALS"
                               : "NOTHING TO COLLECT HERE", 2, COLOR_MUTED);
        return;
    }
    int grow = (int)(since(s_detail_since) * 256u / 700u);
    if (grow > 256) grow = 256;
    float most = body->materials[0].percent;
    for (int i = 0; i < body->material_count && i < 11; ++i) {
        const element_t *element = &g_elements[body->materials[i].element];
        int y = 126 + i * 22;
        if (hidden(y, y + 18)) continue;
        uint16_t color = grade_color(element->grade);
        gfx_text(372, y, element->name, 2, color);
        int width = (int)(body->materials[i].percent / most * 170) * grow / 256;
        gfx_rect(514, y + 1, 170, 12, COLOR_PANEL);
        gfx_rect(514, y + 1, width < 2 ? 2 : width, 12, color);
        char text[16];
        snprintf(text, sizeof(text), "%.1f%%", body->materials[i].percent);
        gfx_text(LCD_WIDTH - 16 - gfx_text_width(text, 2), y, text, 2, color);
    }
}

static void draw_body(void) {
    const body_t *body = &s_info->bodies[s_detail];
    fx_starfield(s_now, TAB_TOP);
    draw_globe(body, 178, 240, 120);
    if (!hidden(60, 122)) {
        /* The short name of a planet is just a number. */
        char name[sizeof(s_info->name) + sizeof(body->name)];
        if (strcmp(body->name, s_info->name))
            snprintf(name, sizeof(name), "%s %s", s_info->name, body->name);
        else
            strcpy(name, body->name);
        text_fit(372, 62, 412, name, 4, COLOR_WHITE);
        gfx_text_clipped(372, 100, body->type, 2, COLOR_DETAIL, 372, 412, false);
    }
    if (s_show_materials) draw_material_bars(body);
    else draw_facts(body);
    button(&BUTTON_PREVIOUS, "PREV", COLOR_ACCENT, false);
    button(&BUTTON_VIEW, s_show_materials ? "FACTS" : "MATS", COLOR_ACCENT, false);
    button(&BUTTON_NEXT, s_tour ? "STOP" : "NEXT", s_tour ? COLOR_DETAIL : COLOR_ACCENT,
           false);
    if (s_tour) {
        int left = (int)(s_tour_next - s_now);
        gfx_rect(BUTTON_NEXT.x, BUTTON_NEXT.y + 36,
                 BUTTON_NEXT.width * (left < 0 ? 0 : left) / (int)TOUR_STEP_MS, 4,
                 COLOR_DETAIL);
    }
}

/* ---- BODIES ------------------------------------------------------------- */

#define ROW_TOP 60
#define ROW_HEIGHT 52
#define ROWS 7

static model_t place_model(const place_t *place) {
    static const char *const ports[] = {
        " Port", " Dock", " Terminal", " Hub", " Orbital", " Ring", " Station", " City",
        " Gateway", " Enterprise",
    };
    switch (place->kind) {
    case PLACE_STATION: return MODEL_STATION;
    case PLACE_MEGASHIP:
        return strstr(place->name, "Tanker") ? MODEL_TANKER
               : strstr(place->name, "Hauler") || strstr(place->name, "Cargo")
                   ? MODEL_HAULER : MODEL_LINER;
    case PLACE_BEACON: return MODEL_BEACON;
    case PLACE_CARRIER: return MODEL_CARRIER;
    case PLACE_MINING: return MODEL_ASTEROIDS;
    case PLACE_CONFLICT: return MODEL_BATTLE;
    default: break;
    }
    /* The kind is not known, but such a name is usually a station. */
    for (size_t i = 0; i < sizeof(ports) / sizeof(ports[0]); ++i) {
        size_t length = strlen(place->name), end = strlen(ports[i]);
        if (length > end && !strcasecmp(place->name + length - end, ports[i]))
            return MODEL_STATION;
    }
    return MODEL_INSTALLATION;
}

/* NULL: not painted yet */
static void draw_icon(const uint16_t *icon, int x, int y, int width, int height) {
    for (int line = 0; icon && line < height; ++line, icon += width) {
        if (hidden(y + line, y + line + 1)) continue;
        uint16_t *pixel = fx_pixel_address(x, y + line);
        for (int i = 0; i < width; ++i)
            if (icon[i] != ICON_EMPTY) pixel[i] = icon[i];
    }
}

static void draw_place_row(const place_t *place, int y) {
    gfx_rect(12, y, 700, ROW_HEIGHT - 6, COLOR_PANEL);
    draw_icon(solid_icon(place_model(place)), 14, y + 1, ICON_WIDTH, ICON_HEIGHT);
    text_fit(72, y + 5, 520, place->name, 3, COLOR_WHITE);
    gfx_text(72, y + 29, PLACE_KINDS[place->kind].name, 2, COLOR_DETAIL);
    if (place->count > 1) {
        char text[16];
        snprintf(text, sizeof(text), "X %d", place->count);
        gfx_text(620, y + 14, text, 3, COLOR_WHITE);
    }
}

/* Bodies, then signals, then a note about what is not scanned */
static int row_count(void) {
    return s_info->body_count + s_info->place_count +
           (unscanned() ? 1 : 0);
}

static void draw_bodies(void) {
    fx_starfield(s_now, TAB_TOP);
    for (int row = 0; row < ROWS; ++row) {
        int y = ROW_TOP + row * ROW_HEIGHT;
        int i = place_in_order(s_first_row + row - s_info->body_count);
        if (s_first_row + row >= s_info->body_count && i >= 0 &&
            !hidden(y, y + ROW_HEIGHT)) draw_place_row(&s_info->places[i], y);
    }
    for (int row = 0; row < ROWS; ++row) {
        int i = s_first_row + row, y = ROW_TOP + row * ROW_HEIGHT;
        if (i >= s_info->body_count || hidden(y, y + ROW_HEIGHT)) continue;
        const body_t *body = &s_info->bodies[i];
        int indent = body->moon ? 34 : 0;
        gfx_rect(12, y, 700, ROW_HEIGHT - 6, COLOR_PANEL);
        int cx = 38 + indent, cy = y + 23;
        if (body->kind == BODY_STAR) {
            fx_glow(cx, cy, 22, body->color, 30);
            fx_ball(cx, cy, 11, body->color, true);
        } else {
            fx_ball(cx, cy, body->moon ? 9 : is_giant(body) ? 16 : 13,
                    body->color, false);
            if (body->look.ring_outer > 0)
                fx_ellipse(cx, cy, 22, 6, body->color, 28, 1);
        }
        text_fit(66 + indent, y + 5, 330 - indent, body->name, 3, COLOR_WHITE);
        gfx_text_clipped(66 + indent, y + 29, body->type, 2, COLOR_DETAIL,
                         66 + indent, 330 - indent, false);
        char text[24];
        format_distance(text, sizeof(text), body->distance_ls);
        gfx_text(410, y + 5, text, 2, COLOR_MUTED);
        if (body->kind == BODY_PLANET) {
            snprintf(text, sizeof(text), "%.2f G", body->gravity);
            gfx_text(410, y + 27, text, 2, COLOR_WHITE);
        } else if (body->kind == BODY_STAR) {
            gfx_text(410, y + 27, body->star_class[0] == '?' ? "-"
                                  : star_class_scoopable(body->star_class)
                                      ? "SCOOP" : "NO FUEL", 2, COLOR_WHITE);
        }
        int x = 536;
        if (body->landable) x = pill(x, y + 11, "LAND", COLOR_ACCENT);
        if (body->terraformable) x = pill(x, y + 11, "TF", COLOR_DETAIL);
        if (body->mapped) x = pill(x, y + 11, "MAP", COLOR_GOOD);
        else if (body->biological) x = pill(x, y + 11, "LIFE", COLOR_GOOD);
    }
    int missing = system_info_missing(s_info), without = unscanned();
    int free_row = s_info->body_count + s_info->place_count - s_first_row;
    if (without && free_row >= 0 && free_row < ROWS) {
        char text[48];
        int y = ROW_TOP + free_row * ROW_HEIGHT;
        if (missing)
            snprintf(text, sizeof(text), s_info->all_found
                         ? "%d MORE KNOWN, WITHOUT DATA"
                         : "%d MORE FOUND, NOT SCANNED YET", missing);
        else
            snprintf(text, sizeof(text), "%d WITHOUT DATA", without);
        gfx_text(16, y + 5, text, 2, COLOR_DETAIL);
        const char *hint = scan_hint();
        if (hint) gfx_text(16, y + 25, hint, 2, COLOR_MUTED);
    }
    bool more = s_first_row + ROWS < row_count();
    button(&BUTTON_UP, "UP", s_first_row ? COLOR_ACCENT : COLOR_MUTED, false);
    button(&BUTTON_DOWN, "DN", more ? COLOR_ACCENT : COLOR_MUTED, false);
}

/* ---- MATERIALS ---------------------------------------------------------- */

#define CELL_WIDTH 262
#define CELL_TOP 80
#define CELL_HEIGHT 43
#define CELL_ROWS 8
#define CELLS (3 * CELL_ROWS)
static const area_t BUTTON_MORE_MATERIALS = {640, 55, 148, 23};

/* Small pictures: what the material could look like, in its own color */
static const struct {
    shape_t shape;
    rgb_t color;
} MATERIAL_LOOKS[ELEMENT_COUNT] = { /* in the order of g_elements */
    {SHAPE_NUGGET, {74, 76, 86}},      /* carbon: coal */
    {SHAPE_CRYSTALS, {214, 76, 60}},   /* phosphorus, the red kind */
    {SHAPE_CRYSTALS, {244, 220, 50}},  /* sulphur */
    {SHAPE_NUGGET, {158, 104, 84}},    /* iron with rust */
    {SHAPE_NUGGET, {196, 188, 160}},   /* nickel */
    {SHAPE_NUGGET, {168, 174, 190}},   /* rhenium */
    {SHAPE_CUBES, {98, 106, 128}},     /* lead */
    {SHAPE_CRYSTALS, {112, 150, 200}}, /* vanadium */
    {SHAPE_CUBES, {206, 216, 230}},    /* chromium */
    {SHAPE_NUGGET, {176, 134, 150}},   /* manganese */
    {SHAPE_CRYSTALS, {166, 190, 210}}, /* zinc */
    {SHAPE_CUBES, {176, 176, 170}},    /* germanium */
    {SHAPE_NUGGET, {124, 142, 124}},   /* arsenic */
    {SHAPE_GEM, {190, 232, 250}},      /* zirconium: zircon */
    {SHAPE_CRYSTALS, {126, 122, 230}}, /* niobium */
    {SHAPE_CUBES, {146, 160, 176}},    /* molybdenum */
    {SHAPE_NUGGET, {240, 180, 60}},    /* cadmium, as the yellow paint */
    {SHAPE_NUGGET, {218, 216, 210}},   /* tin */
    {SHAPE_CUBES, {118, 116, 124}},    /* tungsten */
    {SHAPE_DROPS, {204, 214, 228}},    /* mercury */
    {SHAPE_CRYSTALS, {140, 98, 72}},   /* boron */
    {SHAPE_CRYSTALS, {222, 214, 188}}, /* yttrium */
    {SHAPE_GEM, {110, 240, 150}},      /* technetium: radioactive */
    {SHAPE_GEM, {226, 40, 76}},        /* ruthenium, like a ruby */
    {SHAPE_CRYSTALS, {206, 62, 40}},   /* selenium */
    {SHAPE_CRYSTALS, {212, 190, 140}}, /* tellurium */
    {SHAPE_GEM, {104, 164, 255}},      /* polonium: glows blue */
    {SHAPE_CRYSTALS, {188, 200, 220}}, /* antimony */
};

/* What the colors mean, and the way to the rest of the list */
static void draw_rarity_legend(void) {
    static const char *const names[] = {"", "VERY COMMON", "COMMON", "STANDARD", "RARE"};
    if (hidden(CONTENT_TOP, CELL_TOP)) return;
    gfx_text(8, 60, "RARITY", 2, COLOR_MUTED);
    for (int grade = 4, x = 96; grade >= 1; --grade) {
        gfx_rect(x, 59, 16, 16, grade_color(grade));
        gfx_text(x + 22, 60, names[grade], 2, COLOR_WHITE);
        x += 22 + gfx_text_width(names[grade], 2) + 18;
    }
    if (s_element_count <= CELLS) return;
    const area_t *area = &BUTTON_MORE_MATERIALS;
    gfx_rect(area->x, area->y, area->width, area->height, COLOR_PANEL);
    gfx_outline(area->x, area->y, area->width, area->height, 2, COLOR_ACCENT);
    gfx_text_centered(area->x, area->y + 5, area->width,
                      s_first_material ? "PAGE 2 OF 2" : "PAGE 1 OF 2", 2, COLOR_ACCENT);
}

static void draw_materials(void) {
    fx_starfield(s_now, TAB_TOP);
    if (!s_element_count) {
        waiting("NO MATERIALS KNOWN HERE", "SCAN A PLANET YOU CAN LAND ON");
        return;
    }
    draw_rarity_legend();
    for (int n = 0; n < CELLS && s_first_material + n < s_element_count; ++n) {
        int element = s_elements[s_first_material + n];
        const body_t *body = &s_info->bodies[s_best_body[element]];
        uint16_t color = grade_color(g_elements[element].grade);
        int x = 8 + n / CELL_ROWS * CELL_WIDTH, y = CELL_TOP + n % CELL_ROWS * CELL_HEIGHT;
        if (hidden(y, y + CELL_HEIGHT)) continue;
        gfx_rect(x, y, CELL_WIDTH - 6, CELL_HEIGHT - 4, COLOR_PANEL);
        gfx_rect(x, y, 42, CELL_HEIGHT - 4, color);
        gfx_text_centered(x, y + 9, 42, g_elements[element].symbol, 3, COLOR_BLACK);
        char text[48];
        snprintf(text, sizeof(text), "%.1f%%", s_best_percent[element]);
        gfx_text(x + 50, y + 4, g_elements[element].name, 2, color);
        gfx_text(x + CELL_WIDTH - 12 - gfx_text_width(text, 2), y + 4, text, 2,
                 COLOR_WHITE);
        gfx_text_clipped(x + 50, y + 22, body->name, 2, COLOR_MUTED, x + 50, 168,
                         false);
        draw_icon(solid_material(element), x + CELL_WIDTH - 10 - MATERIAL_WIDTH, y + 17,
                  MATERIAL_WIDTH, MATERIAL_HEIGHT);
    }
}

/* ---- FORCES ------------------------------------------------------------- */

typedef struct {
    model_t ship;
    const char *before, *name, *after; /* one sentence */
} side_t;

static side_t side_of_system(void) {
    static const char belongs[] = "BELONGS TO THE";
    const char *side = s_info->allegiance;
    if (!strcmp(side, "Federation"))
        return (side_t){MODEL_FEDERATION, belongs, "FEDERATION", "SUPERPOWER"};
    if (!strcmp(side, "Empire"))
        return (side_t){MODEL_EMPIRE, belongs, "EMPIRE", "SUPERPOWER"};
    if (!strcmp(side, "Alliance"))
        return (side_t){MODEL_ALLIANCE, belongs, "ALLIANCE", "SUPERPOWER"};
    if (!strcmp(side, "Independent"))
        return (side_t){MODEL_INDEPENDENT, "THIS SYSTEM IS", "INDEPENDENT",
                        "OF ALL SUPERPOWERS"};
    if (!side[0] || !strcmp(side, "None"))
        return (side_t){MODEL_ASTEROIDS, "THIS SYSTEM IS", "NOT INHABITED", ""};
    return (side_t){MODEL_INDEPENDENT, "BELONGS TO", side, ""};
}

static void format_count(char *text, size_t size, int64_t count) {
    if (count >= 1000000000) snprintf(text, size, "%.1f BILLION", count / 1e9);
    else if (count >= 1000000) snprintf(text, size, "%.1f MILLION", count / 1e6);
    else if (count >= 10000) snprintf(text, size, "%.0fK", count / 1e3);
    else snprintf(text, size, "%d", (int)count);
}

/* Powerplay: who holds the system, and how the fight goes. */
static void draw_powerplay(int x, int y, int width) {
    if (hidden(y, y + 170)) return;
    gfx_rect(x, y, width, 2, COLOR_ACCENT);
    gfx_text(x, y + 9, "POWERPLAY", 2, COLOR_MUTED);
    if (!system_info_politics(s_info)) {
        gfx_text(x, y + 34, "KNOWN AFTER THE NEXT JUMP", 2, COLOR_MUTED);
        return;
    }
    const char *state = s_info->jump.power_state;
    if (state[0])
        pill(x + width - gfx_text_width(state, 2) - 16, y + 6, state, COLOR_DETAIL);
    if (!s_info->jump.power[0]) {
        gfx_text(x, y + 34, "NOBODY RULES HERE", 3, COLOR_WHITE);
    } else {
        text_fit(x, y + 32, width, s_info->jump.power, 4, COLOR_WHITE);
        int grow = (int)(since(s_detail_since) * 256u / 900u);
        if (grow > 256) grow = 256;
        float control = s_info->jump.control;
        if (control < 0) control = 0;
        if (control > 1) control = 1;
        int full = width - 212;
        char number[24];
        gfx_text(x, y + 70, "CONTROL", 2, COLOR_MUTED);
        gfx_rect(x + 130, y + 70, full, 14, COLOR_PANEL);
        gfx_rect(x + 130, y + 70, (int)(full * control) * grow / 256, 14,
                 COLOR_ACCENT);
        snprintf(number, sizeof(number), "%.1f%%", control * 100);
        gfx_text(x + width - gfx_text_width(number, 2), y + 70, number, 2,
                 COLOR_WHITE);

        /* Tug of war */
        int64_t plus = s_info->jump.reinforcement, minus = s_info->jump.undermining;
        int middle = plus + minus > 0 ? (int)(width * plus / (plus + minus))
                                      : width / 2;
        if (middle < 6) middle = 6;
        if (middle > width - 6) middle = width - 6;
        middle += fx_sin((int)(s_now / 3u)) * 3 / 1024; /* they pull */
        gfx_rect(x, y + 94, middle, 14, COLOR_GOOD);
        gfx_rect(x + middle, y + 94, width - middle, 14, COLOR_BAD);
        gfx_rect(x + middle - 2, y + 90, 4, 22, COLOR_WHITE);
        snprintf(number, sizeof(number), "%d REINFORCED", (int)plus);
        gfx_text(x, y + 116, number, 2, COLOR_GOOD);
        snprintf(number, sizeof(number), "%d UNDERMINED", (int)minus);
        gfx_text(x + width - gfx_text_width(number, 2), y + 116, number, 2,
                 COLOR_BAD);
    }
}

/* The names of all interested powers without the one that rules. */
static void rival_names(char *names, size_t size) {
    names[0] = 0;
    const char *name = s_info->jump.powers;
    while (*name) {
        size_t length = strcspn(name, ",");
        if (strncmp(name, s_info->jump.power, length) ||
            strlen(s_info->jump.power) != length) {
            size_t used = strlen(names);
            snprintf(names + used, size - used, "%s%.*s", used ? ", " : "",
                     (int)length, name);
        }
        name += length;
        while (*name == ',' || *name == ' ') ++name;
    }
}

static void draw_forces(void) {
    fx_starfield(s_now, TAB_TOP);
    solid_draw();
    if (!hidden(236, 322)) {
        side_t side = side_of_system();
        gfx_text_centered(10, 240, 280, side.before, 2, COLOR_MUTED);
        gfx_text_centered(10, 262, 280, side.name, 3, COLOR_ACCENT);
        gfx_text_centered(10, 290, 280, side.after, 2, COLOR_MUTED);
    }
    if (!hidden(56, 116)) {
        gfx_text(310, 60, "FACTION IN CONTROL", 2, COLOR_MUTED);
        text_fit(310, 78, 474, s_info->faction[0] ? s_info->faction : "NOBODY", 4,
                 COLOR_WHITE);
    }
    char population[24] = "-", visits[24], distance[24];
    if (system_info_politics(s_info))
        format_count(population, sizeof(population), s_info->jump.population);
    snprintf(visits, sizeof(visits), "%d", s_info->visits);
    snprintf(distance, sizeof(distance), "%s LY", s_info->sol_distance);
    label_value(310, 118, 226, "STATE", s_info->faction_state, COLOR_DETAIL);
    label_value(548, 118, 236, "GOVERNMENT", s_info->government, COLOR_WHITE);
    label_value(310, 164, 226, "ECONOMY", s_info->economy, COLOR_WHITE);
    label_value(548, 164, 236, "SECURITY", s_info->security, COLOR_WHITE);
    label_value(310, 210, 226, "POPULATION", population, COLOR_WHITE);
    label_value(548, 210, 236, "SOL DISTANCE", distance, COLOR_WHITE);
    label_value(20, 326, 270, "YOUR VISITS", visits, COLOR_WHITE);
    draw_powerplay(310, 262, 474);
    if (system_info_politics(s_info) && s_info->jump.powers[0] &&
        !hidden(396, TAB_TOP)) {
        char names[sizeof(s_info->jump.powers)], line[160];
        rival_names(names, sizeof(names));
        if (names[0]) {
            snprintf(line, sizeof(line), "RIVALS: %s", names);
            value_scroll(20, 404, 764, line, COLOR_DETAIL);
        }
    }
}

/* ---- Station or another signal ------------------------------------------ */

static void show_place_model(void) {
    model_t model = place_model(&s_info->places[s_place_shown]);
    /* Long ones may be larger, as they are flat. */
    int size = model == MODEL_STATION || model == MODEL_ASTEROIDS ? 128
               : model == MODEL_BEACON ? 148 : 178;
    solid_prepare(model, LCD_WIDTH / 2, model == MODEL_CARRIER ? 206 : 190, size,
                  since(s_place_since));
}

static void draw_place(void) {
    const place_t *place = &s_info->places[s_place_shown];
    const int cx = LCD_WIDTH / 2, cy = 178;
    fx_starfield(s_now, TAB_TOP);
    /* Radio waves */
    if (!hidden(CONTENT_TOP, 340)) {
        for (int i = 0; i < 3; ++i) {
            int phase = (int)((since(s_place_since) + (unsigned)i * 900u) % 2700u);
            int radius = 90 + phase * 200 / 2700;
            fx_ellipse(cx, cy, radius, radius * 45 / 100, COLOR_DETAIL,
                       (unsigned)(20 - phase * 20 / 2700), 1);
        }
    }
    solid_draw();
    if (hidden(330, TAB_TOP)) return;
    int scale = 6;
    while (scale > 2 && gfx_text_width(place->name, scale) > LCD_WIDTH - 32) --scale;
    gfx_text_centered(0, 338, LCD_WIDTH, place->name, scale, COLOR_WHITE);
    char line[48];
    if (place->count > 1)
        snprintf(line, sizeof(line), "%s X %d", PLACE_KINDS[place->kind].name,
                 place->count);
    else
        strcpy(line, PLACE_KINDS[place->kind].name);
    gfx_text_centered(0, 394, LCD_WIDTH, line, 3, COLOR_DETAIL);
}

/* ---- VALUE -------------------------------------------------------------- */

#define VALUE_TOP 136
#define VALUE_HEIGHT 48
#define VALUE_ROWS 6

static void draw_value(void) {
    fx_starfield(s_now, TAB_TOP);
    if (!s_value_count) {
        waiting("NOTHING TO SELL YET", "SCAN SOME BODIES FIRST");
        return;
    }
    char text[32], number[20];
    if (!hidden(56, 130)) {
        format_credits(number, sizeof(number), s_value_total);
        snprintf(text, sizeof(text), "%s CR", number);
        gfx_text(16, 62, "SCANNED SO FAR", 2, COLOR_MUTED);
        gfx_text(16, 84, text, 5, COLOR_ACCENT);
        format_credits(number, sizeof(number), s_value_possible);
        snprintf(text, sizeof(text), "%s CR", number);
        gfx_text(420, 62, "IF YOU MAP THE REST", 2, COLOR_MUTED);
        gfx_text(420, 84, text, 5, COLOR_DETAIL);
    }
    const body_t *first = &s_info->bodies[s_by_value[0]];
    int most = first->value > first->value_mapped ? first->value : first->value_mapped;
    if (most < 1) most = 1;
    int grow = (int)(since(s_detail_since) * 256u / 800u);
    if (grow > 256) grow = 256;
    for (int row = 0; row < VALUE_ROWS && row < s_value_count; ++row) {
        const body_t *body = &s_info->bodies[s_by_value[row]];
        int y = VALUE_TOP + row * VALUE_HEIGHT;
        if (hidden(y, y + VALUE_HEIGHT)) continue;
        gfx_rect(12, y, 776, VALUE_HEIGHT - 6, COLOR_PANEL);
        fx_ball(34, y + 21, 12, body->color, body->kind == BODY_STAR);
        gfx_text_clipped(58, y + 4, body->name, 2, COLOR_WHITE, 58, 168, false);
        gfx_text_clipped(58, y + 23, body->type, 2, COLOR_MUTED, 58, 168, false);
        int possible = body->mapped || body->value_mapped < body->value
                           ? body->value : body->value_mapped;
        int width = (int)((int64_t)possible * 330 / most) * grow / 256;
        int have = (int)((int64_t)body->value * 330 / most) * grow / 256;
        gfx_outline(240, y + 9, width < 4 ? 4 : width, 24, 2, COLOR_DETAIL);
        gfx_rect(240, y + 9, have < 4 ? 4 : have, 24, COLOR_ACCENT);
        format_credits(number, sizeof(number), possible);
        gfx_text(590, y + 11, number, 3, COLOR_WHITE);
        if (body->mapped) pill(700, y + 9, "MAPPED", COLOR_GOOD);
        else if (body->kind == BODY_PLANET) pill(700, y + 9, "MAP ME", COLOR_DETAIL);
    }
}

/* ---- Hyperspace and arrival --------------------------------------------- */

static void start_scene(scene_t scene) {
    s_scene = scene;
    s_scene_since = s_now;
    s_arrival_typed = false;
}

static void draw_hyperspace(void) {
    uint32_t time = since(s_scene_since);
    unsigned amount = time < 640 ? time / 20u : 32u;
    const char *star_class = s_info->next_class;
    uint16_t second = star_class[0] ? star_class_color(star_class) : COLOR_DETAIL;
    fx_tunnel(s_now, COLOR_ACCENT, second, amount);

    if (!hidden(24, 60)) {
        fx_shade(0, 24, LCD_WIDTH, 34, 18);
        gfx_text_centered(0, 30, LCD_WIDTH, "HYPERSPACE", 3, COLOR_WHITE);
    }
    if (hidden(340, 460)) return;
    fx_shade(0, 340, LCD_WIDTH, 116, 20);
    gfx_text_centered(0, 350, LCD_WIDTH, "NEXT STOP", 2, COLOR_MUTED);
    const char *name = s_info->next_name[0] ? s_info->next_name : "UNKNOWN";
    int scale = 6;
    while (scale > 2 && gfx_text_width(name, scale) > LCD_WIDTH - 40) --scale;
    gfx_text_centered(0, 374, LCD_WIDTH, name, scale, COLOR_WHITE);
    char line[80] = "";
    if (star_class[0])
        snprintf(line, sizeof(line), "CLASS %s STAR, %s", star_class,
                 star_class_look(star_class) == GLOBE_BLACK_HOLE
                     ? "BLACK HOLE"
                     : star_class_scoopable(star_class) ? "FUEL SCOOP READY"
                                                        : "NO FUEL THERE");
    if (s_info->jumps_left > 0) {
        size_t length = strlen(line);
        snprintf(line + length, sizeof(line) - length, "%s%d JUMPS LEFT",
                 length ? "   " : "", s_info->jumps_left);
    }
    gfx_text_centered(0, 430, LCD_WIDTH, line, 2, second);
}

static const body_t *arrival_star(void) {
    return s_main_star >= 0 ? &s_info->bodies[s_main_star] : NULL;
}

/* Everything is typed as by a teletype: the name, then the facts, each with its
 * label. The sounds follow the letters. */
#define ARRIVAL_LINES 6
#define TYPE_START_MS 500u
#define TYPE_NAME_MS 24u
#define TYPE_FACT_MS 18u
#define TYPE_WORD_MS 110u  /* between words, long enough to be heard */
#define TYPE_RETURN_MS 230u

typedef struct {
    const char *label;
    char value[48];
    int typed; /* letters of label and value that are visible */
} arrival_line_t;

typedef struct {
    arrival_line_t lines[ARRIVAL_LINES];
    int letters;    /* visible in all lines */
    int complete;   /* number of complete lines */
    char last;      /* the letter that was typed last */
} arrival_t;

static void arrival_text(arrival_t *arrival) {
    const body_t *star = arrival_star();
    arrival_line_t *line = arrival->lines;
    memset(arrival, 0, sizeof(*arrival));
#define LINE(name, ...) \
    (line->label = (name), \
     snprintf(line->value, sizeof(line->value), __VA_ARGS__), ++line)
    LINE("", "%s", s_info->name);
    if (star) LINE("STAR", "CLASS %s", star->star_class);
    else LINE("STAR", "-");
    int total = s_info->expected_bodies > s_info->body_count
                    ? s_info->expected_bodies : s_info->body_count;
    if (s_info->expected_bodies || s_scanned > 1) LINE("BODIES", "%d", total);
    else LINE("BODIES", "HONK TO COUNT");
    LINE("ALLEGIANCE", "%s", s_info->allegiance[0] ? s_info->allegiance : "NONE");
    LINE("SECURITY", "%s", s_info->security[0] ? s_info->security : "NONE");
    if (s_info->visits <= 1) LINE("YOU WERE HERE", "FIRST TIME");
    else LINE("YOU WERE HERE", "%d VISITS", s_info->visits);
#undef LINE

    uint32_t time = since(s_scene_since), at = TYPE_START_MS;
    for (int i = 0; i < ARRIVAL_LINES && time >= at; ++i) {
        line = &arrival->lines[i];
        uint32_t step = i ? TYPE_FACT_MS : TYPE_NAME_MS;
        int label = (int)strlen(line->label);
        int length = label + (int)strlen(line->value);
        for (; line->typed < length; ++line->typed) {
            char letter = line->typed < label ? line->label[line->typed]
                                              : line->value[line->typed - label];
            at += letter == ' ' || (label && line->typed == label) ? TYPE_WORD_MS
                                                                   : step;
            if (at > time) break;
        }
        arrival->letters += line->typed;
        if (line->typed)
            arrival->last = line->typed > label
                                ? line->value[line->typed - label - 1]
                                : line->label[line->typed - 1];
        if (line->typed < length) break;
        ++arrival->complete;
        at += TYPE_RETURN_MS;
    }
}

/* Sounds for what was typed since the last frame */
static void arrival_sounds(void) {
    static uint32_t scene;
    static int letters, complete;
    arrival_t now;
    arrival_text(&now);
    if (scene != s_scene_since) {
        scene = s_scene_since;
        letters = complete = 0;
        s_arrival_typed = false;
    }
    if (now.complete > complete) s_play(UI_SOUND_LINE);
    else if (now.letters > letters && now.last != ' ') s_play(UI_SOUND_LETTER);
    letters = now.letters;
    complete = now.complete;
    if (complete == ARRIVAL_LINES && !s_arrival_typed) {
        s_arrival_typed = true;
        s_arrival_typed_at = s_now;
    }
}

/* Text with a print head behind it while it is being typed */
static void typed_text(int x, int y, const char *text, int typed, int scale,
                       uint16_t color) {
    char part[48];
    snprintf(part, sizeof(part), "%.*s", typed, text);
    gfx_text(x, y, part, scale, color);
    if (typed < (int)strlen(text))
        gfx_rect(x + typed * 6 * scale, y, 5 * scale, 7 * scale, COLOR_ACCENT);
}

static void draw_arrival(void) {
    uint32_t time = since(s_scene_since);
    const body_t *star = arrival_star();
    fx_starfield(s_now, LCD_HEIGHT);
    if (star) {
        if (s_globe) {
            draw_globe(star, 580, 236, 140);
        } else {
            /* Comes closer while the surface is being painted */
            int size = (int)(time < 1200 ? time / 8u : 150u) + 10;
            fx_glow(580, 236, size, star->color, 32);
        }
    }
    arrival_t arrival;
    arrival_text(&arrival);
    for (int i = 0; i < ARRIVAL_LINES; ++i) {
        const arrival_line_t *line = &arrival.lines[i];
        int y = i ? 80 + i * 50 : 40, label = (int)strlen(line->label);
        if (hidden(y, y + 70)) continue;
        int scale = i ? 3 : 6, width = i ? 340 : 500;
        while (scale > 2 && gfx_text_width(line->value, scale) > width) --scale;
        uint16_t color = i == 1 ? COLOR_DETAIL : COLOR_WHITE;
        if (!i) gfx_text(24, y, "ARRIVED IN", 2, COLOR_MUTED);
        if (i > arrival.complete) break;
        if (line->typed < label) {
            typed_text(24, y, line->label, line->typed, 2, COLOR_MUTED);
            continue;
        }
        if (i) gfx_text(24, y, line->label, 2, COLOR_MUTED);
        typed_text(24, i ? y + 18 : 62, line->value, line->typed - label, scale,
                   color);
    }
    if (star && star->undiscovered && s_arrival_typed) {
        if (!hidden(388, 432) && (time / 350u) % 3u) {
            fx_shade(0, 388, LCD_WIDTH, 44, 20);
            gfx_text_centered(0, 393, LCD_WIDTH, "FIRST DISCOVERY!", 5, COLOR_GOOD);
        }
    }
    /* Flash of the exit */
    if (time < 480) {
        unsigned light = 32u - time * 32u / 480u;
        for (int y = fx_top(); y < fx_bottom(); ++y) {
            uint16_t *pixel = fx_pixel_address(0, y);
            for (int x = 0; x < LCD_WIDTH; ++x)
                pixel[x] = fx_mix(pixel[x], WHITE_LIGHT, light);
        }
    }
}

/* ---- Control ------------------------------------------------------------ */

void ui_init(const system_info_t *info, void (*play)(ui_sound_t sound)) {
    s_info = info;
    s_play = play;
    s_scan_generation = info->scan_generation - 1;
}

void ui_set_connection(bool wifi, websocket_state_t websocket) {
    s_wifi = wifi;
    s_websocket = websocket;
}

void ui_show_setup(void) { s_tab = TAB_SETUP; }

void ui_set_hyperspace(bool active) { s_hyperspace_flag = active; }

/* Also keeps a new body on the screen that the pilot wants to look at. */
static void stop_tour(void) { s_tour = s_visit = false; }

static void start_tour(void) {
    if (!s_info->body_count) return;
    s_tour = true;
    s_visit = false;
    s_show_materials = false;
    s_tour_next = s_now + TOUR_STEP_MS;
    open_body(s_main_star >= 0 ? s_main_star : 0);
}

/* Next body worth a look, or -1 after the last one. */
static int next_body(int from, int step) {
    for (int i = from + step; i >= 0 && i < s_info->body_count; i += step)
        if (s_info->bodies[i].kind != BODY_UNKNOWN) return i;
    return -1;
}

static void touch_detail(int x, int y) {
    if (inside(&BUTTON_VIEW, x, y)) {
        s_show_materials = !s_show_materials;
        s_detail_since = s_now;
        stop_tour();
    } else if (inside(&BUTTON_NEXT, x, y) && s_tour) {
        stop_tour();
    } else if (inside(&BUTTON_NEXT, x, y) || inside(&BUTTON_PREVIOUS, x, y)) {
        int step = inside(&BUTTON_NEXT, x, y) ? 1 : -1;
        int next = next_body(s_detail, step);
        if (next < 0) next = next_body(step > 0 ? -1 : s_info->body_count, step);
        stop_tour();
        open_body(next);
    } else if (y < 360) {
        /* A touch anywhere else goes back. */
        stop_tour();
        s_detail = -1;
    }
}

static void touch_map(int x, int y) {
    if (inside(&BUTTON_TOUR, x, y)) {
        start_tour();
        return;
    }
    int best = -1, closest = 34 * 34;
    for (int i = 0; i < s_info->body_count; ++i) {
        if (!s_place[i].radius) continue;
        int dx = s_place[i].x - x, dy = s_place[i].y - y;
        int distance = dx * dx + dy * dy;
        /* Moons are small, prefer the planet. */
        if (s_info->bodies[i].moon) distance += 200;
        if (distance < closest) closest = distance, best = i;
    }
    open_body(best);
}

void ui_touch(int x, int y) {
    s_last_touch = s_now;
    if (s_scene == SCENE_HYPERSPACE) {
        s_jump_dismissed = true;
        start_scene(SCENE_PAGES);
        return;
    }
    if (s_scene == SCENE_ARRIVAL) {
        start_scene(SCENE_PAGES);
        return;
    }
    if (setup_ui_dialog_open()) {
        setup_ui_touch_dialog(x, y);
        return;
    }
    if (y >= TAB_TOP) {
        int tab = x / (LCD_WIDTH / TAB_COUNT);
        if (tab >= TAB_COUNT) return;
        stop_tour();
        s_detail = s_place_shown = -1;
        s_tab = (tab_t)tab;
        s_detail_since = s_now; /* lets the bars grow */
        return;
    }
    if (s_tab == TAB_SETUP) {
        setup_ui_touch_page(x, y);
        return;
    }
    if (s_place_shown >= 0) {
        s_place_shown = -1;
        return;
    }
    if (s_detail >= 0) {
        touch_detail(x, y);
        return;
    }
    switch (s_tab) {
    case TAB_SYSTEM:
        touch_map(x, y);
        break;
    case TAB_BODIES:
        if (inside(&BUTTON_UP, x, y)) {
            s_first_row = s_first_row > ROWS ? s_first_row - ROWS : 0;
        } else if (inside(&BUTTON_DOWN, x, y)) {
            if (s_first_row + ROWS < row_count()) s_first_row += ROWS;
        } else if (y >= ROW_TOP && (y - ROW_TOP) / ROW_HEIGHT < ROWS) {
            int row = s_first_row + (y - ROW_TOP) / ROW_HEIGHT;
            if (row < s_info->body_count) open_body(row);
            else open_place(place_in_order(row - s_info->body_count));
        }
        break;
    case TAB_MATERIALS: {
        if (y < CELL_TOP) {
            /* The button is small, so everything beside the legend counts. */
            if (x >= BUTTON_MORE_MATERIALS.x - 20 && s_element_count > CELLS)
                s_first_material = s_first_material ? 0 : CELLS;
            break;
        }
        int row = (y - CELL_TOP) / CELL_HEIGHT;
        int n = s_first_material + (x - 8) / CELL_WIDTH * CELL_ROWS + row;
        if (row < CELL_ROWS && x < 8 + 3 * CELL_WIDTH && n < s_element_count) {
            open_body(s_best_body[s_elements[n]]);
            s_show_materials = true;
        }
        break;
    }
    case TAB_VALUE: {
        int row = (y - VALUE_TOP) / VALUE_HEIGHT;
        if (y >= VALUE_TOP && row < VALUE_ROWS && row < s_value_count) {
            open_body(s_by_value[row]);
            s_show_materials = false;
        }
        break;
    }
    default:
        break;
    }
}

static void prepare_scene(void) {
    bool first = !s_system[0];
    if (s_info->name[0] && strcmp(s_system, s_info->name)) {
        strcpy(s_system, s_info->name);
        s_system_since = s_now;
        s_detail = s_place_shown = -1;
        s_first_row = s_first_material = 0;
        s_discovery_played = false;
        stop_tour();
        if (!first) {
            if (s_tab != TAB_SETUP) {
                s_tab = TAB_SYSTEM;
                start_scene(SCENE_ARRIVAL);
            }
            s_play(UI_SOUND_ARRIVAL);
        }
    }

    bool jumping = s_info->jumping || s_hyperspace_flag;
    if (!jumping) s_jump_dismissed = false;
    if (jumping && !s_jump_dismissed && s_scene == SCENE_PAGES &&
        s_tab != TAB_SETUP && s_websocket == WS_OPEN) {
        start_scene(SCENE_HYPERSPACE);
        s_play(UI_SOUND_JUMP);
    }
    uint32_t time = since(s_scene_since);
    if (s_scene == SCENE_HYPERSPACE &&
        ((!jumping && time > 1500) || time > HYPERSPACE_LIMIT_MS)) {
        s_jump_dismissed = true;
        start_scene(SCENE_PAGES);
    }
    if (s_scene == SCENE_ARRIVAL && s_arrival_typed && time > ARRIVAL_MS &&
        since(s_arrival_typed_at) > ARRIVAL_READ_MS) {
        start_scene(SCENE_PAGES);
    }

    const body_t *star = s_main_star >= 0 ? &s_info->bodies[s_main_star] : NULL;
    if (star && star->undiscovered && !s_discovery_played &&
        (s_scene == SCENE_ARRIVAL ? s_arrival_typed
                                  : since(s_system_since) > 2500)) {
        s_discovery_played = true;
        s_play(UI_SOUND_DISCOVERY);
    }
}

static void make_material_icons(void) {
    for (int n = 0; n < s_element_count; ++n) {
        int element = s_elements[n];
        if (solid_material(element)) continue;
        solid_make_material(element, MATERIAL_LOOKS[element].shape,
                            MATERIAL_LOOKS[element].color);
        return;
    }
}

/* One picture in each frame, for the rows that are visible */
static void make_icons(void) {
    for (int row = 0; row < ROWS; ++row) {
        int i = place_in_order(s_first_row + row - s_info->body_count);
        if (i < 0) continue;
        model_t model = place_model(&s_info->places[i]);
        if (solid_icon(model)) continue;
        solid_make_icon(model);
        return;
    }
}

void ui_prepare(uint64_t now_ms) {
    s_now = (uint32_t)now_ms;
    if (s_place_shown >= s_info->place_count) s_place_shown = -1;
    if (s_scan_generation != s_info->scan_generation) {
        s_scan_generation = s_info->scan_generation;
        scan_changed();
    }
    if (s_first_row && s_first_row >= row_count()) s_first_row = 0;
    if (s_first_material >= s_element_count) s_first_material = 0;
    prepare_scene();
    visit_new_place();
    if (s_place_shown >= 0 && s_place_visit && since(s_place_since) >= VISIT_MS)
        s_place_shown = -1;

    if (s_scene == SCENE_ARRIVAL) {
        const body_t *star = arrival_star();
        if (star) want_globe(star, 140);
        else s_globe = NULL;
        arrival_sounds();
        return;
    }
    if (s_scene != SCENE_PAGES || s_tab == TAB_SETUP) return;

    if (s_tour && (int32_t)(s_now - s_tour_next) >= 0) {
        int next = next_body(s_detail, 1);
        s_tour_next = s_now + TOUR_STEP_MS;
        if (next >= 0) {
            open_body(next);
        } else {
            s_tour = false;
            s_detail = -1;
        }
    } else if (s_visit && (int32_t)(s_now - s_visit_end) >= 0) {
        s_visit = false;
        s_detail = -1;
    }
    if (s_place_shown >= 0)
        show_place_model();
    else if (s_detail >= 0) want_globe(&s_info->bodies[s_detail], 120);
    else if (s_tab == TAB_FORCES)
        solid_prepare(side_of_system().ship, 150, 144, 104, s_now);
    else if (s_tab == TAB_BODIES) make_icons();
    else if (s_tab == TAB_MATERIALS) make_material_icons();
    else if (s_tab == TAB_SYSTEM) place_bodies();
}

void ui_draw(void *context) {
    (void)context;
    if (s_scene == SCENE_HYPERSPACE) {
        draw_hyperspace();
        return;
    }
    if (s_scene == SCENE_ARRIVAL) {
        draw_arrival();
        return;
    }
    if (setup_ui_dialog_open()) {
        setup_ui_draw_dialog();
        return;
    }
    if (s_tab == TAB_SETUP) {
        setup_ui_draw_page();
    } else if (!s_info->name[0]) {
        fx_starfield(s_now, TAB_TOP);
        waiting("WAITING FOR EDDISCOVERY", "START IT AND ITS WEB SERVER ON THE PC");
    } else if (s_place_shown >= 0) {
        draw_place();
    } else if (s_detail >= 0) {
        draw_body();
    } else {
        switch (s_tab) {
        case TAB_SYSTEM: draw_system(); break;
        case TAB_BODIES: draw_bodies(); break;
        case TAB_MATERIALS: draw_materials(); break;
        case TAB_FORCES: draw_forces(); break;
        default: draw_value(); break;
        }
    }
    header(NAMES[s_tab].title);
}
