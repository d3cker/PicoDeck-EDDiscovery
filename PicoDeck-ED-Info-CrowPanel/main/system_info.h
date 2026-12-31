#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "globe.h"

/* What EDDiscovery knows about the current star system. */

#define MAX_BODIES 200
#define MAX_BODY_MATERIALS 14
#define ELEMENT_COUNT 28
#define MAX_PLACES 48

typedef struct {
    const char *name;
    const char *symbol;
    uint8_t grade; /* 1 (common) to 4 (rare) */
} element_t;
extern const element_t g_elements[ELEMENT_COUNT];

typedef enum {
    BODY_UNKNOWN = 0, /* exists, but was not scanned */
    BODY_STAR,
    BODY_PLANET,
} body_kind_t;

typedef struct {
    body_kind_t kind;
    int id;
    int parent_id;       /* closest parent that is no barycenter, or -1 */
    bool moon;
    char name[36];       /* without the system name */
    char type[44];
    char star_class[8];  /* like K, M, DA, N */
    char luminosity[8];
    char atmosphere[44];
    char volcanism[44];
    globe_style_t look;  /* without radius */
    uint16_t color;

    float distance_ls;
    float gravity;       /* g */
    float temperature;   /* K */
    float pressure;      /* atmospheres */
    float radius_km;
    float mass;          /* earths, or suns for a star */
    float day;           /* rotation in days */
    float year;          /* orbit in days */
    float age;           /* million years */

    bool landable;
    bool terraformable;
    bool mapped;
    bool undiscovered;   /* nobody scanned it before */
    bool unmapped;       /* nobody mapped it before */
    bool class_only;     /* a star of which only the class is known */
    int ring_count;
    int biological;      /* signals on the surface */
    int geological;
    int value;           /* credits now */
    int value_mapped;    /* credits after mapping it, if known */

    int material_count;  /* most frequent first */
    struct {
        uint8_t element;
        float percent;
    } materials[MAX_BODY_MATERIALS];
} body_t;

/* Signals that stay where they are, in the order of their importance. */
typedef enum {
    PLACE_STATION = 0,
    PLACE_OTHER,     /* station or installation; a list does not tell which */
    PLACE_MEGASHIP,
    PLACE_BEACON,
    PLACE_CARRIER,
    PLACE_MINING,
    PLACE_CONFLICT,
    PLACE_KIND_COUNT,
} place_kind_t;

typedef struct {
    place_kind_t kind;
    int count;       /* for those that share a name */
    char name[44];
} place_t;

typedef struct {
    uint32_t generation; /* changes with every new message */

    char name[48];
    char faction[64];
    char faction_state[24];
    char allegiance[24];
    char government[24];
    char economy[24];
    char security[24];
    char sol_distance[16];
    int visits;
    char commander[32];
    char station[48];
    char station_faction[64];
    char star_class[8];    /* of the star that the ship arrived at */
    int expected_bodies;   /* from the discovery scan, 0 if unknown */
    bool all_found;        /* the FSS scanner has nothing left to find */

    /* From the journal entry of the jump into a system. It can arrive before
     * the rest of the data; system_info_politics() checks that it fits. */
    struct {
        char summary[64];  /* "Jump to <system>" */
        int64_t population;
        char power[32];
        char power_state[24];
        char powers[128];  /* everyone who is interested */
        float control;     /* 0 to 1 */
        int reinforcement;
        int undermining;
    } jump;

    /* Text of the last StartJump: name and class of its target */
    char start_text[96];
    /* Text of the last discovery scan: number of bodies and system */
    char honk_text[128];
    /* "12 @ Njikan", when the FSS scanner found the last one */
    char all_found_text[64];
    /* Signals of the next system: they are reported before the arrival. */
    char early_signals[700];
    int signal_count;      /* EDDiscovery leaves out the names if it is high */
    int place_count;
    place_t places[MAX_PLACES];
    uint32_t place_news;   /* counts stations that were found just now */
    int new_place;         /* the last one of them */
    /* The way to the next system */
    bool jumping;          /* between StartJump and arrival */
    char next_name[48];
    char next_class[8];
    int jumps_left;        /* -1 without a route */

    uint32_t scan_generation;
    uint32_t scan_answers; /* lists of bodies received for this system */
    int body_count;
    body_t bodies[MAX_BODIES];
} system_info_t;

typedef enum {
    MESSAGE_OTHER = 0,
    MESSAGE_APPLIED,
    MESSAGE_NEW_SYSTEM,    /* applied; ask for the bodies */
    MESSAGE_SCAN_CHANGED,  /* ask for the bodies again */
} message_result_t;

void system_info_init(system_info_t *info);
message_result_t system_info_handle_json(system_info_t *info, const char *json,
                                         size_t length);

/* True if info->jump belongs to the current system. */
bool system_info_politics(const system_info_t *info);
/* Bodies that the discovery scan counted, but of which nothing is known. */
int system_info_missing(const system_info_t *info);
/* A nav beacon has the data of all bodies. BEACON_UNKNOWN: EDDiscovery did not
 * name the signals of this system. */
typedef enum { BEACON_NONE = 0, BEACON_UNKNOWN, BEACON_PRESENT } beacon_t;
beacon_t system_info_nav_beacon(const system_info_t *info);
/* -1 if there is none. */
int system_info_find_body(const system_info_t *info, int id);
const body_t *system_info_main_star(const system_info_t *info);
/* Color and look of a star class such as "K" or "DA". */
uint16_t star_class_color(const char *star_class);
globe_kind_t star_class_look(const char *star_class);
/* Ships can refuel at stars of the classes K, G, B, F, O, A, and M. */
bool star_class_scoopable(const char *star_class);
