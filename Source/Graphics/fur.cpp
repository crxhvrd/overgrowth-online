// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
#include "fur.h"

#include <Graphics/model.h>
#include <Graphics/shaders.h>
#include <Graphics/skeleton.h>
#include <Graphics/textures.h>
#include <Graphics/temporal.h>
#include <Compat/fileio.h>
#include <Images/stbimage_wrapper.h>
#include <Internal/filesystem.h>
#include <Internal/timer.h>
#include <Logging/logdata.h>
#include <Math/vec2math.h>
#include <Math/vec3math.h>
#include <Weather/air.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <sstream>

extern Timer game_timer;

namespace {

const int kSide = 512;
const float kLongest = 0.050f;  // metres (fur.glsl has it too)

// How a kind's fur differs from a rabbit's (Data/Fur/coats.txt has what each word means)
struct Look {
    float longer = 1.0f, thick = 1.0f, dense = 1.0f, tufts = 1.0f, flat = 0.0f, gloss = 1.0f, uneven = 1.0f, under = 0.0f, mane = 0.0f;
    float* Named(const std::string& word) {
        return word == "thick" ? &thick : word == "dense" ? &dense : word == "tufts" ? &tufts : word == "flat" ? &flat : word == "gloss" ? &gloss
             : word == "uneven" ? &uneven : word == "under" ? &under : word == "mane" ? &mane : nullptr;
    }
};

struct Shape {
    float mm = 0.0f;  // 0: bare; below: fur, as long as the body tells
    std::vector<vec2> points;  // 0 .. 1, from the texture's upper left
};

// How the fur grows under one kind of clothes
struct Outfit {
    std::string map, channels;  // the game's colour map that tells fur from clothes, and which of its channels are fur
    bool all = false;           // fur wherever no shape says otherwise
    std::vector<Shape> shapes;
    bool Outlined() const {     // the shapes alone tell all of it
        for (const Shape& shape : shapes) {
            if (shape.mm > 0.0f) {
                return map.empty() && !all;
            }
        }
        return false;
    }
};
struct Book {
    std::map<std::string, Outfit> outfits;            // by body or by colour texture
    std::vector<std::pair<std::string, Look>> kinds;  // what is in the body's name, and what its fur is like
};

std::string Plain(std::string path) {
    for (char& c : path) {
        c = c == '\\' ? '/' : (char)tolower((unsigned char)c);
    }
    return path;
}

// Data/Fur/coats.txt (it tells how it is written)
const Book& Known() {
    static Book book;
    static bool read = false;
    if (read) {
        return book;
    }
    read = true;
    char path[kPathSize];
    if (FindFilePath("Data/Fur/coats.txt", path, kPathSize, kDataPaths | kModPaths, false) == -1) {
        return book;
    }
    std::ifstream file;
    my_ifstream_open(file, path);
    std::string line;
    std::vector<std::string> names;
    while (std::getline(file, line)) {
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        std::string word;
        if (!(words >> word)) {
            continue;
        }
        if (word == "on") {
            names.clear();
            while (words >> word) {
                names.push_back(Plain(word));
                book.outfits[names.back()];
            }
        } else if (word == "kind") {
            Look look;
            words >> look.longer;
            while (words >> word) {
                float* const named = look.Named(word);
                if (named) {
                    words >> *named;
                } else {
                    book.kinds.push_back({Plain(word), look});
                }
            }
        } else if (word == "map" || word == "all") {
            std::string map, channels;
            words >> map >> channels;
            for (const std::string& name : names) {
                Outfit& outfit = book.outfits[name];
                outfit.all = word == "all";
                outfit.map = map;
                outfit.channels = channels;
            }
        } else if (word == "both" || word == "one") {
            Shape shape;
            std::string mm;
            words >> mm;
            shape.mm = mm == "fur" ? -1.0f : (float)atof(mm.c_str());
            vec2 at;
            while (words >> at[0] >> at[1]) {
                shape.points.push_back(at * 0.01f);
            }
            if (shape.points.size() < 3) {
                continue;
            }
            for (const std::string& name : names) {
                book.outfits[name].shapes.push_back(shape);
                if (word == "both") {
                    Shape other = shape;
                    for (vec2& p : other.points) {
                        p[0] = 1.0f - p[0];
                    }
                    book.outfits[name].shapes.push_back(other);
                }
            }
        } else {
            LOGW << "Data/Fur/coats.txt: what is \"" << word << "\"?" << std::endl;
        }
    }
    return book;
}

unsigned Number(const unsigned char* from, int bytes) {
    unsigned number = 0;
    for (int i = 0; i < bytes; ++i) {
        number |= (unsigned)from[i] << (8 * i);
    }
    return number;
}

// Where a colour map (of the player's own game or mods) has those channels ("rgba", some of them): kSide x kSide, from the upper left
std::vector<unsigned char> ReadMap(const std::string& map, const std::string& channels) {
    std::vector<unsigned char> mask;
    char path[kPathSize];
    if (FindFilePath((map + "_converted.dds").c_str(), path, kPathSize, kAnyPath, false) == -1 && FindFilePath(map.c_str(), path, kPathSize, kAnyPath, false) == -1) {
        return mask;
    }
    std::ifstream file;
    my_ifstream_open(file, path, std::ios::in | std::ios::binary);
    const std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::vector<unsigned char> pixels;
    int wide = 0, high = 0;
    if (data.size() > 128 && memcmp(data.data(), "DDS ", 4) == 0) {
        const bool dxt5 = memcmp(&data[84], "DXT5", 4) == 0;
        if (!dxt5 && memcmp(&data[84], "DXT1", 4) != 0) {
            return mask;
        }
        high = (int)Number(&data[12], 4);
        wide = (int)Number(&data[16], 4);
        size_t at = 128;
        const size_t size = dxt5 ? 16 : 8;
        if (wide < 4 || high < 4 || wide > 16384 || high > 16384) {
            return mask;
        }
        // (as small as will do)
        for (int left = (int)Number(&data[28], 4); left > 1 && wide > kSide && high > kSide; --left) {
            at += (size_t)((wide + 3) / 4) * ((high + 3) / 4) * size;
            wide /= 2;
            high /= 2;
        }
        const int across = (wide + 3) / 4, down = (high + 3) / 4;
        if (at + (size_t)across * down * size > data.size()) {
            return mask;
        }
        pixels.resize((size_t)wide * high * 4);
        for (int block = 0; block < across * down; ++block) {
            const unsigned char* from = &data[at + block * size];
            int alphas[8] = {255, 255, 255, 255, 255, 255, 255, 255};
            unsigned long long alpha_bits = 0;
            if (dxt5) {
                alphas[0] = from[0];
                alphas[1] = from[1];
                const int steps = from[0] > from[1] ? 7 : 5;
                for (int i = 1; i < steps; ++i) {
                    alphas[1 + i] = ((steps - i) * from[0] + i * from[1]) / steps;
                }
                if (steps == 5) {
                    alphas[6] = 0;
                    alphas[7] = 255;
                }
                alpha_bits = Number(from + 2, 3) | (unsigned long long)Number(from + 5, 3) << 24;
                from += 8;
            }
            const unsigned ends[2] = {Number(from, 2), Number(from + 2, 2)}, bits = Number(from + 4, 4);
            int colors[4][3];
            for (int i = 0; i < 2; ++i) {
                colors[i][0] = (int)(ends[i] >> 11) * 255 / 31;
                colors[i][1] = (int)(ends[i] >> 5 & 63) * 255 / 63;
                colors[i][2] = (int)(ends[i] & 31) * 255 / 31;
            }
            for (int c = 0; c < 3; ++c) {
                const bool four = dxt5 || ends[0] > ends[1];
                colors[2][c] = four ? (2 * colors[0][c] + colors[1][c]) / 3 : (colors[0][c] + colors[1][c]) / 2;
                colors[3][c] = four ? (colors[0][c] + 2 * colors[1][c]) / 3 : 0;
            }
            for (int i = 0; i < 16; ++i) {
                const int x = block % across * 4 + i % 4, y = block / across * 4 + i / 4;
                if (x < wide && y < high) {
                    unsigned char* to = &pixels[((size_t)y * wide + x) * 4];
                    for (int c = 0; c < 3; ++c) {
                        to[c] = (unsigned char)colors[bits >> (2 * i) & 3][c];
                    }
                    to[3] = (unsigned char)alphas[alpha_bits >> (3 * i) & 7];
                }
            }
        }
    } else if (!data.empty()) {
        int kinds = 0;
        unsigned char* loaded = stbi_load_from_memory(data.data(), (int)data.size(), &wide, &high, &kinds, 4);
        if (!loaded) {
            return mask;
        }
        pixels.assign(loaded, loaded + (size_t)wide * high * 4);
        stbi_image_free(loaded);
    }
    if (pixels.empty()) {
        return mask;
    }
    mask.assign((size_t)kSide * kSide, 0);
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) {
            const unsigned char* pixel = &pixels[((size_t)(y * high / kSide) * wide + x * wide / kSide) * 4];
            int sum = 0;
            for (char channel : channels) {
                const size_t which = std::string("rgba").find(channel);
                sum += which == std::string::npos ? 0 : pixel[which];
            }
            mask[(size_t)y * kSide + x] = sum > 127 ? 255 : 0;
        }
    }
    return mask;
}

