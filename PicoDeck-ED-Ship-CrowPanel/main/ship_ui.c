#include "ship_ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "board.h"
#include "fx.h"
#include "gfx.h"
#include "messages.h"
#include "setup_ui.h"
#include "solid.h"
#include "sound.h"

#define TAB_Y 428
#define ROW_Y 106
#define ROW_H 53
#define ROWS 5
#define STATS 6
#define BUTTON_Y 374

typedef enum {
    SHIP, SYSTEMS, INTERNAL, BAYS, GUNS, SETUP, TABS
} tab_t;

static const char *const TABS_TEXT[] = {
    "SHIP", "DRIVE", "CORE", "BAYS", "GUNS", "SETUP"
};
static const char *const TITLES[] = {
    "FLIGHT DECK", "DRIVE & POWER", "CORE INTERNALS", "OPTIONAL BAYS",
    "HARDPOINTS", "SETUP"
};
static const ship_t *s_ship;
static const loadout_t *s_map;
static performance_t s_perf;
static tab_t s_tab;
static bool s_power, s_utility, s_auto;
static int s_order[MAX_MODULES], s_count, s_first;
static int s_detail = -1, s_stat;
static uint32_t s_now;
static uint32_t s_view_since;
static bool s_wifi;
static websocket_state_t s_ws;
static const module_t *s_selected;

static int scroll(int width, int space) {
    if (width <= space) return 0;
    int travel = width - space, period = 2 * travel + 144;
    int offset = (int)((s_now - s_view_since) / 28 % period);
    if (offset > period / 2) offset = period - offset;
    offset -= 36;
    return offset < 0 ? 0 : offset > travel ? travel : offset;
}

static void label(int x, int y, int width, const char *text, int scale,
                  uint16_t color) {
    int dx = scroll(gfx_text_width(text, scale), width);
    gfx_text_clipped(x - dx, y, text, scale, color, x, width, false);
}

static void right(int end, int y, int width, const char *text, int scale,
                  uint16_t color) {
    int size = gfx_text_width(text, scale);
    if (size > width) label(end - width, y, width, text, scale, color);
    else gfx_text(end - size, y, text, scale, color);
}

static void button(int x, int y, int width, const char *title, bool on) {
    gfx_rect(x, y, width, 46, on ? COLOR_ACCENT : COLOR_PANEL);
    gfx_outline(x, y, width, 46, 2, COLOR_ACCENT);
    gfx_text_centered(x, y + 13, width, title, 3,
                      on ? COLOR_BLACK : COLOR_ACCENT);
}

static void chrome(void) {
    gfx_rect(0, 0, LCD_WIDTH, 50, COLOR_PANEL);
    gfx_text(16, 15, "ED SHIP", 3, COLOR_ACCENT);
    const char *title = s_selected ? "MODULE DETAIL" : TITLES[s_tab];
    gfx_text_centered(0, 15, LCD_WIDTH, title, 3, COLOR_WHITE);
    const char *state = !s_wifi ? "WI-FI OFF" : s_ws != WS_OPEN ? "RECONNECT" :
                        s_ship->hot ? "OVERHEAT" : s_ship->danger ? "DANGER" :
                        s_ship->low_fuel ? "LOW FUEL" : "ONLINE";
    right(784, 15, 195, state, 3,
          !strcmp(state, "ONLINE") ? COLOR_GOOD : COLOR_BAD);
    gfx_rect(0, 50, LCD_WIDTH, 3, COLOR_ACCENT);
    for (int i = 0; i < TABS; ++i) {
        bool on = (int)s_tab == i;
        int x = i * LCD_WIDTH / TABS;
        int width = (i + 1) * LCD_WIDTH / TABS - x;
        gfx_rect(x + 2, TAB_Y, width - 4, 52, on ? COLOR_ACCENT : COLOR_PANEL);
        gfx_text_centered(x, TAB_Y + 16, width, TABS_TEXT[i], 3,
                          on ? COLOR_BLACK : COLOR_ACCENT);
    }
}

