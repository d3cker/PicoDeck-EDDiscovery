#include "quips.h"

#include <string.h>

#include "fx.h"

#define PICK(seed, ...) \
    pick((seed), (const char *const[]){__VA_ARGS__}, \
         sizeof((const char *const[]){__VA_ARGS__}) / sizeof(char *))

static const char *pick(uint32_t seed, const char *const *lines, size_t count) {
    return lines[fx_hash(seed + 11u) % count];
}

static const char *star_quip(const body_t *body, uint32_t seed) {
    const char *type = body->star_class;
    if (body->look.kind == GLOBE_BLACK_HOLE)
        return PICK(seed, "It is not a hole. It is a very strict host.",
                    "No light, no refunds.",
                    "Please keep your arms inside of the event horizon.");
    if (type[0] == 'N')
        return PICK(seed, "Free jump boost. The hull pays for it.",
                    "A teaspoon of this weighs more than your cargo.",
                    "Spins faster than your excuses for being late.");
    if (type[0] == 'D')
        return PICK(seed, "Small, hot, and angry. Mind the cone.",
                    "Retired star. Still bites.");
    if (type[0] == 'W')
        return PICK(seed, "This one is losing its temper. And its outer layers.");
    if (type[0] == 'L' || type[0] == 'T' || type[0] == 'Y')
        return PICK(seed, "A star that never made it. Do not mention it.",
                    "Brown dwarf. The fuel scoop shrugs.",
                    "Warm enough for tea, not for scooping.");
    if (star_class_scoopable(type))
        return PICK(seed, "Fuel is free here. Tan included.",
                    "Scoop wisely. Marshmallows sold separately.",
                    "Fill her up. No card needed.",
                    "Looks close enough. It always looks close enough.");
    return PICK(seed, "Unusual star. Do not lick it.",
                "No fuel here. Hope you did the maths.");
}

const char *quip_for_body(const body_t *body) {
    uint32_t seed = body->look.seed;
    if (body->kind == BODY_UNKNOWN)
        return "I have no idea what this is. Go and scan it.";
    if (body->kind == BODY_STAR) return star_quip(body, seed);

    switch (body->look.kind) {
    case GLOBE_EARTH:
        return PICK(seed, "Breathable air! Quick, tell nobody.",
                    "Beaches, clouds, taxes. Feels like home.",
                    "Ten out of ten. Would terraform again.");
    case GLOBE_WATER:
        return PICK(seed, "Bring a towel. And a boat.",
                    "Great surf, no beach.",
                    "All ocean. The parking is terrible.");
    case GLOBE_AMMONIA:
        return PICK(seed, "Smells like a hospital. Worth a fortune.",
                    "Life, but not as your nose knows it.");
    case GLOBE_GAS_WATER_LIFE:
    case GLOBE_GAS_AMMONIA_LIFE:
        return PICK(seed, "Something lives in there. It is not paying rent.",
                    "Life in the clouds. They have seen you too.");
    default:
        break;
    }
    if (body->look.lava || body->temperature > 1200)
        return PICK(seed, "The floor is lava. This is not a game.",
                    "Landing gear: medium rare.",
                    "Heat shield, sunscreen, last will.");
    if (body->landable && body->gravity > 2.5f)
        return PICK(seed, "Land slowly. Slower. No, slower than that.",
                    "Heavy place. Your knees file a complaint.",
                    "Rebuy screen simulator, deluxe edition.");
    if (body->biological)
        return PICK(seed, "Something is growing down there. Do not eat it.",
                    "Life signs! Mostly slime, but still.",
                    "Fungi below. The pizza is saved.");
    if (body->look.ring_outer > 0)
        return PICK(seed, "She put a ring on it.",
                    "Rings! Pirates like them as well.",
                    "Millions of rocks, and you will hit the big one.");
    if (body->terraformable)
        return PICK(seed, "Fixer-upper with potential. Map it, get paid.",
                    "Needs some air, some water, and a good lawyer.");
    if (body->landable && body->gravity > 0 && body->gravity < 0.08f)
        return PICK(seed, "Jump once, land tomorrow.",
                    "So light that a sneeze is a launch.");
    if (body->temperature > 0 && body->temperature < 60)
        return PICK(seed, "Colder than your ex.",
                    "Ice cream does not melt here. Nor do you.",
                    "Heating bill: yes.");
    if (body->volcanism[0])
        return PICK(seed, "It is steaming. Do not park on the vents.",
                    "Geysers ahead. Free car wash.");
    if (body->look.kind >= GLOBE_GAS_1 && body->look.kind <= GLOBE_WATER_GIANT)
        return PICK(seed, "All clouds, no floor. Classic politician.",
                    "Landing gear not required. Or useful.",
                    "Big, round, full of gas. No jokes, please.");
    if (body->landable && body->material_count &&
        body->materials[0].percent > 0)
        return PICK(seed, "Dust, rocks, and quiet. Property prices are low.",
                    "Good place to drive an SRV off a cliff.",
                    "Nothing here. Which is exactly the charm.",
                    "Rocks. Some of them useful. Shoot them all.");
    return PICK(seed, "Not much to see. Keep the engine running.",
                "Look, but do not touch.",
                "A rock with ambitions.");
}

const char *quip_for_system(const system_info_t *info) {
    const body_t *star = system_info_main_star(info);
    uint32_t seed = star ? star->look.seed : 1u;
    int scanned = 0, landable = 0, earths = 0;
    for (int i = 0; i < info->body_count; ++i) {
        const body_t *body = &info->bodies[i];
        if (body->kind == BODY_PLANET) ++scanned;
        if (body->landable) ++landable;
        if (body->look.kind == GLOBE_EARTH) ++earths;
    }
    if (star && star->undiscovered)
        return "Nobody has been here before. Try not to break anything.";
    if (!scanned && info->expected_bodies != 1)
        return PICK(seed, "Honk! Hold the discovery scanner and wake them up.",
                    "One star, zero gossip. Honk to find the rest.");
    if (earths)
        return "There is an earth-like world here. Dibs.";
    if (strstr(info->security, "Anarchy") || strstr(info->security, "Lawless"))
        return PICK(seed, "No police here. This works both ways.",
                    "Anarchy. Keep the shields up and the cargo quiet.");
    if (strstr(info->faction_state, "War"))
        return "There is a war on. Smile and pick a side later.";
    if (landable > 8)
        return "Plenty of places to land. Or to crash.";
    if (info->visits == 1)
        return PICK(seed, "First visit. Act natural.",
                    "New place. Smells of hydrogen and opportunity.");
    if (info->visits > 20)
        return PICK(seed, "You again? You should pay rent.",
                    "Welcome home, Commander. Nobody cleaned up.");
    return PICK(seed, "All systems nominal. Suspicious.",
                "Fly safe. Or at least insured.",
                "Nice stars. They came with the place.");
}