// Which of a colour map's channels are fur, by the names its maker gave them
std::string FurChannels(const std::string* labels) {
    std::string channels;
    bool fur = false;
    for (int i = 0; i < 4; ++i) {
        const std::string label = Plain(labels[i]);
        fur = fur || label.find("fur") != std::string::npos;
        for (const char* part : {"fur", "pelt", "spot", "back", "neck", "legs"}) {
            if (label.find(part) != std::string::npos) {
                channels += "rgba"[i];
                break;
            }
        }
    }
    return fur ? channels : std::string();
}

void Fill(std::vector<float>& to, const Shape& shape) {
    float low = 1.0f, high = 0.0f;
    for (const vec2& p : shape.points) {
        low = std::min(low, p[1]);
        high = std::max(high, p[1]);
    }
    const float much = std::min(1.0f, shape.mm * 0.001f / kLongest);
    std::vector<float> cuts;
    for (int y = std::max(0, (int)(low * kSide) - 1); y <= std::min(kSide - 1, (int)(high * kSide) + 1); ++y) {
        const float at = (y + 0.5f) / kSide;
        cuts.clear();
        for (size_t i = 0; i < shape.points.size(); ++i) {
            const vec2 &a = shape.points[i], &b = shape.points[(i + 1) % shape.points.size()];
            if ((a[1] <= at) != (b[1] <= at)) {
                cuts.push_back(a[0] + (b[0] - a[0]) * (at - a[1]) / (b[1] - a[1]));
            }
        }
        std::sort(cuts.begin(), cuts.end());
        for (size_t i = 0; i + 1 < cuts.size(); i += 2) {
            const int from = std::max(0, (int)std::ceil(cuts[i] * kSide - 0.5f)), to_x = std::min(kSide, (int)std::ceil(cuts[i + 1] * kSide - 0.5f));
            for (int x = from; x < to_x; ++x) {
                to[(size_t)y * kSide + x] = much;
            }
        }
    }
}