static void bar(int x, int y, int w, double value, double max, uint16_t color) {
    if (y + 10 <= fx_top() || y >= fx_bottom()) return;
    gfx_rect(x, y, w, 10, COLOR_PANEL);
    if (max > 0 && value >= 0)
        gfx_rect(x, y, value >= max ? w : (int)(w * value / max), 10, color);
    for (int i = 1; i < 10; ++i)
        gfx_rect(x + i * w / 10, y, 2, 10, COLOR_BLACK);
}

static void metric(int x, int y, int w, const char *name, double v,
                   const char *fmt, uint16_t color) {
    if (y + 52 <= fx_top() || y >= fx_bottom()) return;
    char text[48] = "-";
    if (isfinite(v) && v >= 0) snprintf(text, sizeof(text), fmt, v);
    gfx_text(x, y, name, 2, COLOR_MUTED);
    label(x, y + 22, w, text, gfx_text_width(text, 4) <= w ? 4 : 3, color);
}

static void gauge(int x, const char *name, double current, double max,
                  uint16_t color) {
    char text[64] = "-";
    if (current >= 0 && max >= 0)
        snprintf(text, sizeof(text), "%.4g/%.4g T", current, max);
    gfx_text(x, 260, name, 2, COLOR_MUTED);
    label(x, 282, 200, text, gfx_text_width(text, 3) <= 200 ? 3 : 2, COLOR_WHITE);
    bar(x, 314, 184, current, max, color);
}

static void platform(int x, int y, int r) {
    if (y + 36 < fx_top() || y - 36 >= fx_bottom()) return;
    fx_ellipse(x, y, r, 29, COLOR_ACCENT, 16, 1);
    fx_ellipse(x, y, r - 14, 24, COLOR_ACCENT, 11, 3);
    fx_ellipse(x, y, r - 36, 18, COLOR_DETAIL, 11, 1);
    int angle = (int)(s_now / 15u);
    fx_glow(x + fx_cos(angle) * r / 1024, y + fx_sin(angle) * 29 / 1024,
            5, COLOR_ACCENT, 28);
}

static void overview(void) {
    platform(177, 298, 151);
    solid_draw();
    label(16, 68, 768, s_ship->name, 4, COLOR_WHITE);
    metric(364, 120, 200, "JUMP NOW", s_ship->range, "%.2f LY", COLOR_ACCENT);
    metric(586, 120, 208, "MAX JUMP  EST", s_perf.max_jump, "%.2f LY",
           COLOR_DETAIL);
    metric(364, 190, 200, "MASS  EST", s_perf.mass, "%.1f T", COLOR_WHITE);
    metric(586, 190, 208, "POWER PLANT", s_map->count ? s_map->generation : NAN,
           "%.2f MW", COLOR_WHITE);
    gauge(364, "FUEL", s_ship->fuel, s_ship->tank,
          s_ship->low_fuel ? COLOR_BAD : COLOR_ACCENT);
    gauge(586, "CARGO", s_ship->cargo, s_ship->capacity, COLOR_DETAIL);

    if (!s_map->count) {
        gfx_text_centered(0, 372, 800, "WAITING FOR MODULE MAP", 3, COLOR_MUTED);
        return;
    }
    const char *const titles[] = {"HARDPOINTS", "CARGO RACKS", "CABINS", "SEATS"};
    int numbers[] = {s_map->groups[HARDPOINT], s_map->racks, s_map->cabins,
                     s_map->seats};
    gfx_rect(16, 346, 768, 2, COLOR_PANEL);
    for (int i = 0; i < 4; ++i) {
        char value[16] = "-";
        if (numbers[i] >= 0) snprintf(value, sizeof(value), "%d", numbers[i]);
        int x = 16 + 194 * i;
        gfx_text(x, 359, titles[i], 2, COLOR_MUTED);
        gfx_text(x, 382, value, 4, COLOR_ACCENT);
        if (i < 3) gfx_rect(x + 175, 360, 2, 48, COLOR_PANEL);
    }
    if (s_map->partial) gfx_text(16, 112, "PARTIAL MAP", 2, COLOR_BAD);
}

