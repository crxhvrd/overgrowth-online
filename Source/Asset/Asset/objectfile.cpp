//-----------------------------------------------------------------------------
//           Name: objectfile.cpp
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
#include "objectfile.h"

#include <Graphics/pbr_material.h>
#include <map>
#include <Asset/Asset/character.h>
#include <Asset/Asset/material.h>
#include <Asset/AssetLoader/fallbackassetloader.h>

#include <XML/xml_helper.h>
#include <Internal/filesystem.h>
#include <Graphics/shaders.h>
#include <Scripting/scriptfile.h>
#include <Logging/logdata.h>
#include <Game/detailobjectlayer.h>
#include <Main/engine.h>
#include <MapGen/generated_arena.h>
#include <Weather/sway.h>

#include <tinyxml.h>

#include <cmath>
#include <map>
#include <string>

ObjectFile::ObjectFile(AssetManager* owner, uint32_t asset_id) : AssetInfo(owner, asset_id), sub_error(0) {
}

int ObjectFile::Load(const std::string& rel_path, uint32_t load_flags) {
    sub_error = 0;
    TiXmlDocument doc;

    char abs_path[kPathSize];
    ModID modsource;
    if (FindFilePath(rel_path.c_str(), abs_path, kPathSize, kDataPaths | kModPaths | kAbsPath | (IsGeneratedMapPath(rel_path) ? kWriteDir : 0), true, NULL, &modsource) == -1) {
        return kLoadErrorMissingFile;
    } else {
        modsource_ = modsource;
        doc = TiXmlDocument(abs_path);
    }

    doc.LoadFile();
    if (doc.Error()) {
        return kLoadErrorCouldNotOpenXML;
    }

    if (!XmlHelper::getNodeValue(doc, "Object/Model", model_name)) {
        sub_error = 1;
        return kLoadErrorMissingSubFile;
    }
    if (!XmlHelper::getNodeValue(doc, "Object/ColorMap", color_map)) {
        sub_error = 2;
        return kLoadErrorMissingSubFile;
    }
    if (!XmlHelper::getNodeValue(doc, "Object/NormalMap", normal_map)) {
        sub_error = 3;
        return kLoadErrorMissingSubFile;
    }
    if (!XmlHelper::getNodeValue(doc, "Object/ShaderName", shader_name)) {
        sub_error = 4;
        return kLoadErrorMissingSubFile;
    }
    if (!XmlHelper::getNodeValue(doc, "Object/MaterialPath", material_path)) {
        material_path = "Data/Materials/default.xml";
    }
    if (!XmlHelper::getNodeValue(doc, "Object/WeightMap", weight_map)) {
    }
    if (!XmlHelper::getNodeValue(doc, "Object/GroundOffset", ground_offset)) {
        ground_offset = 0.0f;
    }

    TiXmlHandle hDoc(&doc);
    TiXmlElement* palette_map_element = hDoc.FirstChildElement("Object").FirstChildElement("PaletteMap").Element();
    if (palette_map_element) {
        palette_map_path = OrEmpty(palette_map_element->GetText());
        LoadAttribIntoString(palette_map_element, "label_red", palette_label[_pm_red]);
        LoadAttribIntoString(palette_map_element, "label_green", palette_label[_pm_green]);
        LoadAttribIntoString(palette_map_element, "label_blue", palette_label[_pm_blue]);
        LoadAttribIntoString(palette_map_element, "label_alpha", palette_label[_pm_alpha]);
        LoadAttribIntoString(palette_map_element, "label_other", palette_label[_pm_other]);
    }

    TiXmlElement* detail_map_element = hDoc.FirstChildElement("Object").FirstChildElement("DetailMaps").FirstChildElement("DetailMap").Element();
    while (detail_map_element) {
        m_detail_color_maps.push_back(OrEmpty(detail_map_element->Attribute("colorpath")));
        m_detail_normal_maps.push_back(OrEmpty(detail_map_element->Attribute("normalpath")));
        const char* material = detail_map_element->Attribute("materialpath");
        m_detail_map_scale.push_back(1.0f);
        detail_map_element->QueryFloatAttribute("scale", &(m_detail_map_scale.back()));
        if (material) {
            m_detail_materials.push_back(material);
        } else {
            m_detail_materials.push_back("Data/Materials/default.xml");
        }
        detail_map_element = detail_map_element->NextSiblingElement();
    }

    TiXmlElement* detail_object_element = hDoc.FirstChildElement("Object").FirstChildElement("DetailObjects").FirstChildElement("DetailObject").Element();
    while (detail_object_element) {
        m_detail_object_layers.push_back(ReadDetailObjectLayerXML(detail_object_element));
        detail_object_element = detail_object_element->NextSiblingElement();
    }

    transparent = false;
    bush_collision = false;
    no_collision = false;
    terrain_fixed = false;
    double_sided = false;
    clamp_texture = false;
    dynamic = false;

    TiXmlElement* flags = hDoc.FirstChildElement("Object").FirstChildElement("flags").Element();
    if (flags) {
        const char* tf;
        tf = flags->Attribute("transparent");
        if (tf && (strcmp(tf, "true") == 0)) {
            transparent = true;
        }
        tf = flags->Attribute("no_collision");
        if (tf && (strcmp(tf, "true") == 0)) {
            no_collision = true;
        }
        tf = flags->Attribute("clamp_texture");
        if (tf && (strcmp(tf, "true") == 0)) {
            clamp_texture = true;
        }
        tf = flags->Attribute("bush_collision");
        if (tf && (strcmp(tf, "true") == 0)) {
            bush_collision = true;
        }
        tf = flags->Attribute("terrain_fixed");
        if (tf && strcmp(tf, "true") == 0) {
            terrain_fixed = true;
        }
        tf = flags->Attribute("dynamic");
        if (tf && strcmp(tf, "true") == 0) {
            dynamic = true;
        }
        tf = flags->Attribute("double_sided");
        if (tf && strcmp(tf, "true") == 0) {
            double_sided = true;
            LOGI << rel_path << " is double sided!" << std::endl;
        }
    }

    TiXmlElement* labelElem = hDoc.FirstChildElement("Object").FirstChildElement("label").Element();
    if (labelElem) {
        const char* label_cstr = labelElem->GetText();
        if (label_cstr) {
            label = labelElem->GetText();
        }
    }

    draw_near = 0.0f;
    draw_far = 0.0f;
    TiXmlElement* range = hDoc.FirstChildElement("Object").FirstChildElement("DrawRange").Element();
    if (range) {
        range->QueryFloatAttribute("near", &draw_near);
        range->QueryFloatAttribute("far", &draw_far);
    }

    crown_clusters = 0;
    crown_share = 1.0f;
    crown_least = 0.0436f;
    for (int i = 0; i < 4; ++i) {
        crown_by[i] = 1.0f;
        crown_heart[i % 3] = crown_spread[i % 2] = 0.0f;
    }
    TiXmlElement* crown = hDoc.FirstChildElement("Object").FirstChildElement("Crown").Element();
    if (crown) {
        crown->QueryIntAttribute("clusters", &crown_clusters);
        crown->QueryFloatAttribute("share", &crown_share);
        crown->QueryFloatAttribute("least", &crown_least);
        const char* by[4] = {"size", "size_up", "in", "in_up"};
        for (int i = 0; i < 4; ++i) {
            crown->QueryFloatAttribute(by[i], &crown_by[i]);
        }
        crown->QueryFloatAttribute("x", &crown_heart[0]);
        crown->QueryFloatAttribute("y", &crown_heart[1]);
        crown->QueryFloatAttribute("z", &crown_heart[2]);
        crown->QueryFloatAttribute("spread", &crown_spread[0]);
        crown->QueryFloatAttribute("spread_up", &crown_spread[1]);
    }

    card_at = -1.0f;
    card_until = false;
    card.clear();
    card_place = vec4(0.0f);
    card_through = vec3(0.42f);
    TiXmlElement* card_tag = hDoc.FirstChildElement("Object").FirstChildElement("Card").Element();
    if (card_tag) {
        card_tag->QueryFloatAttribute("at", &card_at);
        int until = 0;
        card_tag->QueryIntAttribute("until", &until);
        card_until = until != 0;
        card = card_tag->GetText() ? card_tag->GetText() : "";
        const char* place[4] = {"x", "y", "z", "radius"};
        const char* through[3] = {"r", "g", "b"};
        for (int i = 0; i < 4; ++i) card_tag->QueryFloatAttribute(place[i], &card_place[i]);
        for (int i = 0; i < 3; ++i) card_tag->QueryFloatAttribute(through[i], &card_through[i]);
    }

    gi_model.clear();
    gi_offset = vec3(0.0f);
    gi_tint = vec3(1.0f);
    TiXmlElement* gi = hDoc.FirstChildElement("Object").FirstChildElement("GiModel").Element();
    if (gi && gi->GetText()) {
        gi_model = gi->GetText();
        gi->QueryFloatAttribute("x", &gi_offset[0]);
        gi->QueryFloatAttribute("y", &gi_offset[1]);
        gi->QueryFloatAttribute("z", &gi_offset[2]);
        gi->QueryFloatAttribute("r", &gi_tint[0]);
        gi->QueryFloatAttribute("g", &gi_tint[1]);
        gi->QueryFloatAttribute("b", &gi_tint[2]);
    }

    color_tint = vec3(1.0f);

    TiXmlElement* ct = hDoc.FirstChildElement("Object").FirstChildElement("ColorTint").Element();
    if (ct) {
        ct->QueryFloatAttribute("r", &color_tint[0]);
        ct->QueryFloatAttribute("g", &color_tint[1]);
        ct->QueryFloatAttribute("b", &color_tint[2]);
    }

    TiXmlElement* ac = hDoc.FirstChildElement("Object").FirstChildElement("avg_color").Element();
    if (ac) {
        avg_color.resize(3);
        avg_color_srgb.resize(3);
        ac->QueryIntAttribute("r", &avg_color[0]);
        ac->QueryIntAttribute("g", &avg_color[1]);
        ac->QueryIntAttribute("b", &avg_color[2]);
        avg_color_srgb[0] = (int)(pow(avg_color[0] / 255.0f, 2.2f) * 255);
        avg_color_srgb[1] = (int)(pow(avg_color[1] / 255.0f, 2.2f) * 255);
        avg_color_srgb[2] = (int)(pow(avg_color[2] / 255.0f, 2.2f) * 255);
    } else {
        avg_color.resize(3, 200);
        avg_color_srgb.resize(3, 150);
    }

    XmlHelper::getNodeValue(doc, "Object/TranslucencyMap", translucency_map);
    pbr_map.clear();
    pbr_always = XmlHelper::getNodeValue(doc, "Object/MaterialMap", pbr_map) && !pbr_map.empty();
    m_detail_pbr_maps.clear();
    for (const std::string& layer : m_detail_color_maps) {
        m_detail_pbr_maps.push_back(PbrMapFor(layer));
        // (a layer with a material map beside it, "<colour map>_pbr.png": physically based in every level, with its
        // height in the map's alpha for parallax. Assets are given maps a few at a time, user 12-21)
        pbr_always = pbr_always || !m_detail_pbr_maps.back().empty();
    }
    rock = IsRock(rel_path);
    if (rock || (pbr_always && shader_name.find("#PBR") == std::string::npos)) {
        static const std::map<std::string, std::string> kOldNames = {  // (as EnvObject::Load writes them out)
            {"cubemap", "envobject #TANGENT"}, {"cubemapobj", "envobject"}, {"cubemapalpha", "envobject #TANGENT #ALPHA"},
            {"plant", "envobject #TANGENT #ALPHA #PLANT"}, {"plant_less_movement", "envobject #TANGENT #ALPHA #PLANT"},
            {"plant_foliage", "envobject #TANGENT #ALPHA #PLANT #NO_DECALS"}, {"detailmap4", "envobject #DETAILMAP4 #TANGENT"},
            {"detailmap4tangent", "envobject #DETAILMAP4 #TANGENT #BASE_TANGENT"}};
        auto old = kOldNames.find(shader_name);
        if (old != kOldNames.end()) {
            shader_name = old->second;
        }
        const bool ours = shader_name.compare(0, 9, "envobject") == 0;
        if (ours && pbr_always && shader_name.find("#PBR") == std::string::npos) {
            shader_name += " #PBR";
        } else if (!ours) {
            pbr_always = false;
        }
        if (ours && rock && shader_name.find("#ROCK") == std::string::npos) {
            shader_name += " #ROCK";
        }
    }
    if (pbr_map.empty()) {
        pbr_map = PbrMapFor(color_map);
    }
    wind_foot = vec4(0.0f);
    sways = shader_name.compare(0, 9, "envobject") == 0 && Weather::TreeWood(rel_path);
    if (sways) {
        shader_name += " #SWAYS";  // (envobject.vert: it leans in the wind with its leaves)
    }
    XmlHelper::getNodeValue(doc, "Object/WindMap", wind_map);
    XmlHelper::getNodeValue(doc, "Object/SharpnessMap", sharpness_map);

    if (clamp_texture) {
        Textures::Instance()->setWrap(GL_CLAMP_TO_EDGE);
    } else {
        Textures::Instance()->setWrap(GL_REPEAT);
    }
    color_map_texture = Engine::Instance()->GetAssetManager()->LoadSync<TextureAsset>(color_map, PX_SRGB, 0x0);
    if (color_map_texture.valid() == false) {
        return kLoadErrorMissingSubFile;
    }

    normal_map_texture = Engine::Instance()->GetAssetManager()->LoadSync<TextureAsset>(normal_map);
    if (normal_map_texture.valid() == false) {
        return kLoadErrorMissingSubFile;
    }

    if (!pbr_map.empty()) {
        pbr_map_texture = Engine::Instance()->GetAssetManager()->LoadSync<TextureAsset>(pbr_map);
        if (!pbr_map_texture.valid()) {
            return kLoadErrorMissingSubFile;
        }
    }

    if (translucency_map.empty() == false) {
        translucency_map_texture = Engine::Instance()->GetAssetManager()->LoadSync<TextureAsset>(translucency_map);
        if (translucency_map_texture.valid() == false) {
            return kLoadErrorMissingSubFile;
        }
    }

    return kLoadOk;
}

