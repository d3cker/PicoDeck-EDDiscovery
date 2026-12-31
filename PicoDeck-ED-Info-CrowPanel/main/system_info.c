#include "system_info.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "board.h"
#include "fx.h"
#include "json.h"

const element_t g_elements[ELEMENT_COUNT] = {
    {"CARBON", "C", 1},      {"PHOSPHORUS", "P", 1}, {"SULPHUR", "S", 1},
    {"IRON", "FE", 1},       {"NICKEL", "NI", 1},    {"RHENIUM", "RE", 1},
    {"LEAD", "PB", 1},       {"VANADIUM", "V", 2},   {"CHROMIUM", "CR", 2},
    {"MANGANESE", "MN", 2},  {"ZINC", "ZN", 2},      {"GERMANIUM", "GE", 2},
    {"ARSENIC", "AS", 2},    {"ZIRCONIUM", "ZR", 2}, {"NIOBIUM", "NB", 3},
    {"MOLYBDENUM", "MO", 3}, {"CADMIUM", "CD", 3},   {"TIN", "SN", 3},
    {"TUNGSTEN", "W", 3},    {"MERCURY", "HG", 3},   {"BORON", "B", 3},
    {"YTTRIUM", "Y", 4},     {"TECHNETIUM", "TC", 4}, {"RUTHENIUM", "RU", 4},
    {"SELENIUM", "SE", 4},   {"TELLURIUM", "TE", 4}, {"POLONIUM", "PO", 4},
    {"ANTIMONY", "SB", 4},
};

#define ONE_G 9.80665
#define ONE_ATMOSPHERE 101325.0
#define SECONDS_PER_DAY 86400.0

/* ---- Stars -------------------------------------------------------------- */

static bool starts_with(const char *text, const char *start) {
    return strncasecmp(text, start, strlen(start)) == 0;
}

static bool contains(const char *text, const char *part) {
    size_t length = strlen(part);
    for (; *text; ++text)
        if (strncasecmp(text, part, length) == 0) return true;
    return false;
}

globe_kind_t star_class_look(const char *star_class) {
    return star_class[0] == 'H' || starts_with(star_class, "SuperMassive")
               ? GLOBE_BLACK_HOLE : GLOBE_STAR;
}

uint16_t star_class_color(const char *star_class) {
    if (starts_with(star_class, "TTS") || starts_with(star_class, "AeBe"))
        return RGB565(255, 196, 120);
    switch (star_class[0]) {
    case 'O': return RGB565(140, 170, 255);
    case 'B': return RGB565(160, 190, 255);
    case 'A': return RGB565(200, 218, 255);
    case 'F': return RGB565(255, 250, 226);
    case 'G': return RGB565(255, 232, 150);
    case 'K': return RGB565(255, 186, 90);
    case 'M': return RGB565(255, 124, 60);
    case 'L': return RGB565(226, 76, 44);
    case 'T': return RGB565(178, 50, 70);
    case 'Y': return RGB565(120, 50, 90);
    case 'C': case 'S': return RGB565(255, 90, 40);
    case 'W': return RGB565(150, 200, 255);
    case 'D': return RGB565(214, 230, 255);
    case 'N': return RGB565(150, 190, 255);
    case 'H': return RGB565(255, 170, 80);
    default: return RGB565(255, 220, 150);
    }
}

bool star_class_scoopable(const char *star_class) {
    return star_class[0] && strchr("KGBFOAM", star_class[0]) &&
           !starts_with(star_class, "AeBe") && !starts_with(star_class, "MS");
}

/* ---- Bodies ------------------------------------------------------------- */

static globe_kind_t planet_look(const char *type) {
    static const struct {
        const char *part;
        globe_kind_t kind;
    } looks[] = {
        {"water based life", GLOBE_GAS_WATER_LIFE},
        {"ammonia based life", GLOBE_GAS_AMMONIA_LIFE},
        {"helium", GLOBE_GAS_HELIUM},
        {"water giant", GLOBE_WATER_GIANT},
        {"class III ", GLOBE_GAS_3},
        {"class II ", GLOBE_GAS_2},
        {"class IV ", GLOBE_GAS_4},
        {"class V ", GLOBE_GAS_5},
        {"class I ", GLOBE_GAS_1},
        {"gas giant", GLOBE_GAS_1},
        {"earth", GLOBE_EARTH},
        {"water world", GLOBE_WATER},
        {"ammonia", GLOBE_AMMONIA},
        {"metal rich", GLOBE_METAL_RICH},
        {"high metal", GLOBE_METAL},
        {"rocky ice", GLOBE_ROCKY_ICE},
        {"icy", GLOBE_ICY},
    };
    for (size_t i = 0; i < sizeof(looks) / sizeof(looks[0]); ++i)
        if (contains(type, looks[i].part)) return looks[i].kind;
    return GLOBE_ROCKY;
}