static void drive(void) {
    const module_t *f = s_map->fsd >= 0 ? &s_map->modules[s_map->fsd] : NULL;
    char title[32];
    snprintf(title, sizeof(title), "%s FSD", f ? f->grade : "-");
    gfx_text_centered(0, 66, 320, title, 4, COLOR_ACCENT);
    platform(160, 313, 127);
    solid_draw();
    metric(333, 68, 220, "JUMP NOW", s_ship->range, "%.2f LY", COLOR_ACCENT);
    metric(567, 68, 222, "MAX JUMP  EST", s_perf.max_jump, "%.2f LY",
           COLOR_DETAIL);
    metric(333, 135, 220, "FULL LOAD  EST", s_perf.laden_jump, "%.2f LY",
           COLOR_WHITE);
    metric(567, 135, 222, "DRY MASS  EST", s_perf.dry_mass, "%.1f T",
           COLOR_WHITE);
    metric(333, 202, 220, "OPTIMAL MASS", f ? module_number(f, "Opt Mass") : NAN,
           "%.2f T", COLOR_WHITE);
    metric(567, 202, 222, "MAX FUEL / JUMP",
           f ? module_number(f, "Max Fuel Per Jump") : NAN, "%.2f T", COLOR_WHITE);
    const char *bp = f ? module_field(f, "Blueprint") : NULL;
    const char *level = f ? module_field(f, "Level") : NULL;
    gfx_text(333, 276, "ENGINEERING", 2, COLOR_MUTED);
    char text[160];
    if (bp && level) snprintf(text, sizeof(text), "G%s  %s", level, bp);
    else snprintf(text, sizeof(text), "%s", bp ? bp : "-");
    label(333, 300, 448, text, 3, COLOR_DETAIL);
    gfx_text(333, 339, "EST = CALCULATED FROM JUMP RANGE", 2, COLOR_MUTED);
}

static void power(void) {
    char title[36];
    const char *grade = s_map->plant >= 0 ?
        s_map->modules[s_map->plant].grade : "-";
    snprintf(title, sizeof(title), "%s PLANT", grade);
    gfx_text_centered(0, 66, 320, title, 4, COLOR_ACCENT);
    platform(160, 313, 127);
    solid_draw();
    double total = s_map->total_draw;
    double supply = s_map->generation;
    uint16_t color = total > supply ? COLOR_BAD : COLOR_GOOD;
    metric(333, 68, 220, "RATED DRAW", total, "%.2f MW", color);
    metric(567, 68, 222, "GENERATION", supply, "%.2f MW", COLOR_WHITE);
    bar(333, 133, 442, total, supply, color);
    const char *const groups[] = {"HARDPOINTS", "CORE", "OPTIONAL", "UTILITY"};
    for (int i = 0; i < GROUPS; ++i) {
        int y = 161 + 40 * i;
        if (y + 35 <= fx_top() || y >= fx_bottom()) continue;
        char value[40];
        snprintf(value, sizeof(value), "%.2f MW", s_map->draw[i]);
        gfx_text(333, y, groups[i], 3, COLOR_WHITE);
        right(776, y, 210, value, 3, COLOR_DETAIL);
        bar(333, y + 25, 442, s_map->draw[i], supply, COLOR_ACCENT);
    }
    gfx_text(333, 338, "ALL FITTED MODULES AT RATED DRAW", 2, COLOR_MUTED);
}

static void systems(void) {
    if (s_power) power();
    else drive();
    button(12, BUTTON_Y, 230, "FSD", !s_power);
    button(252, BUTTON_Y, 230, "POWER", s_power);
    if ((s_power ? s_map->plant : s_map->fsd) >= 0)
        button(492, BUTTON_Y, 296, "MODULE", false);
}

static model_t model(const module_t *m) {
    switch (m->kind) {
    case DRIVE: return MODEL_FSD;
    case ARMOUR: return MODEL_BULKHEAD;
    case PLANT: return MODEL_REACTOR;
    case ENGINES: return MODEL_THRUSTER;
    case SENSOR: return MODEL_SCANNER;
    case SHIELD: case BOOSTER: return MODEL_SHIELD;
    case RACK: return MODEL_RACK;
    case CABIN: return MODEL_CABIN;
    case WEAPON: return MODEL_GUN;
    default: return MODEL_UNIT;
    }
}

