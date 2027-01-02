#include "mesh_build.h"

/* These are instrument illustrations. EDDiscovery does not supply a hull
 * mesh. The paired nacelles and sweeping wings belong to our own design. */
static const rgb_t COPPER = {209, 113, 42};
static const rgb_t CERAMIC = {226, 218, 198};
static const rgb_t GLASS = {28, 73, 100};

static void vessel(void) {
    static const section_t sections[] = {
        {-.81f, {{.10f,0},{.09f,.18f},{.02f,.27f},{-.12f,.18f},{-.14f,0}}},
        {-.40f, {{.18f,0},{.14f,.22f},{.02f,.33f},{-.14f,.20f},{-.17f,0}}},
        { .18f, {{.16f,0},{.11f,.19f},{.00f,.28f},{-.11f,.21f},{-.15f,0}}},
        { .75f, {{.06f,0},{.03f,.14f},{-.04f,.18f},{-.10f,.13f},{-.11f,0}}},
        { .96f, {{-.02f,0},{-.03f,.09f},{-.05f,.12f},{-.07f,.09f},{-.07f,0}}}
    };
    hull(sections, 5, CERAMIC, STEEL);
    vec_t zero = v(0,0,0);
    /* Recessed bridge behind a long sloping windshield. */
    for (int s = -1; s <= 1; s += 2) {
        vec_t a = v(.20f,.22f,0), b = v(.20f,.13f,.14f*s);
        vec_t c = v(.61f,.07f,.098f*s), d = v(.63f,.09f,0);
        quad(a,b,c,d,zero,GLASS);
        quad(b,c,v(.66f,0,.15f*s),v(.16f,.02f,.23f*s),zero,DARK);
        quad(a,b,v(-.12f,.14f,.15f*s),v(-.12f,.19f,0),zero,PALE);
        windows(v(.24f,.13f,.14f*s),v(.58f,.075f,.11f*s),v(0,0,s),6,.017f);
        vec_t root = v(.37f,.01f,.19f*s), tip = v(-.43f,.045f,.85f*s);
        vec_t tail = v(-.70f,.06f,.76f*s), back = v(-.66f,.02f,.22f*s);
        vec_t under = v(0,-.076f,0);
        quad(root,tip,tail,back,under,PALE);
        quad(add(root,under),add(tip,under),add(tail,under),add(back,under),
             v(0,1,0),STEEL);
        quad(root,tip,add(tip,under),add(root,under),back,COPPER);
        quad(tip,tail,add(tail,under),add(tip,under),root,DARK);
        sheet(v(-.53f,.07f,.43f*s),v(-.17f,.07f,.43f*s),
              v(-.70f,.28f,.51f*s),v(-.78f,.26f,.51f*s),COPPER);
        vec_t at = v(-.24f,.022f,.36f*s);
        tube(at,0,-.47f,.30f,.136f,.104f,8,STEEL);
        tube(at,0,.30f,.54f,.105f,.034f,8,CERAMIC);
        for (int i = 0; i < 4; ++i) {
            float x = -.45f + .115f*i;
            tube(at,0,x,x+.035f,.142f,.142f,8,i == 3 ? COPPER : DARK);
        }
        engine(v(-.73f,.02f,.36f*s),.125f,ENGINE);
        engine(v(-.81f,-.015f,.115f*s),.085f,ENGINE);
        lamp(tip,s > 0 ? GREEN : RED,.036f,1400);
        lamp(v(.78f,-.008f,.13f*s),WHITE,.026f,0);
        for (int i = 0; i < 7; ++i)
            box(v(-.64f+.069f*i,.158f,.095f*s),v(.023f,.019f,.051f),
                i == 6 ? ORANGE : DARK);
    }
    box(v(-.34f,.18f,0),v(.27f,.022f,.034f),COPPER);
    lamp(v(-.4f,.22f,0),WHITE,.04f,1800);
}