static uint16_t atmosphere_color(const char *atmosphere, globe_kind_t kind) {
    if (kind == GLOBE_EARTH || kind == GLOBE_WATER)
        return RGB565(110, 170, 255);
    if (contains(atmosphere, "ammonia")) return RGB565(230, 180, 110);
    if (contains(atmosphere, "sulphur")) return RGB565(230, 210, 100);
    if (contains(atmosphere, "carbon")) return RGB565(240, 190, 150);
    if (contains(atmosphere, "methane")) return RGB565(150, 220, 200);
    if (contains(atmosphere, "silicate") || contains(atmosphere, "metallic"))
        return RGB565(255, 120, 50);
    if (contains(atmosphere, "oxygen") || contains(atmosphere, "water"))
        return RGB565(140, 200, 255);
    if (contains(atmosphere, "neon")) return RGB565(255, 150, 130);
    return RGB565(170, 190, 230);
}

static uint32_t hash_text(const char *text) {
    uint32_t hash = 2166136261u;
    for (; *text; ++text) hash = (hash ^ (uint8_t)*text) * 16777619u;
    return hash;
}

static void choose_look(body_t *body, const char *system) {
    globe_style_t *look = &body->look;
    look->seed = hash_text(system) * 31u + hash_text(body->name);
    if (body->kind == BODY_STAR) {
        look->kind = star_class_look(body->star_class);
        look->color = body->color = star_class_color(body->star_class);
        if (look->kind == GLOBE_BLACK_HOLE) {
            look->ring_inner = 1.35f;
            look->ring_outer = 2.6f;
        } else {
            look->ring_inner = look->ring_outer = 0;
        }
        return;
    }
    body->color = globe_kind_color(look->kind);
    look->atmosphere = atmosphere_color(body->atmosphere, look->kind);
    if (look->kind == GLOBE_EARTH || look->kind == GLOBE_WATER) {
        look->haze = 26;
    } else if (look->kind >= GLOBE_GAS_1 && look->kind <= GLOBE_WATER_GIANT) {
        look->haze = 9;
        look->atmosphere = body->color;
    } else if (body->atmosphere[0]) {
        look->haze = contains(body->atmosphere, "thick") ? 28
                     : contains(body->atmosphere, "thin") ? 9 : 18;
    }
    /* Glowing cracks: molten by heat or by volcanoes of rock or metal. */
    look->lava = look->kind <= GLOBE_METAL_RICH &&
                 (body->temperature > 1000 ||
                  (body->volcanism[0] &&
                   (contains(body->volcanism, "magma") ||
                    contains(body->volcanism, "silicate") ||
                    contains(body->volcanism, "iron")) &&
                   !contains(body->volcanism, "water") &&
                   !contains(body->volcanism, "nitrogen") &&
                   !contains(body->volcanism, "methane") &&
                   !contains(body->volcanism, "ammonia")));
    if (body->temperature > 1000) body->color = RGB565(226, 100, 50);
}

static int element_index(const char *name) {
    for (int i = 0; i < ELEMENT_COUNT; ++i)
        if (strcasecmp(name, g_elements[i].name) == 0) return i;
    return -1;
}

static void add_material(body_t *body, const char *name, double percent) {
    int element = element_index(name);
    if (element < 0 || percent <= 0 ||
        body->material_count >= MAX_BODY_MATERIALS) return;
    int at = body->material_count++;
    while (at > 0 && body->materials[at - 1].percent < percent) {
        body->materials[at] = body->materials[at - 1];
        --at;
    }
    body->materials[at].element = (uint8_t)element;
    body->materials[at].percent = (float)percent;
}

static void parse_rings(json_t *json, body_t *body, double *inner,
                        double *outer) {
    char key[24], text[32];
    for (json_open(json, '['); json_item(json);) {
        double from = 0, to = 0;
        text[0] = 0;
        for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
            if (!strcmp(key, "InnerRad")) json_number(json, &from);
            else if (!strcmp(key, "OuterRad")) json_number(json, &to);
            else if (!strcmp(key, "RingClass")) json_string(json, text, sizeof(text));
            else json_skip(json);
        }
        if (to <= 0) continue;
        ++body->ring_count;
        if (*inner <= 0 || from < *inner) *inner = from;
        if (to > *outer) *outer = to;
        body->look.ring_kind = contains(text, "icy") ? 1
                               : contains(text, "metal") ? 2 : 0;
    }
}