static void icon(int x, int y, model_t which) {
    const uint16_t *src = solid_icon(which);
    if (!src) return;
    for (int j = 0; j < ICON_HEIGHT; ++j) {
        if (y + j < fx_top() || y + j >= fx_bottom()) continue;
        uint16_t *dst = fx_pixel_address(x, y + j);
        for (int i = 0; i < ICON_WIDTH; ++i) {
            uint16_t c = src[j * ICON_WIDTH + i];
            if (c != ICON_EMPTY) dst[i] = c;
        }
    }
}

/* EDD prints the module name at mid-height and the slot at the left edge.
 * Magnify those pixels only. Never infer a cannon type from its DPS. */
static void image_text(int x, int y, int width, int u, int v, int w, int h,
                       int scale, uint16_t color) {
    if (y + h * scale <= fx_top() || y >= fx_bottom()) return;
    /* A map cell includes empty space on the right. Do not pan a short
     * name out of view just because its cell is wider than the column. */
    while (w * scale > width) {
        int j = 0;
        while (j < h && !map_pixel(&g_labels, u + w - 1, v + j)) ++j;
        if (j < h) break;
        --w;
    }
    int offset = scroll(w * scale, width);
    for (int py = fx_top(); py < fx_bottom(); ++py) {
        if (py < y || py >= y + h * scale) continue;
        uint16_t *dst = fx_pixel_address(x, py);
        for (int i = 0; i < w; ++i) {
            int dx = i * scale - offset;
            if (dx >= width) break;
            if (dx + scale <= 0 ||
                !map_pixel(&g_labels, u + i, v + (py - y) / scale)) continue;
            for (int k = 0; k < scale; ++k)
                if (dx + k >= 0 && dx + k < width) dst[dx + k] = color;
        }
    }
}

static void module_label(const module_t *m, int x, int y, int width) {
    if (y + 34 <= fx_top() || y >= fx_bottom()) return;
    if (g_labels.width) {
        int mid = m->y + m->height / 2 - 8;
        int u = m->x + 18;
        if (!s_selected && m->grade[0]) {
            /* The name starts after the class digit and rating letter.
             * Use the dashboard font for the two characters we know. */
            int end = m->x + m->width - 2;
            for (int glyph = 0; glyph < 2; ++glyph) {
                bool ink = false;
                for (; u < end; ++u) {
                    int j = 0;
                    while (j < 16 && !map_pixel(&g_labels, u, mid + j)) ++j;
                    if (j == 16 && ink) break;
                    if (j < 16) ink = true;
                }
            }
            gfx_text(x, y + 6, m->grade, 3, COLOR_ACCENT);
        } else {
            image_text(x, y, 34, m->x + 1, mid, 16, 16, 2, COLOR_ACCENT);
        }
        image_text(x + 42, y, width - 42, u, mid, m->x + m->width - u - 2,
                   16, 2, COLOR_WHITE);
    } else {
        char text[112];
        snprintf(text, sizeof(text), "%s %s", m->grade, module_name(m));
        label(x, y + 6, width, text, 3, COLOR_WHITE);
    }
}

static void quick_stat(const module_t *m, int y) {
    const char *key = "Power Draw", *unit = "";
    if (m->kind == CABIN) key = "Passengers", unit = " SEATS";
    else if (m->kind == TANK || m->kind == RACK) key = "Size";
    else if (m->kind == ARMOUR) key = "Hull Strength Bonus", unit = " HULL";
    else if (m->kind == PLANT) key = "Power Gen";
    else if (m->group == HARDPOINT) key = "DPS", unit = " DPS";
    const char *v = module_field(m, key);
    char text[64];
    if (m->kind == WEAPON)
        right(580, y + 20, 145, module_name(m), 2, COLOR_ACCENT);
    if (!strcmp(key, "DPS") && isfinite(module_number(m, key)))
        snprintf(text, sizeof(text), "%.1f DPS", module_number(m, key));
    else snprintf(text, sizeof(text), "%s%s", v ? v : "-", v ? unit : "");
    right(782, y + 16, 190, text, 3, COLOR_DETAIL);
}