// Shorter towards what is bare: its neighbours' mean, twice, but never where nothing grows
void Soften(std::vector<float>& map) {
    std::vector<float> was;
    const int reach = 3;
    for (int turn = 0; turn < 4; ++turn) {
        was = map;
        const int step = turn % 2 == 0 ? 1 : kSide;
        for (int y = 0; y < kSide; ++y) {
            for (int x = 0; x < kSide; ++x) {
                const size_t i = (size_t)y * kSide + x;
                if (was[i] <= 0.0f) {
                    continue;
                }
                float sum = 0.0f;
                for (int k = -reach; k <= reach; ++k) {
                    const int at = std::max(0, std::min(kSide - 1, (step == 1 ? x : y) + k));
                    sum += was[step == 1 ? (size_t)y * kSide + at : (size_t)at * kSide + x];
                }
                map[i] = sum / (2 * reach + 1);
            }
        }
    }
}

vec3 Along(const vec3& v, const vec3& n) {
    return v - n * dot(v, n);
}

vec3 Unit(const vec3& v, const vec3& otherwise) {
    const float far = length(v);
    return far > 1e-5f ? v / far : otherwise;
}

float Rise(float from, float to, float at) {
    const float t = std::max(0.0f, std::min(1.0f, (at - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

int Wrapped(float at) {
    return (int)((at - std::floor(at)) * kSide) & (kSide - 1);
}

// A triangle of the body on its texture, and how long the fur is at its corners, where the map says there is some
void Spread(std::vector<float>& to, const std::vector<unsigned char>& mask, const vec2* corners, const float* much) {
    vec2 p[3];
    for (int i = 0; i < 3; ++i) {
        p[i] = corners[i] * (float)kSide;
    }
    const float area = (p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1]);
    if (std::abs(area) < 1e-6f) {
        return;
    }
    const int x0 = (int)std::floor(std::min(p[0][0], std::min(p[1][0], p[2][0]))) - 1, x1 = (int)std::ceil(std::max(p[0][0], std::max(p[1][0], p[2][0]))) + 1;
    const int y0 = (int)std::floor(std::min(p[0][1], std::min(p[1][1], p[2][1]))) - 1, y1 = (int)std::ceil(std::max(p[0][1], std::max(p[1][1], p[2][1]))) + 1;
    if (x1 - x0 > kSide + 2 || y1 - y0 > kSide + 2) {
        return;
    }
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float at_x = x + 0.5f, at_y = y + 0.5f;
            float part[3], sum = 0.0f;
            bool in = true;
            for (int i = 0; i < 3 && in; ++i) {
                const vec2 &a = p[(i + 1) % 3], &b = p[(i + 2) % 3];
                part[i] = ((b[0] - a[0]) * (at_y - a[1]) - (at_x - a[0]) * (b[1] - a[1])) / area;
                in = part[i] * std::abs(area) > -1.5f * length(b - a);  // (a texel and a half over its edges)
                part[i] = std::max(0.0f, part[i]);
                sum += part[i];
            }
            const size_t to_at = (size_t)(y & (kSide - 1)) * kSide + (x & (kSide - 1));
            if (in && sum > 0.0f && mask[to_at] > 127) {
                to[to_at] = (much[0] * part[0] + much[1] * part[1] + much[2] * part[2]) / sum;
            }
        }
    }
}

}  // namespace