static void parse_parents(json_t *json, body_t *body) {
    char key[16], type[16];
    for (json_open(json, '['); json_item(json);) {
        double id = -1;
        type[0] = 0;
        for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
            if (!strcmp(key, "Type")) json_string(json, type, sizeof(type));
            else if (!strcmp(key, "BodyID")) json_number(json, &id);
            else json_skip(json);
        }
        if (body->parent_id >= 0) continue;
        if (!strcmp(type, "Planet") || !strcmp(type, "Star")) {
            body->parent_id = (int)id;
            body->moon = type[0] == 'P';
        }
    }
}

static void parse_signals(json_t *json, body_t *body) {
    char key[24], type[48];
    for (json_open(json, '['); json_item(json);) {
        double count = 0;
        type[0] = 0;
        for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
            if (!strcmp(key, "Type")) json_string(json, type, sizeof(type));
            else if (!strcmp(key, "Count")) json_number(json, &count);
            else json_skip(json);
        }
        if (contains(type, "biological")) body->biological = (int)count;
        else if (contains(type, "geological")) body->geological = (int)count;
    }
}

/* The scan, with the names of EDDiscovery's class JournalScan. */
static void parse_scan(json_t *json, body_t *body) {
    char key[64];
    double number, ring_inner = 0, ring_outer = 0, mass_earths = 0;
    char planet_class[sizeof(body->type)] = "";
    char star_text[sizeof(body->type)] = "", planet_text[sizeof(body->type)] = "";
    bool flag;
    if (!json_open(json, '{')) {
        (void)json_key(json, key, sizeof(key));
        return;
    }
#define NUMBER(field, factor) \
    do { if (json_number(json, &number)) (field) = (float)(number * (factor)); } while (0)
#define FLAG(field) do { json_bool(json, &(field)); } while (0)
    while (json_key(json, key, sizeof(key))) {
        if (!strcmp(key, "DistanceFromArrivalLS")) NUMBER(body->distance_ls, 1);
        else if (!strcmp(key, "nRotationPeriod")) NUMBER(body->day, 1 / SECONDS_PER_DAY);
        else if (!strcmp(key, "nOrbitalPeriod")) NUMBER(body->year, 1 / SECONDS_PER_DAY);
        else if (!strcmp(key, "nSurfaceTemperature")) NUMBER(body->temperature, 1);
        else if (!strcmp(key, "nRadius")) NUMBER(body->radius_km, 0.001);
        else if (!strcmp(key, "nSurfaceGravity")) NUMBER(body->gravity, 1 / ONE_G);
        else if (!strcmp(key, "nSurfacePressure")) NUMBER(body->pressure, 1 / ONE_ATMOSPHERE);
        else if (!strcmp(key, "nAxialTilt")) NUMBER(body->look.roll, 1);
        else if (!strcmp(key, "nStellarMass")) NUMBER(body->mass, 1);
        else if (!strcmp(key, "nMassEM")) json_number(json, &mass_earths);
        else if (!strcmp(key, "nAge")) NUMBER(body->age, 1);
        else if (!strcmp(key, "StarType")) json_string(json, body->star_class, sizeof(body->star_class));
        else if (!strcmp(key, "StarTypeText")) json_string(json, star_text, sizeof(star_text));
        else if (!strcmp(key, "Luminosity")) json_string(json, body->luminosity, sizeof(body->luminosity));
        else if (!strcmp(key, "PlanetClass")) json_string(json, planet_class, sizeof(planet_class));
        else if (!strcmp(key, "PlanetTypeText")) json_string(json, planet_text, sizeof(planet_text));
        else if (!strcmp(key, "Atmosphere")) json_string(json, body->atmosphere, sizeof(body->atmosphere));
        else if (!strcmp(key, "Volcanism")) json_string(json, body->volcanism, sizeof(body->volcanism));
        else if (!strcmp(key, "nLandable") || !strcmp(key, "IsLandable")) FLAG(body->landable);
        else if (!strcmp(key, "Terraformable")) FLAG(body->terraformable);
        else if (!strcmp(key, "Mapped")) FLAG(body->mapped);
        else if (!strcmp(key, "WasDiscovered")) {
            if (json_bool(json, &flag)) body->undiscovered = !flag;
        } else if (!strcmp(key, "WasMapped")) {
            if (json_bool(json, &flag)) body->unmapped = !flag;
        } else if (!strcmp(key, "EstimatedValue")) {
            if (json_number(json, &number)) body->value = (int)number;
        } else if (!strcmp(key, "MaximumEstimatedValue")) {
            if (json_number(json, &number)) body->value_mapped = (int)number;
        } else if (!strcmp(key, "Materials")) {
            char name[24];
            for (json_open(json, '{'); json_key(json, name, sizeof(name));)
                if (json_number(json, &number)) add_material(body, name, number);
        } else if (!strcmp(key, "Rings")) {
            parse_rings(json, body, &ring_inner, &ring_outer);
        } else if (!strcmp(key, "Signals")) {
            parse_signals(json, body);
        } else if (!strcmp(key, "Parents")) {
            parse_parents(json, body);
        } else {
            json_skip(json);
        }
    }
#undef NUMBER
#undef FLAG
    if (!strcasecmp(body->atmosphere, "none") ||
        !strcasecmp(body->atmosphere, "no atmosphere")) body->atmosphere[0] = 0;
    if (!strcasecmp(body->volcanism, "none") ||
        !strcasecmp(body->volcanism, "no volcanism")) body->volcanism[0] = 0;
    if (body->star_class[0]) {
        body->kind = BODY_STAR;
        body->value_mapped = 0; /* only planets can be mapped */
        strlcpy(body->type, star_text[0] ? star_text : body->star_class,
                sizeof(body->type));
    } else if (planet_class[0]) {
        body->kind = BODY_PLANET;
        body->mass = (float)mass_earths;
        strlcpy(body->type, planet_text[0] ? planet_text : planet_class,
                sizeof(body->type));
        body->look.kind = planet_look(planet_class);
        if (ring_outer > 0 && body->radius_km > 0) {
            float radius = body->radius_km * 1000;
            /* Wide rings are squeezed to fit on the screen. */
            float inner = (float)ring_inner / radius;
            float outer = (float)ring_outer / radius;
            if (inner > 1.6f) inner = 1.6f;
            if (inner < 1.12f) inner = 1.12f;
            if (outer > 2.2f) outer = 2.2f;
            if (outer < inner + 0.25f) outer = inner + 0.25f;
            body->look.ring_inner = inner;
            body->look.ring_outer = outer;
        }
    }
    if (body->day < 0) body->day = -body->day;
}

