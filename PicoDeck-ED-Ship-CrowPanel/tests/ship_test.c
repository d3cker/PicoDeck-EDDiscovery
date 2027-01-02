/* Synthetic messages only. The player's journal and commander are private. */
#include <assert.h>
#include <math.h>
#include <string.h>

#include "ship.h"

static ship_t s_ship;
static loadout_t s_map;

static event_t feed(const char *text) {
    return ship_message(&s_ship, &s_map, text, strlen(text));
}

#define CELL(left, top, right, bottom, text) \
    "{\"left\":" #left ",\"top\":" #top ",\"right\":" #right \
    ",\"bottom\":" #bottom ",\"text\":\"" text "\"}"

static void modules(void) {
    const char *map = "{\"responsetype\":\"moduledisplayobjects\","
        "\"objectlist\":["
        CELL(4, 8, 304, 56, "2F\\r\\nMount:G\\nDPS:7,5/s\\nPower Draw:1MW") ","
        CELL(5, 9, 21, 21, "Power on") ","
        CELL(320, 8, 620, 56, "Kinetic Resistance:-20%\\nMass:0t") ","
        CELL(320, 64, 620, 112, "3B\\nPower Gen:15,50MW") ","
        CELL(320, 176, 620, 224, "4A\\nMax Fuel Per Jump:2t\\nOpt Mass:500t\\n"
             "Linear Constant:20\\nPower Constant:2\\nPower Draw:0.5MW") ","
        CELL(636, 8, 936, 56, "3E\\nSize:8t") ","
        CELL(636, 64, 936, 112, "4C\\nCabin Class:B\\nPassengers:6") ","
        CELL(636, 120, 936, 168, "3C\\nSize:8t") ","
        CELL(952, 120, 1252, 168, "0I\\nMount:T\\nDPS:2/s\\nPower Draw:0.25MW")
        "]}";
    assert(ship_message(&s_ship, NULL, map, strlen(map)) == IGNORE);
    assert(feed(map) == MAP);
    assert(s_map.count == 8 && s_map.groups[HARDPOINT] == 1);
    assert(s_map.dps == 7.5 && s_map.groups[UTILITY] == 1);
    assert(!strcmp(module_name(&s_map.modules[0]), "Gimballed"));
    assert(s_map.armour == 1 && s_map.modules[1].grade[0] == 0);
    assert(module_number(&s_map.modules[1], "Kinetic Resistance") == -20);
    assert(s_map.plant == 2 && s_map.generation == 15.5);
    assert(s_map.total_draw == 1.75 && s_map.draw[CORE] == 0.5);
    assert(s_map.fsd == 3 && !strcmp(s_map.modules[3].grade, "4A"));
    assert(s_map.racks == 1 && s_map.modules[6].kind == TANK);
    assert(s_map.cabins == 1 && s_map.seats == 6);
    assert(!strcmp(cabin_class(&s_map.modules[5]), "Business"));
}

static void estimates(void) {
    assert(feed("{\"responsetype\":\"status\",\"Ship\":{\"Ship\":\"AA Test\","
                "\"Fuel\":16,\"TankSize\":\"24\",\"Range\":\"25,00ly\","
                "\"CurrentBoost\":1,\"Cargo\":\"4/8\"}}") == NEW_SHIP);
    performance_t p = ship_performance(&s_ship, &s_map);
    assert(p.mass == 200 && p.dry_mass == 180);
    assert(fabs(p.max_jump - 5000.0 / 182) < 0.0001);
    assert(fabs(p.laden_jump - 5000.0 / 212) < 0.0001);
    s_ship.boost = 2;
    assert(isnan(ship_performance(&s_ship, &s_map).mass));
    s_ship.boost = 1;
    s_ship.fuel = 1;
    assert(isnan(ship_performance(&s_ship, &s_map).max_jump));
    s_ship.fuel = 16;
    s_map.partial = true;
    assert(isnan(ship_performance(&s_ship, &s_map).mass));
    s_map.partial = false;
}

static void events(void) {
    assert(feed("{\"responsetype\":\"journalrequest\",\"rows\":["
                "[\"Journal.Loadout\",\"\",\"\",\"Ship: Test, Ident: AA, "
                "Hull Health: 94,5%, Rebuy: 123\\u00a0456 cr\",\"\"]]}") == JOURNAL);
    assert(s_ship.hull_health == 94.5 && s_ship.rebuy == 123456);
    assert(feed("{\"responsetype\":\"moduleschanged\"}") == REFIT);
    assert(feed("{\"responsetype\":\"indicatorpush\",\"ShipType\":\"MainShip\","
                "\"LowFuel\":true}") == INDICATOR && s_ship.low_fuel);
    assert(feed("{\"responsetype\":\"indicator\",\"ShipType\":\"None\","
                "\"LowFuel\":true}") == INDICATOR && !s_ship.low_fuel);
    assert(feed("{\"responsetype\":\"status\",\"Ship\":") == IGNORE);
    assert(!strcmp(s_ship.name, "AA Test"));
    assert(feed("{\"responsetype\":\"status\",\"Ship\":{\"Ship\":\"ZZ Other\","
                "\"Fuel\":null,\"Range\":\"-\"}}") == NEW_SHIP);
    assert(isnan(s_ship.hull_health) && isnan(s_ship.rebuy));
    assert(isnan(s_ship.fuel) && isnan(s_ship.range));
    assert(isnan(ship_performance(&s_ship, &s_map).mass));
}

int main(void) {
    ship_init(&s_ship);
    modules();
    estimates();
    events();
    return 0;
}