const char* ObjectFile::GetLoadErrorString() {
    switch (sub_error) {
        case 0:
            return "";
        case 1:
            return "Model name not found. Aborting object load.";
        case 2:
            return "Color map not found. Aborting object load.";
        case 3:
            return "Normal map not found. Aborting object load.";
        case 4:
            return "Shader name not found. Aborting object load.";
        default:
            return "Undefined error";
    }
}

void ObjectFile::Unload() {
}

void ObjectFile::Reload() {
    Load(path_, 0x0);
}

void ObjectFile::ReportLoad() {
}

void ObjectFile::ReturnPaths(PathSet& path_set) {
    path_set.insert("object " + path_);
    if (!model_name.empty()) {
        path_set.insert("model " + model_name);
    }
    if (!color_map.empty()) {
        path_set.insert("texture " + color_map);
    }
    if (!normal_map.empty()) {
        path_set.insert("texture " + normal_map);
    }
    if (!translucency_map.empty()) {
        path_set.insert("texture " + translucency_map);
    }
    if (!shader_name.empty()) {
        path_set.insert("shader " + GetShaderPath(shader_name, Shaders::Instance()->shader_dir_path, _vertex));
        path_set.insert("shader " + GetShaderPath(shader_name, Shaders::Instance()->shader_dir_path, _fragment));
    }
    if (!wind_map.empty()) {
        path_set.insert("image_sample " + wind_map);
    }
    if (!sharpness_map.empty()) {
        path_set.insert("image_sample " + sharpness_map);
    }
    if (!material_path.empty()) {
        // Materials::Instance()->ReturnRef(material_path)->ReturnPaths(path_set);
        Engine::Instance()->GetAssetManager()->LoadSync<Material>(material_path)->ReturnPaths(path_set);
    }
    if (!weight_map.empty()) {
        path_set.insert("texture " + weight_map);
    }
    if (!palette_map_path.empty()) {
        path_set.insert("texture " + palette_map_path);
    }
    for (auto& detail_color_map : m_detail_color_maps) {
        path_set.insert("texture " + detail_color_map);
    }
    for (auto& detail_normal_map : m_detail_normal_maps) {
        path_set.insert("texture " + detail_normal_map);
    }
    for (auto& detail_material : m_detail_materials) {
        // Materials::Instance()->ReturnRef(m_detail_materials[i])->ReturnPaths(path_set);
        Engine::Instance()->GetAssetManager()->LoadSync<Material>(detail_material)->ReturnPaths(path_set);
    }
    for (auto& detail_object_layer : m_detail_object_layers) {
        detail_object_layer.ReturnPaths(path_set);
    }
}

AssetLoaderBase* ObjectFile::NewLoader() {
    return new FallbackAssetLoader<ObjectFile>();
}