static void list(void) {
    char text[80];
    if (s_tab == GUNS) {
        button(10, 56, 216, "WEAPONS", !s_utility);
        button(236, 56, 234, "UTILITY", s_utility);
        if (s_utility) snprintf(text, sizeof(text), "%d MODULES", s_count);
        else snprintf(text, sizeof(text), "%d / %.1f DPS", s_count, s_map->dps);
        right(784, 70, 300, text, 3, COLOR_ACCENT);
    } else if (s_tab == BAYS) {
        snprintf(text, sizeof(text), "%d RACKS   %d CABINS", s_map->racks,
                 s_map->cabins);
        gfx_text(16, 70, text, 3, COLOR_ACCENT);
        if (s_map->seats >= 0) {
            snprintf(text, sizeof(text), "%d SEATS", s_map->seats);
            right(784, 70, 245, text, 3, COLOR_DETAIL);
        }
    } else {
        if (s_ship->hull_health >= 0)
            snprintf(text, sizeof(text), "HULL %.1f%%", s_ship->hull_health);
        else snprintf(text, sizeof(text), "%d MODULES", s_count);
        gfx_text(16, 70, text, 3, COLOR_ACCENT);
        if (s_ship->rebuy >= 0) {
            snprintf(text, sizeof(text), "REBUY %.0f CR", s_ship->rebuy);
            right(784, 70, 470, text, 3, COLOR_DETAIL);
        }
    }
    if (!s_count)
        gfx_text_centered(0, 222, 800, "NO MODULES REPORTED", 3, COLOR_MUTED);
    for (int i = 0; i < ROWS && s_first + i < s_count; ++i) {
        int y = ROW_Y + i * ROW_H;
        if (y >= fx_bottom() || y + ROW_H <= fx_top()) continue;
        const module_t *m = &s_map->modules[s_order[s_first + i]];
        if (!(i & 1)) gfx_rect(4, y, 792, ROW_H - 2, COLOR_PANEL);
        icon(10, y + 4, model(m));
        module_label(m, 76, y + 10, m->kind == WEAPON ? 345 : 510);
        quick_stat(m, y);
    }
    if (s_first) button(12, BUTTON_Y, 184, "PREV", false);
    if (s_first + ROWS < s_count) button(604, BUTTON_Y, 184, "NEXT", false);
    if (s_count > ROWS) {
        snprintf(text, sizeof(text), "%d / %d", s_first / ROWS + 1,
                 (s_count + ROWS - 1) / ROWS);
        gfx_text_centered(196, 389, 408, text, 3, COLOR_MUTED);
    }
}

static void detail(void) {
    const module_t *m = s_selected;
    module_label(m, 14, 62, 592);
    if (g_labels.width)
        image_text(612, 64, 178, m->x + m->width - 99, m->y + 2, 85, 14, 2,
                   COLOR_GOOD);
    gfx_rect(16, 104, 768, 2, COLOR_PANEL);
    platform(148, 312, 120);
    solid_draw();
    char text[100];
    snprintf(text, sizeof(text), "%s %s", m->grade, module_name(m));
    if (gfx_text_width(text, 3) <= 288)
        gfx_text_centered(4, 115, 288, text, 3, COLOR_ACCENT);
    else label(10, 115, 278, text, 3, COLOR_ACCENT);
    for (int i = 0; i < STATS && s_stat + i < m->fields; ++i) {
        int y = 116 + 40 * i;
        if (y + 36 <= fx_top() || y >= fx_bottom()) continue;
        const char *field = m->text + m->offset[s_stat + i];
        const char *sep = strchr(field, ':');
        if (!sep) {
            label(306, y + 5, 474, field, 2, COLOR_WHITE);
            continue;
        }
        snprintf(text, sizeof(text), "%.*s", (int)(sep - field), field);
        do ++sep; while (*sep == ' ');
        /* The engineering rows repeat the original and modified values
         * after the absolute specs. Show the change without a long scroll. */
        char change[128];
        const char *original = strstr(sep, ", Original: ");
        const char *multiplier = strstr(sep, ", Multiplier: ");
        if (original && multiplier && multiplier > original + 12) {
            const char *pct = strchr(multiplier, '%');
            snprintf(change, sizeof(change), "%.*s > %.*s  %.*s",
                     (int)(multiplier - original - 12), original + 12,
                     (int)(original - sep), sep,
                     pct ? (int)(pct - multiplier - 13) : 0, multiplier + 14);
            sep = change;
        }
        int value_size = gfx_text_width(sep, 3) <= 190 ? 3 : 2;
        int value_width = gfx_text_width(sep, value_size);
        int space = 464 - gfx_text_width(text, 2);
        if (space < 190) space = 190;
        if (value_width > space) value_width = space;
        label(306, y + 5, 464 - value_width, text, 2, COLOR_MUTED);
        right(782, y + (value_size == 3 ? 2 : 5), value_width, sep,
              value_size, COLOR_WHITE);
        gfx_rect(305, y + 30, 477, 1, COLOR_PANEL);
    }
    button(12, BUTTON_Y, 174, "BACK", false);
    if (s_stat) button(196, BUTTON_Y, 168, "PREV", false);
    if (m->fields > STATS) {
        snprintf(text, sizeof(text), "%d / %d", s_stat / STATS + 1,
                 (m->fields + STATS - 1) / STATS);
        gfx_text_centered(368, 389, 237, text, 3, COLOR_DETAIL);
    }
    if (s_stat + STATS < m->fields) button(610, BUTTON_Y, 178, "NEXT", false);
}

