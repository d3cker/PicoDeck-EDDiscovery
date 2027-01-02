#include "ship.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "json.h"

/* A missing metric is NAN, including a missing zero. Text in the journal and
 * the map follows the Windows locale. json.c maps no-break spaces to '?'. */
static double number(const char *text) {
    if (!text) return NAN;
    while (*text == ' ') ++text;
    char digits[32];
    int n = 0;
    for (; *text && n < (int)sizeof(digits) - 1; ++text) {
        char c = *text;
        if ((c == '?' || c == ' ') && isdigit((unsigned char)text[1])) continue;
        if (c == ',') c = '.';
        if (!isdigit((unsigned char)c) && c != '.' && !(c == '-' && !n)) break;
        digits[n++] = c;
    }
    digits[n] = 0;
    char *end;
    double v = strtod(digits, &end);
    return end != digits && !*end && isfinite(v) && fabs(v) < 1e15 ? v : NAN;
}

static double metric(json_t *j) {
    const char *p = j->at;
    while (p < j->end && isspace((unsigned char)*p)) ++p;
    double v = NAN;
    if (p < j->end && *p == '"') {
        char text[48];
        json_string(j, text, sizeof(text));
        v = number(text);
    } else {
        json_number(j, &v);
    }
    return v >= 0 && v < 1e10 ? v : NAN;
}

void ship_init(ship_t *s) {
    *s = (ship_t){
        .range = NAN, .tank = NAN, .fuel = NAN, .boost = NAN,
        .cargo = NAN, .capacity = NAN, .hull_health = NAN, .rebuy = NAN
    };
}

static event_t status(ship_t *s, json_t *j) {
    ship_t next;
    ship_init(&next);
    char key[40];
    while (json_key(j, key, sizeof(key))) {
        if (strcmp(key, "Ship")) {
            json_skip(j);
            continue;
        }
        for (json_open(j, '{'); json_key(j, key, sizeof(key));) {
            if (!strcmp(key, "Ship"))
                json_string(j, next.name, sizeof(next.name));
            else if (!strcmp(key, "Fuel")) next.fuel = metric(j);
            else if (!strcmp(key, "TankSize")) next.tank = metric(j);
            else if (!strcmp(key, "Range")) next.range = metric(j);
            else if (!strcmp(key, "CurrentBoost")) next.boost = metric(j);
            else if (!strcmp(key, "Cargo")) {
                char text[48] = "";
                json_string(j, text, sizeof(text));
                const char *split = strchr(text, '/');
                next.cargo = number(text);
                if (split) next.capacity = number(split + 1);
                if (next.cargo < 0) next.cargo = NAN;
                if (next.capacity < 0) next.capacity = NAN;
            } else json_skip(j);
        }
    }
    if (j->failed) return IGNORE;
    if (!strcmp(next.name, "N/A")) next.name[0] = 0;
    bool changed = strcmp(s->name, next.name) != 0;
    if (!changed) {
        next.hull_health = s->hull_health;
        next.rebuy = s->rebuy;
        next.in_game = s->in_game;
        next.low_fuel = s->low_fuel;
        next.hot = s->hot;
        next.danger = s->danger;
    }
    *s = next;
    return changed ? NEW_SHIP : STATUS;
}

static event_t indicators(ship_t *s, json_t *j) {
    char key[40], type[24] = "";
    bool low = false, hot = false, danger = false;
    while (json_key(j, key, sizeof(key))) {
        if (!strcmp(key, "LowFuel")) json_bool(j, &low);
        else if (!strcmp(key, "OverHeating")) json_bool(j, &hot);
        else if (!strcmp(key, "IsInDanger")) json_bool(j, &danger);
        else if (!strcmp(key, "ShipType")) json_string(j, type, sizeof(type));
        else json_skip(j);
    }
    if (j->failed) return IGNORE;
    s->in_game = !strcmp(type, "MainShip");
    s->low_fuel = s->in_game && low;
    s->hot = s->in_game && hot;
    s->danger = s->in_game && danger;
    return INDICATOR;
}

static double journal_value(const char *line, const char *label) {
    const char *p = strstr(line, label);
    return p ? number(p + strlen(label)) : NAN;
}

static event_t journal(ship_t *s, json_t *j, bool push) {
    char key[32], event[64], line[512];
    while (json_key(j, key, sizeof(key))) {
        if (strcmp(key, "rows")) {
            json_skip(j);
            continue;
        }
        for (json_open(j, '['); json_item(j);) {
            int column = 0;
            event[0] = line[0] = 0;
            for (json_open(j, '['); json_item(j); ++column) {
                if (column == 0) json_string(j, event, sizeof(event));
                else if (column == 3 && !strcmp(event, "Journal.Loadout"))
                    json_string(j, line, sizeof(line));
                else json_skip(j);
            }
            if (j->failed) return IGNORE;
            if (push && (!strncmp(event, "Journal.Module", 14) ||
                         !strncmp(event, "Journal.EngineerCraft", 21) ||
                         !strncmp(event, "Journal.Shipyard", 16))) {
                s->rebuy = s->hull_health = NAN;
                return REFIT;
            }
            /* Newest first. Never look through a later loadout for an older
             * one, even if the older name happens to match. */
            if (strcmp(event, "Journal.Loadout")) continue;
            char *name = strstr(line, "Ship: ");
            char *end = strstr(line, ", Ident:");
            if (!end) end = strstr(line, ", Modules:");
            if (name && end && end > name + 6) {
                *end = 0;
                if (strstr(s->name, name + 6)) {
                    s->hull_health = journal_value(end + 1, "Hull Health:");
                    s->rebuy = journal_value(end + 1, "Rebuy:");
                }
            }
            return push ? REFIT : JOURNAL;
        }
    }
    return IGNORE;
}