/* "Wolf 953 A 1" in Wolf 953 is A 1. */
static void shorten_name(char *name, size_t capacity, const char *system) {
    size_t length = strlen(system);
    if (length && strncasecmp(name, system, length) == 0 && name[length] == ' ')
        memmove(name, name + length + 1, strlen(name + length + 1) + 1);
    (void)capacity;
}

/* Before the scan arrives, the target of the jump tells the class. */
static void add_known_star(system_info_t *info) {
    const char *star_class = info->star_class[0] ? info->star_class : "?";
    const body_t *star = system_info_main_star(info);
    if (star && (!star->class_only || star_class[0] == '?')) return;
    /* EDDiscovery may list it already, without a scan. */
    int index = 0;
    while (index < info->body_count &&
           strcmp(info->bodies[index].name, info->name) &&
           strcmp(info->bodies[index].name, "A")) ++index;
    if (index >= MAX_BODIES ||
        (index == info->body_count && star_class[0] == '?')) return;
    int id = index < info->body_count ? info->bodies[index].id : -1;
    if (index == info->body_count) ++info->body_count;
    body_t *body = &info->bodies[index];
    memset(body, 0, sizeof(*body));
    body->kind = BODY_STAR;
    body->class_only = true;
    body->id = id;
    body->parent_id = -1;
    strlcpy(body->name, info->name, sizeof(body->name));
    if (star_class[0] == '?') strcpy(body->type, "Star, class unknown");
    else snprintf(body->type, sizeof(body->type), "%s class star", star_class);
    strcpy(body->star_class, star_class);
    choose_look(body, info->name);
}

static bool parse_scan_data(system_info_t *info, json_t *json) {
    char key[32];
    int count = 0;
    while (json_key(json, key, sizeof(key))) {
        if (strcmp(key, "Bodies")) {
            json_skip(json);
            continue;
        }
        for (json_open(json, '['); json_item(json);) {
            body_t extra;
            body_t *body = count < MAX_BODIES ? &info->bodies[count] : &extra;
            memset(body, 0, sizeof(*body));
            body->id = body->parent_id = -1;
            char type[32] = "", name[80] = "";
            for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
                double number;
                if (!strcmp(key, "NodeType")) {
                    json_string(json, type, sizeof(type));
                } else if (!strcmp(key, "FullName")) {
                    json_string(json, name, sizeof(name));
                } else if (!strcmp(key, "BodyID")) {
                    if (json_number(json, &number)) body->id = (int)number;
                } else if (!strcmp(key, "Scan")) {
                    parse_scan(json, body);
                } else {
                    json_skip(json);
                }
            }
            /* Belts, rings and barycenters are no places to look at. */
            if (body->kind == BODY_UNKNOWN &&
                (contains(type, "belt") || contains(type, "ring") ||
                 contains(type, "bary") || contains(type, "cluster") ||
                 contains(type, "asteroid") || contains(type, "signal") ||
                 contains(type, "station") || contains(type, "system") ||
                 contains(name, " belt ") || contains(name, " ring") ||
                 !name[0] || body->id < 0)) continue;
            shorten_name(name, sizeof(name), info->name);
            strlcpy(body->name, name, sizeof(body->name));
            if (body->kind == BODY_UNKNOWN) {
                strcpy(body->type, "Not scanned");
                body->look.kind = GLOBE_ROCKY;
                body->color = RGB565(110, 110, 110);
            } else {
                choose_look(body, info->name);
            }
            if (count < MAX_BODIES) ++count;
        }
    }
    if (json->failed) return false;
    info->body_count = count;
    add_known_star(info);
    ++info->scan_generation;
    ++info->scan_answers;
    return true;
}