void ui_init(const ship_t *ship, const loadout_t *loadout) {
    s_ship = ship;
    s_map = loadout;
}

void ui_show_setup(void) {
    s_auto = true;
    s_tab = SETUP;
}

void ui_set_connection(bool connected, websocket_state_t websocket) {
    s_wifi = connected;
    s_ws = websocket;
    if (s_auto && s_ws == WS_OPEN && !setup_ui_dialog_open()) {
        s_auto = false;
        s_tab = SHIP;
    }
}

static void select_tab(tab_t tab) {
    s_tab = tab;
    s_detail = -1;
    s_power = s_utility = s_auto = false;
    s_first = s_stat = 0;
}

static void open_module(int index) {
    if (index < 0 || index >= s_map->count) return;
    s_stat = 0;
    s_detail = index;
}

static void navigate(int x, int y) {
    s_view_since = s_now;
    if (setup_ui_dialog_open()) {
        setup_ui_touch_dialog(x, y);
    } else if (y >= TAB_Y) {
        select_tab((tab_t)(((x + 1) * TABS - 1) / LCD_WIDTH));
    } else if (s_tab == SETUP) {
        setup_ui_touch_page(x, y);
    } else if (s_detail >= 0) {
        if (y >= BUTTON_Y && x >= 610 && s_selected &&
            s_stat + STATS < s_selected->fields) s_stat += STATS;
        else if (y >= BUTTON_Y && x >= 196 && x < 364 && s_stat)
            s_stat -= STATS;
        else if ((y >= BUTTON_Y && x < 186) || (y < BUTTON_Y && x < 295))
            s_detail = -1;
    } else if (s_tab == SHIP) {
        if (y >= 346) select_tab(x < 194 ? GUNS : BAYS);
        else if (x >= 350 && y >= 252) select_tab(BAYS);
        else if (x >= 350) {
            select_tab(SYSTEMS);
            s_power = y >= 182 && x >= 560;
        } else select_tab(INTERNAL);
    } else if (s_tab == SYSTEMS && s_map->count) {
        if (y >= BUTTON_Y && x < 487) s_power = x >= 247;
        else if (y >= BUTTON_Y || x < 310)
            open_module(s_power ? s_map->plant : s_map->fsd);
    } else if (s_tab == GUNS && y < ROW_Y && y >= 53 && x < 470) {
        s_utility = x >= 231;
        s_first = 0;
    } else if (s_tab == BAYS || s_tab == GUNS || s_tab == INTERNAL) {
        if (y >= BUTTON_Y) {
            if (x < 196 && s_first) s_first -= ROWS;
            if (x >= 604 && s_first + ROWS < s_count) s_first += ROWS;
        } else if (y >= ROW_Y && y < ROW_Y + ROWS * ROW_H) {
            int n = s_first + (y - ROW_Y) / ROW_H;
            if (n < s_count) open_module(s_order[n]);
        }
    }
}

