// What tree_baker.cpp makes (trees.json), version 11. Final part of each species is far_only. Change it with every new bake: each version of a crown has
// its own middle, and placed by an old one it stands metres off the next (generated_arena.cpp compares them)
// (12-21: baked again after the prefabs' r0..r15 turns were read: firs, pine, dead elm)
#include "land.h"
namespace land {
const Species trees[] = {
    {16.14f, 5.94f, 0.46f, 0, .55f, {
                               {"Data/Objects/Forest/elm_small_trunk.xml", {0.0f, 4.2314f, -0.1443f}, {0.557f, 0.557f, 0.557f}, 0, 1000, 232},
                               {"Data/Objects/Forest/elm_small_more1.xml", {-0.3986f, 9.2519f, 0.0672f}, {0.745f, 0.745f, 0.745f}, 0, 280, 544},
                               {"Data/Objects/Forest/elm_small_leaves.xml", {-0.9107f, 10.9465f, 1.0879f}, {0.532f, 0.596f, 0.489f}, 0, 120, 2303},
                               {"Data/Objects/Forest/elm_small_leaves_mid.xml", {-0.6682f, 10.6758f, 1.4356f}, {0.532f, 0.596f, 0.489f}, 120, 280, 616},
                               {"Data/Objects/Forest/elm_small_far.xml", {-0.5893f, 10.6091f, 1.3772f}, {0.532f, 0.596f, 0.489f}, 280, 0, 416},
                               {"Data/Objects/Forest/elm_small_far_only.xml", {-0.5893f, 10.6091f, 1.3772f}, {0.532f, 0.596f, 0.489f}, 0, 0, 416},
                           }},
    {51.05f, 25.64f, 1.72f, 0, 2.1f, {
                                {"Data/Objects/Forest/elm_large_trunk.xml", {-0.0815f, 10.992f, -0.5155f}, {0.557f, 0.557f, 0.557f}, 0, 1000, 232},
                                {"Data/Objects/Forest/elm_large_more1.xml", {1.5391f, 24.6841f, 2.6853f}, {0.745f, 0.745f, 0.745f}, 0, 280, 544},
                                {"Data/Objects/Forest/elm_large_leaves.xml", {0.5756f, 29.2438f, 4.258f}, {0.532f, 0.596f, 0.489f}, 0, 120, 6580},
                                {"Data/Objects/Forest/elm_large_leaves_mid.xml", {-1.9955f, 31.8787f, 6.3683f}, {0.532f, 0.596f, 0.489f}, 120, 280, 1776},
                                {"Data/Objects/Forest/elm_large_far.xml", {-2.0159f, 30.3242f, 7.0701f}, {0.532f, 0.596f, 0.489f}, 280, 0, 1200},
                                {"Data/Objects/Forest/elm_large_far_only.xml", {-2.0159f, 30.3242f, 7.0701f}, {0.532f, 0.596f, 0.489f}, 0, 0, 1200},
                            }},
    {23.34f, 8.13f, 1.05f, 0, 1.3f, {
                               {"Data/Objects/Forest/elm_dead_trunk.xml", {-0.3636f, 5.4306f, 0.0f}, {0.486f, 0.424f, 0.278f}, 0, 1000, 232},
                               {"Data/Objects/Forest/elm_dead_more1.xml", {-1.1134f, 11.6246f, -0.0892f}, {0.486f, 0.424f, 0.278f}, 0, 280, 272},
                               {"Data/Objects/Forest/elm_dead_more2.xml", {-1.948f, 11.8146f, 0.706f}, {0.429f, 0.376f, 0.257f}, 0, 280, 660},
                               {"Data/Objects/Forest/elm_dead_leaves.xml", {-0.9293f, 15.3325f, -0.3386f}, {0.377f, 0.337f, 0.249f}, 0, 120, 1645},
                               {"Data/Objects/Forest/elm_dead_leaves_mid.xml", {-1.3538f, 15.4932f, -0.9877f}, {0.377f, 0.337f, 0.249f}, 120, 280, 456},
                               {"Data/Objects/Forest/elm_dead_far.xml", {-1.2555f, 15.4706f, -0.2194f}, {0.377f, 0.337f, 0.249f}, 280, 0, 312},
                               {"Data/Objects/Forest/elm_dead_far_only.xml", {-1.2555f, 15.4706f, -0.2194f}, {0.377f, 0.337f, 0.249f}, 0, 0, 312},
                           }},
    {18.44f, 4.54f, 0.52f, .5f, .7f, {
                               {"Data/Objects/Forest/fir_tree_trunk.xml", {0.0f, 8.6705f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0, 1000, 146},
                               {"Data/Objects/Forest/fir_tree_leaves.xml", {0.021f, 11.8007f, 0.0267f}, {1.0f, 1.0f, 1.0f}, 0, 120, 5950},
                               {"Data/Objects/Forest/fir_tree_leaves_mid.xml", {-0.1543f, 11.2976f, 0.0532f}, {1.0f, 1.0f, 1.0f}, 120, 280, 1344},
                               {"Data/Objects/Forest/fir_tree_far.xml", {-0.1503f, 11.2158f, 0.0557f}, {1.0f, 1.0f, 1.0f}, 280, 0, 815},
                               {"Data/Objects/Forest/fir_tree_far_only.xml", {-0.1503f, 11.2158f, 0.0557f}, {1.0f, 1.0f, 1.0f}, 0, 0, 815},
                           }},
    {30.94f, 7.21f, 0.84f, .8f, 1.17f, {
                               {"Data/Objects/Forest/fir_tree_sparse_trunk.xml", {0.0f, 14.5434f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0, 1000, 146},
                               {"Data/Objects/Forest/fir_tree_sparse_leaves.xml", {0.8992f, 19.7939f, 0.2845f}, {1.0f, 1.0f, 1.0f}, 0, 120, 4284},
                               {"Data/Objects/Forest/fir_tree_sparse_leaves_mid.xml", {0.6609f, 18.9556f, -0.438f}, {1.0f, 1.0f, 1.0f}, 120, 280, 909},
                               {"Data/Objects/Forest/fir_tree_sparse_far.xml", {-0.2527f, 18.8218f, -0.5259f}, {1.0f, 1.0f, 1.0f}, 280, 0, 551},
                               {"Data/Objects/Forest/fir_tree_sparse_far_only.xml", {-0.2527f, 18.8218f, -0.5259f}, {1.0f, 1.0f, 1.0f}, 0, 0, 551},
                           }},
    {31.96f, 4.09f, 0.9f, .8f, 1.25f, {
                              {"Data/Objects/Forest/fir_dead_trunk.xml", {0.0f, 15.5617f, 0.0f}, {0.96f, 0.973f, 0.991f}, 0, 1000, 146},
                              {"Data/Objects/Forest/fir_dead_leaves.xml", {-0.2903f, 22.4609f, -0.1293f}, {0.692f, 0.681f, 0.664f}, 0, 120, 990},
                              {"Data/Objects/Forest/fir_dead_leaves_mid.xml", {-0.265f, 22.4225f, -0.0543f}, {0.692f, 0.681f, 0.664f}, 120, 280, 406},
                              {"Data/Objects/Forest/fir_dead_far.xml", {-0.2465f, 22.402f, -0.0169f}, {0.692f, 0.681f, 0.664f}, 280, 0, 364},
                              {"Data/Objects/Forest/fir_dead_far_only.xml", {-0.2465f, 22.402f, -0.0169f}, {0.692f, 0.681f, 0.664f}, 0, 0, 364},
                          }},
    {38.23f, 7.25f, 0.8f, 1.25f, 1.8f, {
                              {"Data/Objects/Forest/pine_trunk.xml", {0.0047f, 17.7682f, -0.0328f}, {1.0f, 1.0f, 1.0f}, 0, 1000, 556},
                              {"Data/Objects/Forest/pine_leaves.xml", {-0.3666f, 24.0243f, 0.1465f}, {1.0f, 1.0f, 1.0f}, 0, 120, 6968},
                              {"Data/Objects/Forest/pine_leaves_mid.xml", {-0.4679f, 24.393f, 0.1379f}, {1.0f, 1.0f, 1.0f}, 120, 280, 2943},
                              {"Data/Objects/Forest/pine_far.xml", {-0.5227f, 24.67f, 0.1531f}, {1.0f, 1.0f, 1.0f}, 280, 0, 1353},
                              {"Data/Objects/Forest/pine_far_only.xml", {-0.5227f, 24.67f, 0.1531f}, {1.0f, 1.0f, 1.0f}, 0, 0, 1353},
                          }},
};
const int TreeSpecies = int(sizeof(trees) / sizeof(trees[0]));
}  // namespace land
