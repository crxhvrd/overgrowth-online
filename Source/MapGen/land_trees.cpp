// Snapshot of handoff_codex/LAND_ASSETS/trees.json. Final part of each species is far_only.
// (12-21: baked again after the prefabs' r0..r15 turns were read: firs, pine, dead elm)
#include "land.h"
namespace land {
const Species trees[] = {
    {16.14f, 5.94f, 0.46f, 0, .55f, {
                               {"Data/Objects/Forest/elm_small_trunk.xml", {0.0f, 4.2314f, -0.1443f}, {0.557f, 0.557f, 0.557f}, 0, 1000, 232},
                               {"Data/Objects/Forest/elm_small_more1.xml", {-0.3986f, 9.2519f, 0.0672f}, {0.745f, 0.745f, 0.745f}, 0, 180, 544},
                               {"Data/Objects/Forest/elm_small_leaves.xml", {-0.9107f, 10.9465f, 1.0879f}, {0.532f, 0.596f, 0.489f}, 0, 60, 2303},
                               {"Data/Objects/Forest/elm_small_leaves_mid.xml", {-0.9107f, 10.9465f, 1.0879f}, {0.532f, 0.596f, 0.489f}, 60, 180, 472},
                               {"Data/Objects/Forest/elm_small_far.xml", {-0.9107f, 10.9465f, 1.0879f}, {0.532f, 0.596f, 0.489f}, 180, 0, 104},
                               {"Data/Objects/Forest/elm_small_far_only.xml", {-0.9107f, 10.9465f, 1.0879f}, {0.532f, 0.596f, 0.489f}, 0, 0, 104},
                           }},
    {51.05f, 25.64f, 1.72f, 0, 2.1f, {
                                {"Data/Objects/Forest/elm_large_trunk.xml", {-0.0815f, 10.992f, -0.5155f}, {0.557f, 0.557f, 0.557f}, 0, 1000, 232},
                                {"Data/Objects/Forest/elm_large_more1.xml", {1.5391f, 24.6841f, 2.6853f}, {0.745f, 0.745f, 0.745f}, 0, 180, 544},
                                {"Data/Objects/Forest/elm_large_leaves.xml", {0.5756f, 29.2438f, 4.258f}, {0.532f, 0.596f, 0.489f}, 0, 60, 6580},
                                {"Data/Objects/Forest/elm_large_leaves_mid.xml", {0.5756f, 29.2438f, 4.258f}, {0.532f, 0.596f, 0.489f}, 60, 180, 1328},
                                {"Data/Objects/Forest/elm_large_far.xml", {0.5756f, 29.2438f, 4.258f}, {0.532f, 0.596f, 0.489f}, 180, 0, 104},
                                {"Data/Objects/Forest/elm_large_far_only.xml", {0.5756f, 29.2438f, 4.258f}, {0.532f, 0.596f, 0.489f}, 0, 0, 104},
                            }},
    {23.34f, 8.13f, 1.05f, 0, 1.3f, {
                               {"Data/Objects/Forest/elm_dead_trunk.xml", {-0.3636f, 5.4306f, 0.0f}, {0.486f, 0.424f, 0.278f}, 0, 1000, 232},
                               {"Data/Objects/Forest/elm_dead_more1.xml", {-1.1134f, 11.6246f, -0.0892f}, {0.486f, 0.424f, 0.278f}, 0, 180, 272},
                               {"Data/Objects/Forest/elm_dead_more2.xml", {-1.948f, 11.8146f, 0.706f}, {0.429f, 0.376f, 0.257f}, 0, 180, 660},
                               {"Data/Objects/Forest/elm_dead_leaves.xml", {-0.9293f, 15.3325f, -0.3386f}, {0.377f, 0.337f, 0.249f}, 0, 60, 1645},
                               {"Data/Objects/Forest/elm_dead_leaves_mid.xml", {-0.9293f, 15.3325f, -0.3386f}, {0.377f, 0.337f, 0.249f}, 60, 180, 336},
                               {"Data/Objects/Forest/elm_dead_far.xml", {-0.9293f, 15.3325f, -0.3386f}, {0.377f, 0.337f, 0.249f}, 180, 0, 104},
                               {"Data/Objects/Forest/elm_dead_far_only.xml", {-0.9293f, 15.3325f, -0.3386f}, {0.377f, 0.337f, 0.249f}, 0, 0, 104},
                           }},
    {18.44f, 4.54f, 0.52f, .5f, .7f, {
                               {"Data/Objects/Forest/fir_tree_trunk.xml", {0.0f, 8.6705f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0, 1000, 146},
                               {"Data/Objects/Forest/fir_tree_leaves.xml", {0.021f, 11.8007f, 0.0267f}, {1.0f, 1.0f, 1.0f}, 0, 60, 5950},
                               {"Data/Objects/Forest/fir_tree_leaves_mid.xml", {0.021f, 11.8007f, 0.0267f}, {1.0f, 1.0f, 1.0f}, 60, 180, 1199},
                               {"Data/Objects/Forest/fir_tree_far.xml", {0.021f, 11.8007f, 0.0267f}, {1.0f, 1.0f, 1.0f}, 180, 0, 100},
                               {"Data/Objects/Forest/fir_tree_far_only.xml", {0.021f, 11.8007f, 0.0267f}, {1.0f, 1.0f, 1.0f}, 0, 0, 100},
                           }},
    {30.94f, 7.21f, 0.84f, .8f, 1.17f, {
                               {"Data/Objects/Forest/fir_tree_sparse_trunk.xml", {0.0f, 14.5434f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0, 1000, 146},
                               {"Data/Objects/Forest/fir_tree_sparse_leaves.xml", {0.8992f, 19.7939f, 0.2845f}, {1.0f, 1.0f, 1.0f}, 0, 60, 4284},
                               {"Data/Objects/Forest/fir_tree_sparse_leaves_mid.xml", {0.8992f, 19.7939f, 0.2845f}, {1.0f, 1.0f, 1.0f}, 60, 180, 856},
                               {"Data/Objects/Forest/fir_tree_sparse_far.xml", {0.8992f, 19.7939f, 0.2845f}, {1.0f, 1.0f, 1.0f}, 180, 0, 100},
                               {"Data/Objects/Forest/fir_tree_sparse_far_only.xml", {0.8992f, 19.7939f, 0.2845f}, {1.0f, 1.0f, 1.0f}, 0, 0, 100},
                           }},
    {31.96f, 4.09f, 0.9f, .8f, 1.25f, {
                              {"Data/Objects/Forest/fir_dead_trunk.xml", {0.0f, 15.5617f, 0.0f}, {0.96f, 0.973f, 0.991f}, 0, 1000, 146},
                              {"Data/Objects/Forest/fir_dead_leaves.xml", {-0.2903f, 22.4609f, -0.1293f}, {0.692f, 0.681f, 0.664f}, 0, 60, 990},
                              {"Data/Objects/Forest/fir_dead_leaves_mid.xml", {-0.2903f, 22.4609f, -0.1293f}, {0.692f, 0.681f, 0.664f}, 60, 180, 256},
                              {"Data/Objects/Forest/fir_dead_far.xml", {-0.2903f, 22.4609f, -0.1293f}, {0.692f, 0.681f, 0.664f}, 180, 0, 104},
                              {"Data/Objects/Forest/fir_dead_far_only.xml", {-0.2903f, 22.4609f, -0.1293f}, {0.692f, 0.681f, 0.664f}, 0, 0, 104},
                          }},
    {38.23f, 7.25f, 0.8f, 1.25f, 1.8f, {
                              {"Data/Objects/Forest/pine_trunk.xml", {0.0047f, 17.7682f, -0.0328f}, {1.0f, 1.0f, 1.0f}, 0, 1000, 556},
                              {"Data/Objects/Forest/pine_leaves.xml", {-0.3666f, 24.0243f, 0.1465f}, {1.0f, 1.0f, 1.0f}, 0, 60, 6968},
                              {"Data/Objects/Forest/pine_leaves_mid.xml", {-0.3666f, 24.0243f, 0.1465f}, {1.0f, 1.0f, 1.0f}, 60, 180, 1394},
                              {"Data/Objects/Forest/pine_far.xml", {-0.3666f, 24.0243f, 0.1465f}, {1.0f, 1.0f, 1.0f}, 180, 0, 106},
                              {"Data/Objects/Forest/pine_far_only.xml", {-0.3666f, 24.0243f, 0.1465f}, {1.0f, 1.0f, 1.0f}, 0, 0, 106},
                          }},
};
}  // namespace land