/* ---- Other messages ----------------------------------------------------- */

/* Finds the number of bodies in "Progress: 100,0%, Bodies: 12, Others: 3". It
 * is the second number in every language. */
static int second_number(const char *text) {
    for (int numbers = 0; *text; ++text) {
        if (!isdigit((unsigned char)*text)) continue;
        int value = atoi(text);
        if (++numbers == 2) return value;
        while (isdigit((unsigned char)text[1]) ||
               ((text[1] == '.' || text[1] == ',') &&
                isdigit((unsigned char)text[2]))) ++text;
    }
    return 0;
}

static bool ends_with(const char *text, const char *end) {
    size_t length = strlen(text), size = strlen(end);
    return size && length >= size && !strcmp(text + length - size, end);
}

/* The scan only counts: the game names bodies when they are scanned. */
static void count_bodies(system_info_t *info) {
    bool honked = ends_with(info->honk_text, info->name);
    bool completed = ends_with(info->all_found_text, info->name);
    info->expected_bodies = honked      ? second_number(info->honk_text)
                            : completed ? atoi(info->all_found_text) : 0;
    /* "Progress: 100,0%, ..." */
    const char *progress = info->honk_text;
    while (*progress && !isdigit((unsigned char)*progress)) ++progress;
    info->all_found = completed || (honked && atoi(progress) >= 100);
}

/* Fleet carriers end with an ID like "K2K-N9M", squadron carriers with a tag. */
static bool is_carrier(const char *name) {
    size_t length = strlen(name);
    if (strstr(name, " | ")) return true;
    if (length < 7 || (length > 7 && name[length - 8] != ' ')) return false;
    for (const char *c = name + length - 7; *c; ++c)
        if (c == name + length - 4 ? *c != '-'
                                   : !isdigit((unsigned char)*c) &&
                                     !isupper((unsigned char)*c)) return false;
    return true;
}

/* False for signals that disappear after some minutes. */
static bool place_kind(const char *name, place_kind_t *kind) {
    static const char *const temporary[] = {
        "emissions", "convoy", "weapons fire", "distress", "aftermath",
        "unidentified", "wreckage",
    };
    for (size_t i = 0; i < sizeof(temporary) / sizeof(temporary[0]); ++i)
        if (contains(name, temporary[i])) return false;
    *kind = contains(name, "resource extraction") ? PLACE_MINING
            : contains(name, "conflict zone")     ? PLACE_CONFLICT
            : contains(name, " beacon")           ? PLACE_BEACON
            : contains(name, "-class ") || contains(name, " class ")
                ? PLACE_MEGASHIP
            : is_carrier(name) ? PLACE_CARRIER : PLACE_OTHER;
    return true;
}

/* Returns its index if it was not known, or else -1. */
static int add_place(system_info_t *info, place_kind_t kind, const char *name,
                     int count) {
    for (int i = 0; i < info->place_count; ++i) {
        place_t *place = &info->places[i];
        if (strcasecmp(place->name, name)) continue;
        if (count > place->count) place->count = count;
        if (kind == PLACE_STATION) place->kind = kind;
        return -1;
    }
    if (info->place_count >= MAX_PLACES) return -1;
    place_t *place = &info->places[info->place_count];
    place->kind = kind;
    place->count = count;
    strlcpy(place->name, name, sizeof(place->name));
    return info->place_count++;
}

/* The next part of "A, B, C"; returns false at the end. */
static bool next_part(const char **text, char *part, size_t capacity) {
    if (!**text) return false;
    const char *end = strstr(*text, ", ");
    size_t length = end ? (size_t)(end - *text) : strlen(*text);
    size_t copied = length < capacity ? length : capacity - 1;
    memcpy(part, *text, copied);
    part[copied] = 0;
    *text += length + (end ? 2 : 0);
    return true;
}

/* "Station: Eden City", "Nav Beacon", "Weapons fire, Threat Level: 1, ..." or
 * "Detected 3 signals, Smeaton Port, Conflict Zone [Low Intensity], ..." */