const char *module_field(const module_t *m, const char *name) {
    size_t n = strlen(name);
    for (int i = 0; i < m->fields; ++i) {
        const char *p = m->text + m->offset[i];
        if (!strncmp(p, name, n) && p[n] == ':') {
            p += n + 1;
            while (*p == ' ') ++p;
            return p;
        }
    }
    return NULL;
}

double module_number(const module_t *m, const char *name) {
    return number(module_field(m, name));
}

const char *cabin_class(const module_t *m) {
    const char *c = module_field(m, "Cabin Class");
    if (!c) return "Cabin";
    if (!strcmp(c, "E")) return "Economy";
    if (!strcmp(c, "B")) return "Business";
    if (!strcmp(c, "F")) return "First";
    if (!strcmp(c, "L")) return "Luxury";
    return c;
}

const char *module_name(const module_t *m) {
    static const char *const names[] = {
        "Module", "Armour", "Power plant", "Thrusters", "FSD",
        "Life support", "Distributor", "Sensors", "Fuel tank",
        "Cargo rack", "Cabin", "Shield", "Fuel scoop", "Hangar",
        "Shield booster", "Cargo hatch", "Weapon"
    };
    if (m->kind == CABIN) return cabin_class(m);
    if (m->kind == WEAPON) {
        const char *mount = module_field(m, "Mount");
        if (mount && !strcmp(mount, "G")) return "Gimballed";
        if (mount && !strcmp(mount, "T")) return "Turret";
        if (mount && !strcmp(mount, "F")) return "Fixed";
    }
    if (m->kind == OTHER && m->group == UTILITY) return "Utility";
    return names[m->kind];
}

static void split_fields(module_t *m) {
    char *p = m->text;
    while (p && m->fields < MAX_FIELDS) {
        char *end = strchr(p, '\n');
        if (end) *end++ = 0;
        while (*p == ' ') ++p;
        size_t n = strlen(p);
        while (n && p[n - 1] == ' ') p[--n] = 0;
        if (n == 2 && isdigit((unsigned char)p[0]) &&
            isalpha((unsigned char)p[1]) && !m->fields)
            memcpy(m->grade, p, 3);
        else if (n)
            m->offset[m->fields++] = (uint16_t)(p - m->text);
        p = end;
    }
}

/* At 1280 pixels EDD draws four columns. Use the actual box width and
 * spacing, not the ordinal of a tooltip: empty slots have no tooltip. */
static void identify(module_t *m) {
    int col = (m->x - 4) / (m->width + 16);
    m->group = col == 0 ? HARDPOINT : col == 1 ? CORE :
               col == 2 ? OPTIONAL : UTILITY;
    if (module_field(m, "Cabin Class") || module_field(m, "Passengers"))
        m->kind = CABIN;
    else if (module_field(m, "Power Gen")) m->kind = PLANT;
    else if (module_field(m, "Max Fuel Per Jump")) m->kind = DRIVE;
    else if (module_field(m, "Engine Min Multiplier")) m->kind = ENGINES;
    else if (module_field(m, "Weapons Capacity")) m->kind = DISTRIBUTOR;
    else if (module_field(m, "Shield Reinforcement")) m->kind = BOOSTER;
    else if (module_field(m, "Regen Rate")) m->kind = SHIELD;
    else if (module_field(m, "Refill Rate")) m->kind = SCOOP;
    else if (module_field(m, "Rebuilds")) m->kind = HANGAR;
    else if (module_field(m, "Size") && m->group == OPTIONAL &&
             m->grade[1] == 'E') m->kind = RACK;
    else if (module_field(m, "Size") && m->grade[1] == 'C') m->kind = TANK;
    else if (m->group == CORE && m->y == 8) m->kind = ARMOUR;
    else if (m->group == CORE && module_field(m, "Time")) m->kind = LIFE;
    else if (m->group == CORE && module_field(m, "Range")) m->kind = SENSOR;
    else if (m->group == HARDPOINT && module_field(m, "Mount")) m->kind = WEAPON;
    else if (m->group == UTILITY && m->y == 8 && !strcmp(m->grade, "1H"))
        m->kind = HATCH;
}