static sound_t section_sound(void) {
    switch (s_tab) {
    case SHIP: return SOUND_FLIGHT;
    case SYSTEMS: return s_power ? SOUND_POWER : SOUND_DRIVE;
    case INTERNAL: return SOUND_CORE;
    case BAYS: return SOUND_BAYS;
    case GUNS: return s_utility ? SOUND_UTILITY : SOUND_GUNS;
    default: return SOUND_TOUCH;
    }
}

void ui_touch(int x, int y) {
    if (x < 0 || y < 0 || x >= LCD_WIDTH || y >= LCD_HEIGHT) return;
    sound_t before = section_sound();
    /* SETUP can play its own preview. Never cover that with a late click. */
    if (setup_ui_dialog_open()) {
        sound_play(SOUND_TOUCH);
        navigate(x, y);
        return;
    }
    navigate(x, y);
    sound_t after = section_sound();
    sound_play(after != before ? after : SOUND_TOUCH);
}

static void prepare_list(void) {
    group_t group = s_tab == INTERNAL ? CORE : s_tab == BAYS ? OPTIONAL :
                    s_utility ? UTILITY : HARDPOINT;
    s_count = 0;
    /* Racks and cabins share the first page whenever possible. */
    for (int pass = 0; pass <= 2; ++pass) {
        for (int i = 0; i < s_map->count; ++i) {
            const module_t *m = &s_map->modules[i];
            int order = m->kind == RACK ? 0 : m->kind == CABIN ? 1 : 2;
            if (m->group == group && order == pass) s_order[s_count++] = i;
        }
    }
    if (s_first >= s_count) s_first = 0;
    for (int i = s_first; i < s_first + ROWS && i < s_count; ++i) {
        model_t which = model(&s_map->modules[s_order[i]]);
        if (!solid_icon(which)) {
            solid_make_icon(which);
            break;
        }
    }
}

unsigned ui_frame_interval_ms(void) {
    /* SETUP is driven by touch and network events. Check the ship status
     * in the header once a second even when nothing else changes. */
    if (s_tab == SETUP || setup_ui_dialog_open()) return 1000;
    if (s_tab == SHIP || s_tab == SYSTEMS || s_detail >= 0) return 40;
    return 90; /* Long module names scroll on the lists. */
}

void ui_prepare(uint64_t now_ms) {
    s_now = (uint32_t)now_ms;
    if (s_detail >= s_map->count) s_detail = -1;
    s_selected = s_detail >= 0 ? &s_map->modules[s_detail] : NULL;
    if (s_tab == SETUP || setup_ui_dialog_open()) return;
    if (s_selected) {
        if (s_stat >= s_selected->fields) s_stat = 0;
        solid_prepare(model(s_selected), 148, 229, 108, s_now);
    } else if (s_tab == SHIP || s_tab == SYSTEMS) {
        s_perf = ship_performance(s_ship, s_map);
        if (s_tab == SHIP)
            solid_prepare(MODEL_VESSEL, 173, 216, 160, s_now);
        else solid_prepare(s_power ? MODEL_REACTOR : MODEL_FSD,
                           160, 208, 122, s_now);
    } else prepare_list();
}

void ui_draw(void *context) {
    (void)context;
    if (setup_ui_dialog_open()) {
        setup_ui_draw_dialog();
        return;
    }
    if (s_tab == SETUP) setup_ui_draw_page();
    else if (!s_ship->name[0] || (!s_map->count && s_tab != SHIP)) {
        fx_starfield(s_now, TAB_Y);
        const char *message = !s_ship->name[0] ? "WAITING FOR SHIP DATA"
                                               : "WAITING FOR MODULE MAP";
        gfx_text_centered(0, 204, 800, message, 3, COLOR_ACCENT);
        gfx_text_centered(0, 249, 800, "EDDISCOVERY WEB SERVER", 2, COLOR_WHITE);
    } else if (s_selected) detail();
    else if (s_tab == SHIP) overview();
    else if (s_tab == SYSTEMS) systems();
    else list();
    chrome();
}