static void drive(void) {
    vec_t o = v(0,0,0);
    tube(o,0,-.78f,.78f,.28f,.28f,12,STEEL);
    for (int s = -1; s <= 1; s += 2) {
        tube(o,0,.56f*s,.81f*s,.44f,.32f,12,DARK);
        tube(o,0,.81f*s,.83f*s,.26f,.26f,12,COPPER);
        s_glows = true;
        tube(o,0,.83f*s,.84f*s,.21f,.21f,12,ENGINE);
        s_glows = false;
        lamp(v(.86f*s,0,0),ENGINE,.32f,0);
        begin_part(o,0,6.0f*s);
        wheel(v(.31f*s,0,0),.68f,.13f,.18f,18,6,PALE);
        for (int n = 0; n < 6; ++n) {
            float a = n*TURN/6;
            lamp(v(.31f*s,.68f*cosf(a),.68f*sinf(a)),ENGINE,.094f,0);
        }
        end_part();
    }
    wheel(o,.58f,.09f,.18f,16,4,COPPER);
}

static void reactor(void) {
    vec_t o = v(0,0,0);
    tube(o,1,-.60f,.60f,.36f,.36f,12,DARK);
    s_glows = true;
    for (int i = -4; i <= 4; ++i)
        tube(o,1,i*.11f,i*.11f+.045f,.38f,.38f,12,ENGINE);
    s_glows = false;
    for (int s = -1; s <= 1; s += 2) {
        tube(o,1,.50f*s,.68f*s,.58f,.48f,12,STEEL);
        tube(o,1,.68f*s,.72f*s,.40f,.38f,12,COPPER);
        tube(o,1,.72f*s,.74f*s,.26f,.26f,12,BLACK);
    }
    begin_part(o,1,4);
    for (int i = 0; i < 6; ++i) {
        float a = i*TURN/6;
        place(1,a,o);
        box(v(.46f,0,0),v(.085f,.55f,.08f),PALE);
        box(v(.55f,0,0),v(.013f,.32f,.048f),COPPER);
        lamp(v(.56f,.40f,0),GREEN,.04f,0);
    }
    end_part();
}

/* Six strapped canisters, or the two windowed decks of a passenger unit. */
static void compartment(bool cabin) {
    for (int s = -1; s <= 1; s += 2) {
        box(v(.61f*s,0,0),v(.044f,.44f,.48f),STEEL);
        for (int t = -1; t <= 1; t += 2) {
            box(v(0,.39f*t,.44f*s),v(.69f,.05f,.05f),cabin ? PALE : COPPER);
            box(v(.66f*s,.39f*t,0),v(.028f,.055f,.50f),DARK);
        }
        if (cabin) {
            box(v(0,.18f*s,0),v(.59f,.16f,.41f),CERAMIC);
            box(v(.66f*s,0,0),v(.04f,.32f,.17f),DARK);
            box(v(.70f*s,0,0),v(.018f,.28f,.12f),HULL);
            for (int t = -1; t <= 1; t += 2) {
                box(v(0,.18f*t,.41f*s),v(.60f,.082f,.014f),GLASS);
                windows(v(-.54f,.18f*t,.43f*s),v(.54f,.18f*t,.43f*s),
                        v(0,0,s),10,.06f);
            }
        } else {
            for (int j = -1; j <= 1; ++j) {
                vec_t at = v(0,.166f*s,.29f*j);
                tube(at,0,-.68f,.68f,.14f,.14f,8,ORANGE);
                for (int k = -1; k <= 1; ++k)
                    tube(at,0,k*.46f-.034f,k*.46f+.034f,.15f,.15f,8,DARK);
                tube(at,0,-.70f,.70f,.096f,.096f,8,STEEL);
            }
        }
        lamp(v(.66f*s,.44f,.44f),GREEN,.048f,1300);
    }
}

