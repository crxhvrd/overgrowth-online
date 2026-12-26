//-----------------------------------------------------------------------------
//           Name: objectfile.h
//      Developer: Wolfire Games LLC
//    Description:
//        License: Read below
//-----------------------------------------------------------------------------
//
//
//   Copyright 2022 Wolfire Games LLC
//
//   Licensed under the Apache License, Version 2.0 (the "License");
//   you may not use this file except in compliance with the License.
//   You may obtain a copy of the License at
//
//       http://www.apache.org/licenses/LICENSE-2.0
//
//   Unless required by applicable law or agreed to in writing, software
//   distributed under the License is distributed on an "AS IS" BASIS,
//   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
//   See the License for the specific language governing permissions and
//   limitations under the License.
//
//-----------------------------------------------------------------------------
#pragma once

#include <Asset/assetbase.h>
#include <Asset/assetinfobase.h>
#include <Asset/Asset/texture.h>

#include <Math/vec3.h>
#include <Math/vec4.h>
#include <Graphics/palette.h>
#include <Game/detailobjectlayer.h>

#include <string>
#include <vector>

class AssetManager;

class ObjectFile : public AssetInfo {
   public:
    std::string model_name;
    std::string color_map;
    std::string normal_map;
    std::string translucency_map;
    std::string pbr_map;  // Overgrowth Online: <MaterialMap>, or the one beside the colour map (Graphics/pbr_material.h)
    bool pbr_always = false;  // (its file names a <MaterialMap>: physically based in every level)
    std::vector<std::string> m_detail_pbr_maps;  // (a layer's, "" for none)
    std::string shader_name;
    std::string wind_map;
    std::string sharpness_map;
    std::string label;
    std::string material_path;
    std::string weight_map;
    std::string palette_map_path;
    std::string palette_label[max_palette_elements];
    std::vector<std::string> m_detail_color_maps;
    std::vector<std::string> m_detail_normal_maps;
    std::vector<std::string> m_detail_materials;
    std::vector<float> m_detail_map_scale;
    std::vector<DetailObjectLayer> m_detail_object_layers;
    std::vector<int> avg_color;
    std::vector<int> avg_color_srgb;
    bool transparent;
    bool double_sided;
    bool terrain_fixed;
    bool dynamic;
    bool no_collision;
    bool clamp_texture;
    bool bush_collision;
    float ground_offset;
    vec3 color_tint;
    // Overgrowth Online: <DrawRange near="60" far="180"/>, the distances it is drawn between, metres
    // (a forest tree's leaves, fewer leaves, far tree: MapGen/tree_baker). Far 0: no limit
    float draw_near, draw_far;
    // <GiModel x="" y="" z="" r="" g="" b="">path</GiModel>: what the rays of global illumination meet in its place, solid
    // (a crown's leaf cards are nearly all holes: a texture read for each a ray crosses); its middle from this
    // model's, its colour's gain
    std::string gi_model;
    vec3 gi_offset, gi_tint;
    // <Crown clusters="" share="" .../>: a crown whose clusters of leaves go one by one with the distance while the rest grow
    // (tree_baker.cpp, crown_of): how many the whole crown has, what share of them this model has
    int crown_clusters;
    float crown_share, crown_least;  // (the least that is left of them, however far off)
    float crown_by[4];      // how much larger they are across and up, how far in they were pulled across and up (tree_baker.cpp, grown)
    float crown_heart[3];   // the crown's middle in this model
    float crown_spread[2];  // how wide a cluster is to how wide the crown is, squared: across, up
    // <Card at="280" x="" y="" z="" radius="" r="" g="" b="">Data/Models/Forest/fir_tree_card</Card>: from there on one card is drawn for all of a
    // tree (MapGen/card_baker.h). Without a name: this is one of the parts it takes over from. Below 0: no card
    float card_at;
    bool card_until;       // until="1": this part goes on to there, though its range ends before
    std::string card;      // <card>.obj, <card>_c.tga, <card>_n.tga, <card>_d.tga
    vec4 card_place;       // its middle in this model's space, how far it goes
    vec3 card_through;     // the light the leaves let by, to their own colour
    vec4 wind_foot;  // Overgrowth Online: where the plant it is, or is of, stands and how tall it is (Weather::Foot; w 0: not known yet, or no plant)
    bool sways;      // (the wood of a generated tree: #SWAYS)
    bool rock;       // (a rock or a cliff: #ROCK, pbr_material.h's IsRock)
    ModID modsource_;

    TextureAssetRef color_map_texture;
    TextureAssetRef normal_map_texture;
    TextureAssetRef translucency_map_texture;
    TextureAssetRef pbr_map_texture;

    ObjectFile(AssetManager* owner, uint32_t asset_id);

    int sub_error;
    int Load(const std::string& path, uint32_t load_flags);
    const char* GetLoadErrorString();
    const char* GetLoadErrorStringExtended() { return ""; }
    void Unload();

    void Reload();
    void ReportLoad() override;

    void ReturnPaths(PathSet& path_set) override;

    static AssetType GetType() { return OBJECT_FILE_ASSET; }
    static const char* GetTypeName() { return "OBJECT_FILE_ASSET"; }
    static bool AssetWarning() { return true; }

    AssetLoaderBase* NewLoader() override;
};

typedef AssetRef<ObjectFile> ObjectFileRef;