static void read_places(system_info_t *info, const char *text, bool live) {
    static const char STATION[] = "Station: ";
    char name[sizeof(info->places[0].name)];
    const char *all = text;
    bool list = !strncmp(text, "Detected ", 9) && isdigit((unsigned char)text[9]);
    if (list) {
        int count = atoi(text + 9);
        if (count > info->signal_count) info->signal_count = count;
        (void)next_part(&text, name, sizeof(name));
        all = text;
    } else if (strstr(text, "Threat Level: ")) {
        return;
    }
    int found = -1, count = 0;
    while (next_part(&text, name, sizeof(name))) {
        place_kind_t kind = PLACE_STATION;
        bool station = !strncmp(name, STATION, sizeof(STATION) - 1);
        if (station)
            memmove(name, name + sizeof(STATION) - 1,
                    strlen(name) - sizeof(STATION) + 2);
        if ((station && is_carrier(name)) || !station) {
            if (!place_kind(name, &kind)) continue;
        }
        /* "Faction: ..." and the like are details of a single signal. */
        if (!name[0] || strstr(name, ": ")) continue;
        int same = 0;
        char other[sizeof(name)];
        for (const char *rest = all; next_part(&rest, other, sizeof(other));)
            if (!strcmp(other, name)) ++same;
        int index = add_place(info, kind, name, same ? same : 1);
        if (index >= 0 && kind <= PLACE_OTHER) {
            found = index;
            ++count;
        }
        if (!list) break;
    }
    if (live && count == 1) {
        info->new_place = found;
        ++info->place_news;
    }
}

/* Skips "@ Njikan: " if it is there; NULL if that is another system. */
static const char *signals_here(const system_info_t *info, const char *text,
                                bool *named) {
    *named = !strncmp(text, "@ ", 2);
    if (!*named) return text;
    size_t length = strlen(info->name);
    return length && !strncmp(text + 2, info->name, length) &&
                   !strncmp(text + 2 + length, ": ", 2)
               ? text + 4 + length : NULL;
}

/* A carrier has only its ID here, but a name in the list of signals. */
static void add_docked_station(system_info_t *info) {
    if (info->station[0] && !is_carrier(info->station))
        (void)add_place(info, PLACE_STATION, info->station, 1);
}

static void clear_system(system_info_t *info) {
    info->signal_count = info->place_count = 0;
    bool named;
    const char *signals = signals_here(info, info->early_signals, &named);
    if (signals && named) read_places(info, signals, false);
    add_docked_station(info);
    info->body_count = 0;
    info->scan_answers = 0;
    count_bodies(info);
    add_known_star(info);
    ++info->scan_generation;
}

/* Reads "Hyperspace To Njikan, Orange K class star" if it is about system. */
static bool started_to(const system_info_t *info, const char *system,
                       char *star_class, size_t capacity) {
    const char *text = info->start_text;
    const char *end = strstr(text, " class ");
    if (!system[0] || !end || !strstr(text, system)) return false;
    const char *start = end;
    while (start > text && start[-1] != ' ') --start;
    size_t length = (size_t)(end - start);
    if (!length || length >= capacity) return false;
    memcpy(star_class, start, length);
    star_class[length] = 0;
    return true;
}

static message_result_t parse_status(system_info_t *info, json_t *json) {
    char key[32], name[sizeof(info->name)] = "";
    double number;
    bool jumping = false;
    char next_name[sizeof(info->next_name)] = "";
    info->station[0] = info->station_faction[0] = 0;
    while (json_key(json, key, sizeof(key))) {
        if (!strcmp(key, "SystemData")) {
            for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
                if (!strcmp(key, "System")) json_string(json, name, sizeof(name));
                else if (!strcmp(key, "VisitCount")) {
                    if (json_number(json, &number)) info->visits = (int)number;
                } else json_skip(json);
            }
        } else if (!strcmp(key, "EDDB")) {
            for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
                if (!strcmp(key, "State")) json_string(json, info->faction_state, sizeof(info->faction_state));
                else if (!strcmp(key, "Allegiance")) json_string(json, info->allegiance, sizeof(info->allegiance));
                else if (!strcmp(key, "Gov")) json_string(json, info->government, sizeof(info->government));
                else if (!strcmp(key, "Economy")) json_string(json, info->economy, sizeof(info->economy));
                else if (!strcmp(key, "Faction")) json_string(json, info->faction, sizeof(info->faction));
                else if (!strcmp(key, "Security")) json_string(json, info->security, sizeof(info->security));
                else json_skip(json);
            }
        } else if (!strcmp(key, "StationName")) {
            json_string(json, info->station, sizeof(info->station));
        } else if (!strcmp(key, "StationFaction")) {
            json_string(json, info->station_faction, sizeof(info->station_faction));
        } else if (!strcmp(key, "SolDist")) {
            json_string(json, info->sol_distance, sizeof(info->sol_distance));
            /* EDDiscovery writes numbers in the style of the PC. */
            char *comma = strchr(info->sol_distance, ',');
            if (comma) *comma = '.';
        } else if (!strcmp(key, "Commander")) {
            json_string(json, info->commander, sizeof(info->commander));
        } else if (!strcmp(key, "InFSDJumpSequence")) {
            json_bool(json, &jumping);
        } else if (!strcmp(key, "FSDJumpNextSystemName")) {
            json_string(json, next_name, sizeof(next_name));
        } else {
            json_skip(json);
        }
    }
    if (json->failed) return MESSAGE_OTHER;
    info->jumping = jumping;
    if (next_name[0] && strcmp(next_name, info->next_name)) {
        strcpy(info->next_name, next_name);
        info->next_class[0] = 0;
    }
    if (!info->next_class[0])
        started_to(info, info->next_name, info->next_class,
                   sizeof(info->next_class));
    if (!name[0] || !strcmp(name, info->name)) {
        add_docked_station(info);
        return MESSAGE_APPLIED;
    }
    strcpy(info->name, name);
    info->star_class[0] = 0;
    if (!strcmp(info->next_name, name))
        strcpy(info->star_class, info->next_class);
    if (!info->star_class[0])
        started_to(info, name, info->star_class, sizeof(info->star_class));
    clear_system(info);
    return MESSAGE_NEW_SYSTEM;
}