// What all of one kind, dressed the same, share
struct FurCoat::Coat {
    struct Combed {
        std::vector<vec4> up, lie;
        std::vector<unsigned> faces;
        VBOContainer up_vbo, lie_vbo, faces_vbo;
        bool done = false;
    };
    bool grows = false;
    Look look;
    std::vector<unsigned char> mask;     // where there is fur (none: the outlines tell)
    std::vector<Shape> shapes;
    std::vector<unsigned char> longest;  // kSide x kSide, its length there, 1/255 of kLongest
    TextureRef texture;
    Combed combed[kLods];
    std::vector<vec3> middles;  // of the bones, on the model as it stands

    float LongAt(float u, float v) const {
        return longest[(size_t)Wrapped(1.0f - v) * kSide + Wrapped(u)] * (kLongest / 255.0f);
    }
    // `map`: how long it gets, by the body or nothing yet; the outlines over it
    void Outline(std::vector<float>& map) {
        for (const Shape& shape : shapes) {
            if (shape.mm >= 0.0f) {
                Fill(map, shape);
            }
        }
        Soften(map);
        longest.resize(map.size());
        for (size_t i = 0; i < map.size(); ++i) {
            longest[i] = (unsigned char)(std::min(1.0f, map[i]) * 255.0f + 0.5f);
        }
    }
};

void FurCoat::Find(const std::string& model_name, const std::string& color_map, const std::string& palette, const std::string* labels) {
    static std::map<std::string, std::weak_ptr<Coat>> coats;
    static std::mutex mutex;
    std::lock_guard<std::mutex> lock(mutex);
    const std::string body = Plain(model_name), color = Plain(color_map);
    std::weak_ptr<Coat>& known = coats[body + "|" + color];
    coat_ = known.lock();
    if (coat_) {
        return;
    }
    coat_ = std::make_shared<Coat>();
    known = coat_;
    const Book& book = Known();
    for (const auto& kind : book.kinds) {
        if (body.find(kind.first) != std::string::npos) {
            coat_->look = kind.second;
        }
    }
    auto found = book.outfits.find(color);
    if (found == book.outfits.end()) {
        found = book.outfits.find(Plain(palette));
    }
    if (found == book.outfits.end()) {
        found = book.outfits.find(body);
    }
    const Outfit outfit = found == book.outfits.end() ? Outfit() : found->second;
    coat_->shapes = outfit.shapes;
    if (outfit.Outlined()) {
        std::vector<float> map((size_t)kSide * kSide, 0.0f);
        coat_->Outline(map);
        coat_->grows = true;
        return;
    }
    std::vector<float> told((size_t)kSide * kSide, 0.0f);
    bool any_told = false;
    for (Shape shape : outfit.shapes) {
        if (shape.mm < 0.0f) {
            shape.mm = 1000.0f;
            Fill(told, shape);
            any_told = true;
        }
    }
    if (outfit.all) {
        coat_->mask.assign((size_t)kSide * kSide, 255);
    } else if (any_told) {
        coat_->mask.resize(told.size());
        for (size_t i = 0; i < told.size(); ++i) {
            coat_->mask[i] = told[i] > 0.0f ? 255 : 0;
        }
    } else {
        const std::string channels = outfit.map.empty() ? FurChannels(labels) : outfit.channels;
        if (!channels.empty()) {
            coat_->mask = ReadMap(outfit.map.empty() ? palette : outfit.map, channels);
        }
    }
    // (what the shapes say is bare is so on the map too: eyes are told by it)
    std::vector<float> cut(coat_->mask.size(), 1.0f);
    for (const Shape& shape : outfit.shapes) {
        if (shape.mm == 0.0f && !cut.empty()) {
            Fill(cut, shape);
        }
    }
    for (size_t i = 0; i < cut.size(); ++i) {
        if (cut[i] <= 0.0f) {
            coat_->mask[i] = 0;
        }
    }
    coat_->grows = !coat_->mask.empty();
}