static void turret(void) {
    vec_t base = v(0,0,0);
    tube(base,1,-.42f,-.30f,.55f,.54f,12,STEEL);
    tube(base,1,-.30f,-.22f,.48f,.44f,12,COPPER);
    begin_part(base,1,1.4f);
    box(v(-.24f,0,0),v(.35f,.22f,.31f),DARK);
    box(v(-.27f,.18f,0),v(.32f,.089f,.27f),PALE);
    for (int s = -1; s <= 1; s += 2) {
        vec_t at = v(0,.09f,.17f*s);
        box(v(-.28f,0,.32f*s),v(.31f,.18f,.035f),HULL);
        tube(at,0,0,.32f,.14f,.125f,10,STEEL);
        tube(at,0,.3f,.84f,.088f,.065f,10,DARK);
        tube(at,0,.74f,.91f,.092f,.085f,10,HULL);
        tube(at,0,.91f,.92f,.066f,.066f,10,BLACK);
        for (int i = 0; i < 4; ++i)
            tube(at,0,.12f+.05f*i,.14f+.05f*i,.14f,.14f,10,COPPER);
        lamp(v(.92f,.09f,.17f*s),ORANGE,.05f,0);
    }
    end_part();
}

static void armour(void) {
    for (int i = -1; i <= 1; ++i) {
        float y = .32f*i;
        box(v(.10f*i,y,0),v(.59f,.055f,.43f),i ? HULL : COPPER);
        for (int s = -1; s <= 1; s += 2)
            for (int n = -1; n <= 1; ++n)
                box(v(.10f*i+.37f*n,y+.06f,.21f*s),v(.17f,.04f,.19f),
                    i ? PALE : STEEL);
    }
}

static void equipment(model_t model) {
    vec_t o = v(0,0,0);
    if (model == MODEL_THRUSTER) {
        tube(o,0,-.46f,.64f,.52f,.34f,12,STEEL);
        engine(v(-.42f,0,0),.46f,ENGINE);
        for (int i = 0; i < 5; ++i)
            tube(o,0,i*.14f-.36f,i*.14f-.32f,.54f-i*.020f,.54f-i*.020f,
                 12,i ? DARK : COPPER);
    } else if (model == MODEL_SCANNER) {
        tube(o,1,-.58f,-.45f,.46f,.38f,10,STEEL);
        tube(o,1,-.45f,0,.14f,.14f,8,COPPER);
        begin_part(o,1,6);
        tube(o,0,-.31f,-.07f,.12f,.54f,14,HULL);
        tube(o,0,-.07f,-.05f,.53f,.53f,14,GLASS);
        tube(o,0,-.05f,.32f,.047f,.047f,8,PALE);
        lamp(v(.32f,0,0),RED,.056f,900);
        end_part();
    } else if (model == MODEL_SHIELD) {
        tube(o,0,-.47f,.47f,.28f,.28f,12,GLASS);
        for (int i = -1; i <= 1; ++i) {
            begin_part(o,0,i ? -5 : 6);
            wheel(v(.32f*i,0,0),i ? .60f : .76f,.095f,.135f,16,4,
                  i ? ENGINE : PALE);
            end_part();
        }
    } else {
        box(o,v(.60f,.31f,.40f),STEEL);
        for (int i = -3; i <= 3; ++i)
            box(v(.16f*i,0,0),v(.052f,.37f,.44f),i ? HULL : COPPER);
        for (int s = -1; s <= 1; s += 2) {
            box(v(.63f*s,0,0),v(.04f,.31f,.40f),DARK);
            for (int i = -2; i <= 2; ++i)
                lamp(v(.68f*s,.18f,.10f*i),ENGINE,.044f,1200);
        }
    }
}

void model_build(mesh_t *mesh, model_t model) {
    begin_mesh(mesh, 73 + (uint32_t)model);
    switch (model) {
    case MODEL_VESSEL: vessel(); break;
    case MODEL_FSD: drive(); break;
    case MODEL_REACTOR: reactor(); break;
    case MODEL_RACK: compartment(false); break;
    case MODEL_CABIN: compartment(true); break;
    case MODEL_GUN: turret(); break;
    case MODEL_BULKHEAD: armour(); break;
    default: equipment(model); break;
    }
}
