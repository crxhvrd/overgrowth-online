// Overgrowth Online: the arena's team colours, one set for the fighters' clothes and edge
// light, their name tags, the scoreboard and the camp. They differ in brightness as well as
// hue (dark or tinted arenas, colour-blind players). Index = side, 0 = none
const array<string> kSideNames = {"", "Blue", "Red", "Yellow", "White"};
const array<vec4> side_ink = {HexColor("#FFF4DA"), HexColor("#6FB4FF"), HexColor("#FF7360"),
                              HexColor("#F7E552"), HexColor("#FFFFFF")};
const array<vec3> kSideDye = {vec3(1.0f), vec3(0.03f, 0.16f, 0.85f), vec3(0.75f, 0.03f, 0.02f),
                              vec3(0.95f, 0.70f, 0.02f), vec3(1.0f, 1.0f, 1.0f)};