bool FurCoat::Grows() const {
    return coat_ && coat_->grows;
}

void FurCoat::Comb(const Model& model, int lod, const Skeleton& skeleton) {
    const size_t verts = model.vertices.size() / 3;
    if (!Grows() || lod >= kLods || coat_->combed[lod].done || verts == 0 || model.bone_ids.size() != verts || model.tex_coords.size() < verts * 2) {
        return;
    }
    Coat& coat = *coat_;
    Coat::Combed& combed = coat.combed[lod];
    combed.done = true;

    // One for each place, however many vertices the texture's seams make of it: no crack opens between them
    std::map<std::array<float, 3>, int> places;
    std::vector<int> place(verts);
    std::vector<vec3> at;
    for (size_t i = 0; i < verts; ++i) {
        const std::array<float, 3> key = {model.vertices[i * 3], model.vertices[i * 3 + 1], model.vertices[i * 3 + 2]};
        const auto put = places.insert({key, (int)at.size()});
        if (put.second) {
            at.push_back(vec3(key[0], key[1], key[2]));
        }
        place[i] = put.first->second;
    }
    std::vector<vec3> up(at.size(), vec3(0.0f));
    std::vector<float> lengths(at.size(), 0.0f);
    float volume = 0.0f;
    for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
        const int a = place[model.faces[i]], b = place[model.faces[i + 1]], c = place[model.faces[i + 2]];
        const vec3 n = cross(at[b] - at[a], at[c] - at[a]);
        volume += dot(at[a], n);
        up[a] += n;
        up[b] += n;
        up[c] += n;
    }
    for (vec3& n : up) {
        n = Unit(n, vec3(0.0f, 1.0f, 0.0f)) * (volume < 0.0f ? -1.0f : 1.0f);
    }

    // The bones: which end is whose, and which way hair goes from it
    const size_t bones = skeleton.physics_bones.size();
    std::vector<vec3> way(bones, vec3(0.0f, -1.0f, 0.0f));  // (the trunk: down)
    std::vector<char> is_head(bones, 0);
    std::vector<float> long_on(bones, 19.0f);               // (how long it gets there: the trunk's, millimetres)
    std::vector<char> is_ear(bones, 0);
    std::vector<vec3>& middles = coat.middles;
    middles.assign(bones, vec3(0.0f));
    auto ends = [&](size_t bone, vec3* a, vec3* b) {
        const Bone& of = skeleton.bones[skeleton.physics_bones[bone].bone];
        *a = skeleton.points[of.points[0]];
        *b = skeleton.points[of.points[1]];
    };
    for (size_t i = 0; i < bones; ++i) {
        vec3 a, b;
        ends(i, &a, &b);
        middles[i] = (a + b) * 0.5f;
    }
    for (const char* limb : {"leftarm", "rightarm", "left_leg", "right_leg", "leftear", "rightear", "tail"}) {
        const auto found = skeleton.simple_ik_bones.find(limb);
        if (found == skeleton.simple_ik_bones.end()) {
            continue;
        }
        int bone = found->second.bone_id;
        const std::string name = limb;
        const bool ear = name.find("ear") != std::string::npos, tail = name == "tail";
        for (int i = 0; i < found->second.chain_length && bone >= 0 && bone < (int)bones; ++i) {
            const int parent = skeleton.parents[bone];
            vec3 a, b;
            ends(bone, &a, &b);
            if (parent >= 0 && distance_squared(b, middles[parent]) < distance_squared(a, middles[parent])) {
                std::swap(a, b);
            }
            way[bone] = Unit(b - a, vec3(0.0f, -1.0f, 0.0f));
            // (hands and feet short, longer up the limb)
            const float up_it = (i + 0.5f) / std::max(1, (int)found->second.chain_length);
            long_on[bone] = ear ? 6.5f : tail ? 28.0f : i == 0 ? 6.0f : 9.0f + 8.0f * up_it;
            is_ear[bone] = ear;
            bone = parent;
        }
    }
    int head = -1;
    {
        const auto found = skeleton.simple_ik_bones.find("head");
        if (found != skeleton.simple_ik_bones.end()) {
            head = found->second.bone_id;
        }
    }
    vec3 nose(0.0f, 0.0f, -1e9f), neck(0.0f);
    float head_long = 0.0f;
    if (head >= 0) {
        is_head[head] = 1;
        vec3 top;
        ends(head, &neck, &top);
        const int parent = skeleton.parents[head];
        if (parent >= 0 && distance_squared(top, middles[parent]) < distance_squared(neck, middles[parent])) {
            std::swap(neck, top);
        }
        head_long = length(top - neck);
        for (size_t i = 0; i < verts; ++i) {
            const vec4 &ids = model.bone_ids[i], &much = model.bone_weights[i];
            if ((int)ids[0] == head && much[0] > 0.7f && at[place[i]][2] > nose[2]) {
                nose = at[place[i]];
            }
        }
    }

    if (coat.longest.empty()) {
        // No outlines tell how long: the body does. First what is bare and by itself: eyes, teeth
        std::vector<int> part(at.size());
        for (size_t i = 0; i < part.size(); ++i) {
            part[i] = (int)i;
        }
        auto whole = [&part](int i) {
            while (part[i] != i) {
                part[i] = part[part[i]];
                i = part[i];
            }
            return i;
        };
        for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
            for (int k = 1; k < 3; ++k) {
                part[whole(place[model.faces[i]])] = whole(place[model.faces[i + k]]);
            }
        }
        std::vector<char> furred(at.size(), 0);
        for (size_t i = 0; i < verts; ++i) {
            if (coat.mask[(size_t)Wrapped(1.0f - model.tex_coords[i * 2 + 1]) * kSide + Wrapped(model.tex_coords[i * 2])] > 127) {
                furred[whole(place[i])] = 1;
            }
        }
        std::vector<vec3> bare;
        for (size_t i = 0; i < verts; ++i) {
            const int bone = (int)model.bone_ids[i][0];
            if (bone >= 0 && bone < (int)bones && is_head[bone] && !furred[whole(place[i])]) {
                bare.push_back(at[place[i]]);
            }
        }
        std::vector<float> much(verts, 0.0f);
        for (size_t i = 0; i < verts; ++i) {
            const vec3& here = at[place[i]];
            float sum = 0.0f, weights = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const int bone = (int)model.bone_ids[i][k];
                const float weight = model.bone_weights[i][k];
                if (bone < 0 || bone >= (int)bones || weight <= 0.0f) {
                    continue;
                }
                float mm = long_on[bone];
                if (is_ear[bone] && up[place[i]][2] > 0.35f) {
                    mm = 2.5f;  // (its inside)
                }
                if (is_head[bone]) {
                    // the muzzle short, the back of the head long, nothing on the nose and at the eyes
                    const float off = length(here - nose);
                    mm = 1.5f + 11.5f * Rise(0.02f, 0.20f, off);
                    float close = 1e9f;
                    for (const vec3& p : bare) {
                        close = std::min(close, distance_squared(p, here));
                    }
                    mm *= Rise(0.004f, 0.012f, off) * Rise(0.002f, 0.035f, std::sqrt(close));
                }
                if (coat.look.mane > 0.0f && !is_ear[bone] && long_on[bone] == 19.0f) {
                    // (round the neck, over the shoulders and some way down the back; less in front)
                    const float over = 1.0f - Rise(0.6f, 2.6f, length(here - neck) / std::max(0.01f, head_long));
                    mm *= 1.0f + coat.look.mane * over * (up[place[i]][2] > 0.3f ? 0.5f : 1.0f);
                }
                sum += mm * weight;
                weights += weight;
            }
            much[i] = weights > 0.0f ? sum / weights * coat.look.longer * 0.001f / kLongest : 0.0f;
        }
        std::vector<float> map((size_t)kSide * kSide, 0.0f);
        for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
            vec2 corners[3];
            float high[3];
            for (int k = 0; k < 3; ++k) {
                const unsigned vert = model.faces[i + k];
                corners[k] = vec2(model.tex_coords[vert * 2], 1.0f - model.tex_coords[vert * 2 + 1]);
                high[k] = much[vert];
            }
            Spread(map, coat.mask, corners, high);
        }
        coat.Outline(map);
    }

    std::vector<vec3> lie(at.size(), vec3(0.0f));
    for (size_t i = 0; i < verts; ++i) {
        const int p = place[i];
        lengths[p] = std::max(lengths[p], coat.LongAt(model.tex_coords[i * 2], model.tex_coords[i * 2 + 1]));
        vec3 goes(0.0f);
        for (int k = 0; k < 4; ++k) {
            const int bone = (int)model.bone_ids[i][k];
            if (bone < 0 || bone >= (int)bones) {
                continue;
            }
            goes += (is_head[bone] ? Unit(at[p] - nose + vec3(0.0f, -0.03f, 0.0f), vec3(0.0f, 0.0f, -1.0f)) : way[bone]) * model.bone_weights[i][k];
        }
        lie[p] = Along(goes, up[p]);
    }
    // Smooth over the skin (where it faces the way the hair goes there is none of its own), and as long as the longest close by, so that
    // the layers reach where the outlines say
    std::vector<std::vector<int>> next(at.size());
    for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
        for (int k = 0; k < 3; ++k) {
            const int a = place[model.faces[i + k]], b = place[model.faces[i + (k + 1) % 3]];
            next[a].push_back(b);
            next[b].push_back(a);
        }
    }
    std::vector<vec3> smooth;
    for (int turn = 0; turn < 6; ++turn) {
        smooth = lie;
        for (size_t p = 0; p < at.size(); ++p) {
            vec3 sum(0.0f);
            for (int n : next[p]) {
                sum += lie[n];
            }
            smooth[p] = Along(lie[p] + sum * (1.0f / std::max<size_t>(1, next[p].size())), up[p]) * 0.5f;
        }
        lie.swap(smooth);
    }
    std::vector<float> longest = lengths;
    for (size_t p = 0; p < at.size(); ++p) {
        for (int n : next[p]) {
            longest[p] = std::max(longest[p], lengths[n]);
        }
    }

    combed.faces.clear();
    combed.up.resize(verts);
    combed.lie.resize(verts);
    for (size_t i = 0; i < verts; ++i) {
        const int p = place[i];
        const vec3 along = Unit(lie[p], Unit(Along(vec3(0.0f, -1.0f, 0.001f), up[p]), vec3(0.0f, 0.0f, -1.0f)));
        combed.up[i] = vec4(up[p], longest[p]);
        combed.lie[i] = vec4(along, 0.0f);
    }
    // (only those: a layer over the clothes would lie right on them, and be drawn as they are)
    for (size_t i = 0; i + 2 < model.faces.size(); i += 3) {
        if (lengths[place[model.faces[i]]] + lengths[place[model.faces[i + 1]]] + lengths[place[model.faces[i + 2]]] > 0.0f) {
            combed.faces.insert(combed.faces.end(), {model.faces[i], model.faces[i + 1], model.faces[i + 2]});
        }
    }
}

