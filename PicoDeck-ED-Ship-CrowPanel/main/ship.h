#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_MODULES 64
#define MAX_FIELDS 56

typedef enum {
    HARDPOINT, CORE, OPTIONAL, UTILITY, GROUPS
} group_t;

typedef enum {
    OTHER, ARMOUR, PLANT, ENGINES, DRIVE, LIFE, DISTRIBUTOR, SENSOR,
    TANK, RACK, CABIN, SHIELD, SCOOP, HANGAR, BOOSTER, HATCH, WEAPON
} kind_t;

typedef struct {
    int x, y, width, height; /* coordinates in the module map */
    group_t group;
    kind_t kind;
    char grade[5]; /* e.g. 5A */
    char text[2048];
    int fields;
    uint16_t offset[MAX_FIELDS]; /* lines within text */
} module_t;

typedef struct {
    module_t modules[MAX_MODULES];
    int count, groups[GROUPS];
    int fsd, plant, armour;
    int racks, cabins, seats;
    double mass, generation, draw[GROUPS], total_draw, dps;
    bool partial;
} loadout_t;

typedef struct {
    char name[96];
    double fuel, tank, range, boost, cargo, capacity;
    double hull_health, rebuy;
    bool low_fuel, hot, danger, in_game;
} ship_t;

typedef struct {
    double mass, dry_mass, max_jump, laden_jump;
} performance_t;

typedef enum {
    IGNORE, STATUS, INDICATOR, JOURNAL, REFIT, NEW_SHIP, MAP
} event_t;

void ship_init(ship_t *ship);
/* When map is NULL, ignore module maps requested by other clients. */
event_t ship_message(ship_t *ship, loadout_t *map, const char *text, size_t size);
const char *module_field(const module_t *module, const char *name);
double module_number(const module_t *module, const char *name);
const char *module_name(const module_t *module);
const char *cabin_class(const module_t *module);
performance_t ship_performance(const ship_t *ship, const loadout_t *map);