static void add_module(loadout_t *l, module_t *m) {
    identify(m);
    ++l->groups[m->group];
    if (m->kind == ARMOUR) l->armour = l->count;
    if (m->kind == PLANT) {
        l->plant = l->count;
        l->generation = module_number(m, "Power Gen");
    }
    if (m->kind == DRIVE) l->fsd = l->count;
    if (m->kind == RACK) ++l->racks;
    if (m->kind == CABIN) {
        ++l->cabins;
        double seats = module_number(m, "Passengers");
        if (seats >= 0 && seats < 1000 && l->seats >= 0)
            l->seats += (int)seats;
        else l->seats = -1;
    }
    double v = module_number(m, "Power Draw");
    if (v > 0) {
        l->draw[m->group] += v;
        l->total_draw += v;
    }
    v = module_number(m, "Mass");
    if (v > 0) l->mass += v;
    v = module_number(m, "DPS");
    if (m->group == HARDPOINT && v > 0) l->dps += v;
    ++l->count;
}

static int coordinate(json_t *j) {
    double v;
    return json_number(j, &v) && v >= 0 && v <= 8192 ? (int)v : -1;
}

static event_t objects(loadout_t *l, json_t *j) {
    char key[32];
    memset(l, 0, sizeof(*l));
    l->fsd = l->plant = l->armour = -1;
    l->generation = NAN;
    while (json_key(j, key, sizeof(key))) {
        if (strcmp(key, "objectlist")) {
            json_skip(j);
            continue;
        }
        for (json_open(j, '['); json_item(j);) {
            if (l->count == MAX_MODULES) {
                l->partial = true;
                json_skip(j);
                continue;
            }
            module_t *m = &l->modules[l->count];
            memset(m, 0, sizeof(*m));
            int right = 0, bottom = 0;
            for (json_open(j, '{'); json_key(j, key, sizeof(key));) {
                if (!strcmp(key, "left")) m->x = coordinate(j);
                else if (!strcmp(key, "top")) m->y = coordinate(j);
                else if (!strcmp(key, "right")) right = coordinate(j);
                else if (!strcmp(key, "bottom")) bottom = coordinate(j);
                else if (!strcmp(key, "text"))
                    json_lines(j, m->text, sizeof(m->text));
                else json_skip(j);
            }
            m->width = right - m->x;
            m->height = bottom - m->y;
            /* Small boxes are the desktop on/off and priority controls. */
            if (m->x < 4 || m->y < 8 || m->width < 80 || m->height < 24 ||
                !m->text[0]) continue;
            if (strlen(m->text) == sizeof(m->text) - 1) l->partial = true;
            split_fields(m);
            add_module(l, m);
        }
    }
    return !j->failed && l->count ? MAP : IGNORE;
}

event_t ship_message(ship_t *s, loadout_t *l, const char *text, size_t size) {
    json_t j;
    json_begin(&j, text, size);
    char key[32], type[32];
    if (!json_open(&j, '{') || !json_key(&j, key, sizeof(key)) ||
        strcmp(key, "responsetype") || !json_string(&j, type, sizeof(type)))
        return IGNORE;
    if (!strcmp(type, "status")) return status(s, &j);
    if (!strcmp(type, "indicator") || !strcmp(type, "indicatorpush"))
        return indicators(s, &j);
    if (!strcmp(type, "moduleschanged")) return REFIT;
    if (!strcmp(type, "moduledisplayobjects"))
        return l ? objects(l, &j) : IGNORE;
    if (!strncmp(type, "journal", 7))
        return journal(s, &j, !strcmp(type, "journalpush"));
    return IGNORE;
}

performance_t ship_performance(const ship_t *s, const loadout_t *l) {
    performance_t p = {NAN, NAN, NAN, NAN};
    if (!l->count || l->fsd < 0 || l->partial || !(s->range > 0) ||
        s->boost != 1 || !(s->cargo >= 0) || !(s->fuel > 0)) return p;
    /* The web server rounds the current range to 0.01 ly. Invert the FSD
     * equation only for ordinary jumps, never present this as measured mass. */
    for (int i = 0; i < l->count; ++i) {
        const module_t *m = &l->modules[i];
        if (module_field(m, "Jump Boost") || module_field(m, "FSD Boost") ||
            module_field(m, "Jump Range Boost") ||
            module_field(m, "FSD Jump Range Boost") ||
            module_field(m, "FSD Booster")) return p;
    }
    const module_t *f = &l->modules[l->fsd];
    double opt = module_number(f, "Opt Mass");
    double fuel = module_number(f, "Max Fuel Per Jump");
    double linear = module_number(f, "Linear Constant") / 1000.0;
    double power = module_number(f, "Power Constant");
    if (!(opt > 0 && fuel > 0 && linear > 0 && power > 0 &&
          s->tank >= fuel && s->fuel >= fuel)) return p;
    double factor = opt * pow(fuel / linear, 1.0 / power);
    double mass = factor / s->range;
    double dry = mass - s->fuel - s->cargo;
    if (!(dry > l->mass && mass < 100000)) return p;
    p.mass = mass;
    p.dry_mass = dry;
    p.max_jump = factor / (dry + fuel);
    p.laden_jump = factor / (dry + s->tank + s->capacity);
    return p;
}