int FurCoat::Layers(float pixels, float* grown) const {
    const float tall = Grows() ? pixels * 0.016f * coat_->look.longer : 0.0f;  // (what its common length is on the screen)
    if (tall < 0.55f) {
        return 0;
    }
    *grown = std::min(1.0f, (tall - 0.55f) / 0.6f);
    return std::max(4, std::min(28, (int)(3.0f + tall * 1.9f)));
}

void FurCoat::Swing(const std::vector<mat4>& bones, double now) {
    if (when_ == now && pushed_.size() == bones.size()) {
        return;
    }
    float seconds = (float)(now - when_);
    const bool fresh = when_ < 0.0 || seconds <= 0.0f || seconds > 0.25f || was_.size() != bones.size();
    when_ = now;
    if (fresh) {
        was_.resize(bones.size());
        swing_.assign(bones.size(), vec3(0.0f));
        speed_.assign(bones.size(), vec3(0.0f));
        pushed_.assign(bones.size(), vec4(0.0f, 0.0f, 0.0f, 0.0f));
    }
    const vec4 wind = Weather::Bends();
    const float speed = length(vec2(wind[0], wind[1]));
    for (size_t i = 0; i < bones.size(); ++i) {
        const vec3 at = bones[i] * (coat_ && i < coat_->middles.size() ? coat_->middles[i] : vec3(0.0f));
        vec3 moved = fresh ? vec3(0.0f) : (at - was_[i]) / seconds;
        was_[i] = at;
        const float fast = length(moved);
        if (fast > 9.0f) {
            moved *= 9.0f / fast;
        }
        // what the air does to it: the wind that comes, less its own way through it; then its weight
        vec3 air_by = moved * -1.0f;
        if (speed > 0.001f) {
            air_by += vec3(wind[0], 0.0f, wind[1]) * (Weather::Push(Weather::Gust(at[0], at[2])) * 10.0f / speed);
        }
        vec3 wants = air_by * 0.16f + vec3(0.0f, -0.22f, 0.0f);
        const float much = length(wants);
        wants *= 1.0f / (1.0f + 0.55f * much);
        const float pace = 15.0f, loss = 0.42f;
        for (float left = fresh ? 0.0f : seconds; left > 0.0f; left -= 1.0f / 120.0f) {
            const float step = std::min(left, 1.0f / 120.0f);
            speed_[i] += ((wants - swing_[i]) * (pace * pace) - speed_[i] * (2.0f * loss * pace)) * step;
            swing_[i] += speed_[i] * step;
        }
        if (fresh) {
            swing_[i] = vec3(0.0f, -0.22f, 0.0f);
        }
        pushed_[i] = vec4(swing_[i], speed);
    }
}