static message_result_t parse_ui_event(system_info_t *info, json_t *json) {
    char key[32];
    double number;
    bool route = false;
    message_result_t result = MESSAGE_OTHER;
    while (json_key(json, key, sizeof(key))) {
        if (strcmp(key, "data")) {
            json_skip(json);
            continue;
        }
        for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
            if (!strcmp(key, "EventTypeID")) {
                char type[24] = "";
                json_string(json, type, sizeof(type));
                if (!strcmp(type, "NavRouteClear")) {
                    info->jumps_left = -1;
                    info->next_name[0] = info->next_class[0] = 0;
                    result = MESSAGE_APPLIED;
                }
            } else if (!strcmp(key, "FSDTarget")) {
                for (json_open(json, '{'); json_key(json, key, sizeof(key));) {
                    route = true;
                    if (!strcmp(key, "StarSystem")) json_string(json, info->next_name, sizeof(info->next_name));
                    else if (!strcmp(key, "StarClass")) json_string(json, info->next_class, sizeof(info->next_class));
                    else if (!strcmp(key, "RemainingJumpsInRoute")) {
                        if (json_number(json, &number)) info->jumps_left = (int)number;
                    } else json_skip(json);
                }
            } else {
                json_skip(json);
            }
        }
    }
    return route ? MESSAGE_APPLIED : result;
}

/* Copies the value of "Label: value, Other label: value". A value may contain
 * commas, so it ends at the last one before the next label. */
static bool labeled(const char *text, const char *label, char *value,
                    size_t capacity) {
    value[0] = 0;
    const char *start = strstr(text, label);
    if (!start) return false;
    start += strlen(label);
    const char *end = start + strlen(start);
    const char *next = strstr(start, ": ");
    if (next) {
        for (end = next; end > start; --end)
            if ((end[0] == ',' && end[1] == ' ') ||
                (end[0] == ' ' && end[1] == ' ')) break;
    }
    size_t length = (size_t)(end - start);
    if (length >= capacity) length = capacity - 1;
    memcpy(value, start, length);
    value[length] = 0;
    return length > 0;
}

static void parse_jump(system_info_t *info, const char *summary,
                       const char *text) {
    char number[32];
    memset(&info->jump, 0, sizeof(info->jump));
    strlcpy(info->jump.summary, summary, sizeof(info->jump.summary));
    if (labeled(text, "Population: ", number, sizeof(number)))
        info->jump.population = atoll(number);
    labeled(text, " Power: ", info->jump.power, sizeof(info->jump.power));
    labeled(text, "Power play State: ", info->jump.power_state,
            sizeof(info->jump.power_state));
    labeled(text, "Power play Powers: ", info->jump.powers,
            sizeof(info->jump.powers));
    if (labeled(text, "Power Control Progress: ", number, sizeof(number))) {
        char *comma = strchr(number, ',');
        if (comma) *comma = '.';
        info->jump.control = strtof(number, NULL);
    }
    if (labeled(text, "Power Reinforcement: ", number, sizeof(number)))
        info->jump.reinforcement = atoi(number);
    if (labeled(text, "Power Undermining: ", number, sizeof(number)))
        info->jump.undermining = atoi(number);
}

