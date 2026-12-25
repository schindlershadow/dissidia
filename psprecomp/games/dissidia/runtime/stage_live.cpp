// Dissidia 012: what the living stages (psp_livefx.h) need to know about the game. Reads only.
#include "psp_livefx.h"
#include <iterator>

namespace {
// The plates and crack sheets of the stages' own slam effects (G00xx_<MAP>_UPHEAVAL_*, docs/effects.md). Not here: rocks, smoke, streaks, splinters.
const uint64_t k_mark_tex[] = {
    0x4eef76518318c9a4ull, 0x8803663459629975ull, 0xb9ebe9faf42426a0ull, 0x2c921b92140f549aull, 0x9b4494122ff980ebull, 0xe56dd12b84fcb37bull, 0x7f74bb68c2940c71ull, 0xbccbaff296babf63ull,
    0x3cb32bce1efaec5eull, 0xcc68de09bde5ddb0ull, 0xcd976139d2e4789eull, 0x539e5bd67a65b8d1ull, 0x6e04566b8d6a0446ull, 0x4aa0f4674d723181ull, 0xca9ae6f07b982f08ull, 0x5c688dba7433ee55ull,
    0xe2ede95722837247ull, 0x1ad9d70ee4897582ull, 0x0cf723e49b112afaull, 0x5beb1e1cae9d723eull, 0x0344db455bdd0a2bull, 0x0337fa27eed7f0ddull, 0xbeb8d0105d4ed83cull,
};

// ---- what is in the air, one list per stage; the colours are those of the stage and its game ----
using A = LiveAir;
//                     shape   count  colour from          to                   alpha glow  size          way                  sway   wind flicker rate stop  heights
const A k_shrine[] = {{A::Dust, 920, {.55f, .53f, .56f}, {.72f, .68f, .70f}, .51f, 0, {.018f, .054f}, {.10f, .05f, .05f}, .5f, .25f},                       // Old Chaos Shrine: dust off the ruins, violet wisps
                      {A::Cloud, 30, {.42f, .20f, .60f}, {.62f, .34f, .76f}, .20f, .3f, {.500f, 1.200f}, {.25f, .04f, .12f}, .6f, .15f, .1f, .5f}};
const A k_pandaemonium[] = {{A::Glow, 290, {1, .16f, .08f}, {1, .42f, .20f}, .75f, 1, {.045f, .108f}, {.05f, .28f, .04f}, .5f, 0, .15f, 2.5f},              // Pandaemonium: slow red sparks, glints of crystal
                            {A::Glint, 360, {.75f, .85f, 1}, {1, .75f, .95f}, .90f, 1, {.090f, .234f}, {.02f, -.05f, .02f}, .2f, 0, .8f, 1.6f}};
const A k_darkness[] = {{A::Thread, 130, {.06f, .01f, .13f}, {.20f, .06f, .36f}, .80f, 0, {.180f, .380f}, {.06f, .75f, .04f}, .35f, 0, .15f, .9f},             // World of Darkness: dark threads that rise and fade
                        {A::Glow, 130, {.45f, .15f, .80f}, {.75f, .30f, .95f}, .50f, 1, {.036f, .090f}, {0, .45f, 0}, .5f, 0, .2f, 1.5f}};
const A k_moon[] = {{A::Dust, 1060, {.62f, .68f, .82f}, {.86f, .90f, 1}, .63f, .4f, {.016f, .047f}, {.02f, .045f, .01f}, .55f},                               // Lunar Subterrane: moon dust, up and down very slowly
                    {A::Dust, 350, {.62f, .68f, .82f}, {.80f, .85f, 1}, .45f, .4f, {.022f, .061f}, {-.01f, -.05f, .02f}, .45f}};
const A k_rift[] = {{A::Seed, 300, {.95f, .95f, .90f}, {1, 1, 1}, .95f, 0, {.090f, .150f}, {0, .03f, 0}, .5f, .85f},                                         // The Rift: seeds and a few leaves on the wind
                    {A::Leaf, 70, {.30f, .42f, .12f}, {.58f, .55f, .20f}, .95f, 0, {.099f, .171f}, {0, -.28f, 0}, .7f, 1.3f}};
const A k_kefka[] = {{A::Dust, 660, {.05f, .045f, .04f}, {.14f, .12f, .10f}, .83f, 0, {.022f, .061f}, {.06f, .07f, .03f}, .5f},                              // Kefka's Tower: soot, short sparks, green motes
                     {A::Spark, 420, {1, .62f, .22f}, {1, .85f, .50f}, 1.0f, 1, {.030f, .055f}, {.5f, -1.7f, .2f}, .5f, 0, .9f, 1.9f},
                     {A::Glow, 420, {.35f, 1, .45f}, {.70f, 1, .60f}, .85f, 1, {.055f, .140f}, {.02f, .16f, .02f}, .6f, 0, .2f, 1.4f}};
const A k_planet[] = {{A::Glow, 530, {.40f, 1, .68f}, {.85f, 1, .92f}, .69f, 1, {.036f, .099f}, {.05f, .55f, .04f}, .6f, 0, .15f, 1.7f},                     // Planet's Core: motes and strands of the Lifestream
                      {A::Thread, 80, {.35f, 1, .70f}, {.75f, 1, .90f}, .44f, 1, {.120f, .260f}, {.08f, .95f, .05f}, .5f, 0, .15f, 1}};
const A k_ultimecia[] = {{A::Dust, 920, {.62f, .66f, .78f}, {.88f, .84f, .74f}, .63f, .3f, {.018f, .054f}, {.34f, -.10f, .16f}, .6f, 0, 0, 1, 2.5f},          // Ultimecia's Castle: dust that hangs still, drifts on, stops again
                         {A::Glint, 120, {.95f, .82f, .50f}, {.80f, .85f, 1}, .72f, 1, {.072f, .162f}, {.34f, -.10f, .16f}, .5f, 0, .7f, 1.4f, 2.5f}};
const A k_crystal[] = {{A::Glint, 620, {1, .72f, .38f}, {1, .95f, .80f}, 1.0f, 1, {.072f, .216f}, {.04f, -.10f, .03f}, .35f, 0, .75f, 2},                       // Crystal World: glints of tiny shards
                       {A::Dust, 260, {1, .75f, .50f}, {1, .90f, .75f}, .52f, .6f, {.016f, .040f}, {.05f, .04f, .02f}, .5f}};
const A k_dreams[] = {{A::Light, 80, {.55f, .80f, 1}, {1, .82f, .62f}, .85f, 1, {.160f, .280f}, {.12f, .20f, .10f}, 1.5f, 0, .1f, 1},                          // Dream's End: pyreflies
                      {A::Glow, 380, {.55f, .75f, 1}, {.95f, .85f, .75f}, .75f, 1, {.045f, .110f}, {.02f, .18f, .02f}, .7f, 0, .2f, 1.5f}};
const A k_sanctuary[] = {{A::Dust, 920, {.88f, .94f, .98f}, {1, 1, 1}, .54f, .2f, {.018f, .047f}, {.22f, .10f, .12f}, .5f, 0, 0, 1, 0, {0, 2.2f}},            // Order's Sanctuary: spray close over the water, pale motes that rise
                         {A::Glow, 290, {.72f, .92f, 1}, {.95f, 1, .95f}, .53f, 1, {.036f, .090f}, {.03f, .30f, .02f}, .5f, 0, .2f, 1.3f}};
const A k_fortress[] = {{A::Cloud, 70, {.86f, .90f, .96f}, {1, 1, 1}, .32f, 0, {.450f, 1.000f}, {-1, .1f, 9}, .3f},                                               // Sky Fortress Bahamut: the air of the flight, one direction
                        {A::Spark, 520, {1, .58f, .20f}, {1, .84f, .48f}, 1.0f, 1, {.034f, .060f}, {-.8f, .2f, 8}, .4f, 0, .5f, 2.2f}};
const A k_cradle[] = {{A::Glint, 410, {1, .25f, .72f}, {1, .88f, .98f}, .96f, 1, {.090f, .216f}, {.02f, .16f, .02f}, .3f, 0, .35f, 1.7f},                        // Orphan's Cradle: small crystals, magenta and white
                      {A::Paper, 220, {.92f, .22f, .62f}, {1, .92f, .98f}, .85f, .3f, {.034f, .072f}, {.03f, .22f, .02f}, .35f}};
const A k_top_floor[] = {{A::Glint, 720, {.70f, .85f, 1}, {1, 1, 1}, .96f, 1, {.063f, .180f}, {.05f, -.32f, .03f}, .4f, 0, .7f, 2.1f},                          // Pandaemonium - Top Floor: cold glitter that sinks
                         {A::Dust, 440, {.75f, .85f, 1}, {1, 1, 1}, .60f, .4f, {.016f, .040f}, {.06f, -.24f, .03f}, .5f}};
const A k_tower[] = {{A::Petal, 340, {.96f, .72f, .80f}, {1, .94f, .92f}, .95f, 0, {.081f, .135f}, {0, -.42f, 0}, .7f, .95f},                                 // Crystal Tower: petals and leaves
                     {A::Leaf, 110, {.36f, .46f, .16f}, {.66f, .62f, .26f}, .95f, 0, {.099f, .162f}, {0, -.48f, 0}, .7f, 1.05f}};
const A k_train[] = {{A::Thread, 150, {.62f, .72f, .88f}, {.88f, .94f, 1}, .40f, .5f, {.340f, .700f}, {0, .03f, 1.9f}, .25f, 0, .12f, .7f},                        // Phantom Train: pale wisps along the carriage
                     {A::Dust, 350, {.80f, .76f, .66f}, {.92f, .88f, .80f}, .45f, .2f, {.016f, .036f}, {.03f, .02f, .10f}, .4f}};
const A k_vista[] = {{A::Paper, 180, {.90f, .28f, .24f}, {.98f, .82f, .30f}, .95f, 0, {.054f, .086f}, {.22f, -.50f, .12f}, .6f},                               // M.S. Prima Vista: paper confetti
                     {A::Paper, 140, {.25f, .48f, .82f}, {.96f, .95f, .90f}, .95f, 0, {.054f, .086f}, {.22f, -.50f, .12f}, .6f}};
const A k_madness[] = {{A::Glow, 920, {1, .28f, .04f}, {1, .72f, .25f}, 1.0f, 1, {.040f, .126f}, {.55f, 1.05f, .20f}, .7f, 0, .25f, 5}};                        // Edge of Madness: embers

// By the stage's id (psp_stage_id). Water fighters can stand on: only Order's Sanctuary, its whole floor. The others have it far outside or as a backdrop (docs/effects.md).
LiveStage stage() {
    LiveStage s; if (psp_stage_id() == 12) { s.water = true; s.water_y = 0.0f; }
    const auto air = [&](const auto& list) { s.air = list; s.n_air = int(std::size(list)); };
    switch (psp_stage_id()) {
        case 0: air(k_shrine); break; case 1: air(k_pandaemonium); break; case 3: air(k_darkness); break; case 4: air(k_moon); break; case 5: air(k_rift); break;
        case 6: air(k_kefka); break; case 7: air(k_planet); break; case 8: air(k_ultimecia); break; case 9: air(k_crystal); break; case 10: air(k_dreams); break;
        case 11: air(k_madness); break; case 12: air(k_sanctuary); break; case 16: air(k_fortress); break; case 17: air(k_cradle); break; case 18: air(k_train); break;
        case 19: air(k_vista); break; case 20: air(k_tower); break; case 21: air(k_top_floor); break;
    }
    return s;
}
}  // namespace

int dissidia_live_fighters(LiveFighter*, int max);   // framerate.cpp
void dissidia_register_live_stages() {
    psp_marks_set_textures(k_mark_tex, int(std::size(k_mark_tex)));
    psp_livefx_set_stage(stage); psp_livefx_set_fighters(dissidia_live_fighters);
}