TextureRef FurCoat::Outlines() {
    TextureRef& texture = coat_->texture;
    const std::vector<unsigned char>& longest = coat_->longest;
    if (!texture.valid()) {
        std::vector<unsigned char> data(longest.size() * 4, 255);
        for (size_t i = 0; i < longest.size(); ++i) {
            data[i * 4] = longest[i];
        }
        Textures* textures = Textures::Instance();
        texture = textures->makeTexture(kSide, kSide, GL_RGBA8, GL_RGBA, false, data.data());
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) {
            textures->SetSamplingParameter(texture, wrap, GL_REPEAT);
        }
        textures->SetSamplingParameter(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        textures->SetSamplingParameter(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        textures->SetTextureName(texture, "Fur outlines");
    }
    return texture;
}

const VBOContainer& FurCoat::Up(int lod) {
    Coat::Combed& combed = coat_->combed[lod];
    if (!combed.up_vbo.valid() && !combed.up.empty()) {
        combed.up_vbo.Fill(kVBOFloat | kVBOStatic, (GLuint)(combed.up.size() * sizeof(vec4)), combed.up.data());
    }
    return combed.up_vbo;
}

const VBOContainer& FurCoat::Lie(int lod) {
    Coat::Combed& combed = coat_->combed[lod];
    if (!combed.lie_vbo.valid() && !combed.lie.empty()) {
        combed.lie_vbo.Fill(kVBOFloat | kVBOStatic, (GLuint)(combed.lie.size() * sizeof(vec4)), combed.lie.data());
    }
    return combed.lie_vbo;
}

const VBOContainer& FurCoat::Faces(int lod) {
    Coat::Combed& combed = coat_->combed[lod];
    if (!combed.faces_vbo.valid() && !combed.faces.empty()) {
        combed.faces_vbo.Fill(kVBOElement | kVBOStatic, (GLuint)(combed.faces.size() * sizeof(unsigned)), combed.faces.data());
    }
    return combed.faces_vbo;
}

unsigned FurCoat::Corners(int lod) const {
    return Grows() ? (unsigned)coat_->combed[lod].faces.size() : 0;
}

void FurCoat::SetShells(Shaders* shaders, int layers, float grown, int bones_at) const {
    // (all of them up or down by part of the step between two, another each frame: blended, they are hairs without steps)
    const vec2 jitter = Temporal::InScene() ? Temporal::JitterPixels() : vec2(0.0f);
    const float part = jitter[0] + jitter[1];
    shaders->SetUniformVec4("fur_shells", vec4((float)layers + part - std::floor(part + 0.5f), 1.0f / std::max(1, layers), game_timer.GetRenderTime(), grown));
    shaders->SetUniformInt("fur_base", bones_at);
    const Look look = coat_ ? coat_->look : Look();
    shaders->SetUniformVec4("fur_hair", vec4(0.0011f * look.thick, look.dense, 0.0085f * (0.5f + 0.5f * look.tufts), std::min(0.65f, 0.30f * look.tufts)));
    shaders->SetUniformVec4("fur_kind", vec4(look.flat, look.gloss, look.under, look.uneven));
}