/* Rows are [icon, time, summary, text, note], newest first. */
static message_result_t parse_journal(system_info_t *info, json_t *json,
                                      bool live) {
    char key[16];
    static char text[700]; /* only one message is read at a time */
    int jumps = 0;
    bool changed = false, scanned = false, started = false;
    while (json_key(json, key, sizeof(key))) {
        if (strcmp(key, "rows")) {
            json_skip(json);
            continue;
        }
        for (json_open(json, '['); json_item(json);) {
            char type[40] = "", summary[sizeof(info->jump.summary)] = "";
            int column = 0;
            text[0] = 0;
            for (json_open(json, '['); json_item(json); ++column) {
                if (column == 0) json_string(json, type, sizeof(type));
                else if (column == 2) json_string(json, summary, sizeof(summary));
                else if (column == 3) json_string(json, text, sizeof(text));
                else json_skip(json);
            }
            if (!strcmp(type, "Journal.FSDJump")) {
                if (jumps++ == 0) {
                    parse_jump(info, summary, text);
                    changed = true;
                }
            } else if (!strcmp(type, "Journal.FSSSignalDiscovered") &&
                       jumps <= 1) {
                /* Those from before the jump have the name of the system. */
                bool named;
                const char *signals = signals_here(info, text, &named);
                if (signals && (named || !jumps)) {
                    read_places(info, signals, live);
                    changed = true;
                } else if (!signals && live) {
                    strlcpy(info->early_signals, text,
                            sizeof(info->early_signals));
                }
            } else if (!strcmp(type, "Journal.FSSDiscoveryScan") && !jumps &&
                       !scanned) {
                /* "..., @ Njikan" */
                scanned = true;
                /* May arrive before the name of the system */
                strlcpy(info->honk_text, text, sizeof(info->honk_text));
                count_bodies(info);
                changed = true;
            } else if (!strcmp(type, "Journal.FSSAllBodiesFound") && !jumps) {
                strlcpy(info->all_found_text, text,
                        sizeof(info->all_found_text));
                count_bodies(info);
                changed = true;
            } else if (!strcmp(type, "Journal.StartJump") && !started &&
                       strstr(text, " class ")) { /* not to supercruise */
                started = true;
                strlcpy(info->start_text, text, sizeof(info->start_text));
                if (!info->star_class[0] &&
                    started_to(info, info->name, info->star_class,
                               sizeof(info->star_class))) {
                    add_known_star(info);
                    ++info->scan_generation;
                }
                changed = true;
            }
        }
    }
    return changed ? MESSAGE_APPLIED : MESSAGE_OTHER;
}

void system_info_init(system_info_t *info) {
    memset(info, 0, sizeof(*info));
    info->jumps_left = -1;
}

message_result_t system_info_handle_json(system_info_t *info, const char *text,
                                         size_t length) {
    json_t json;
    char key[32], type[32] = "";
    json_begin(&json, text, length);
    /* The type is always the first member. */
    if (!json_open(&json, '{') || !json_key(&json, key, sizeof(key)) ||
        strcmp(key, "responsetype") ||
        !json_string(&json, type, sizeof(type))) return MESSAGE_OTHER;

    message_result_t result = MESSAGE_OTHER;
    if (!strcmp(type, "status"))
        result = parse_status(info, &json);
    else if (!strcmp(type, "scandata"))
        result = parse_scan_data(info, &json) ? MESSAGE_APPLIED : MESSAGE_OTHER;
    else if (!strcmp(type, "scandatachanged"))
        return MESSAGE_SCAN_CHANGED;
    else if (!strcmp(type, "genericui"))
        result = parse_ui_event(info, &json);
    else if (!strncmp(type, "journal", 7))
        result = parse_journal(info, &json, !strcmp(type, "journalpush"));
    if (result != MESSAGE_OTHER) ++info->generation;
    return result;
}

bool system_info_politics(const system_info_t *info) {
    return ends_with(info->jump.summary, info->name);
}

int system_info_missing(const system_info_t *info) {
    int missing = info->expected_bodies - info->body_count;
    return missing > 0 ? missing : 0;
}

beacon_t system_info_nav_beacon(const system_info_t *info) {
    for (int i = 0; i < info->place_count; ++i)
        if (contains(info->places[i].name, "nav beacon") ||
            contains(info->places[i].name, "navigation beacon"))
            return BEACON_PRESENT;
    return !info->place_count && info->signal_count ? BEACON_UNKNOWN
                                                    : BEACON_NONE;
}

int system_info_find_body(const system_info_t *info, int id) {
    for (int i = 0; id >= 0 && i < info->body_count; ++i)
        if (info->bodies[i].id == id) return i;
    return -1;
}

const body_t *system_info_main_star(const system_info_t *info) {
    const body_t *best = NULL;
    for (int i = 0; i < info->body_count; ++i) {
        const body_t *body = &info->bodies[i];
        if (body->kind == BODY_STAR &&
            (!best || body->distance_ls < best->distance_ls)) best = body;
    }
    return best;
}
