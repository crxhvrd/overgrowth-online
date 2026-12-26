// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// Overgrowth Online: fur on a character. Its body is drawn again in thin layers, each a little further out, and every layer keeps only what
// the hairs that stand there cut out of it (Data/GLSL/fur.glsl). Where it grows the game's colour maps tell, fur apart from clothes, or
// outlines on the body's texture (Data/Fur/coats.txt). How long it is and which way it lies follow from the skeleton: from the nose back,
// down the trunk, out along arms, legs and ears; short on hands, ears and muzzle, long on the trunk and the tail.
#pragma once

#include <Graphics/textureref.h>
#include <Graphics/vbocontainer.h>
#include <Math/mat4.h>
#include <Math/vec3.h>
#include <Math/vec4.h>

#include <memory>
#include <string>
#include <vector>

class Model;
class Shaders;
class Skeleton;

class FurCoat {
   public:
    static const int kLods = 4;

    // What is known of that body's fur under those clothes; nothing: it has none, and the rest does nothing. `palette`: its colour map, and
    // what its four channels are
    void Find(const std::string& model_name, const std::string& color_map, const std::string& palette, const std::string* labels);
    bool Grows() const;
    // How it lies on this model (before its first draw; the first level of detail first)
    void Comb(const Model& model, int lod, const Skeleton& skeleton);

    // How many layers it takes at that size on the screen (pixels a metre): 0, too far off to be seen. `grown`: it goes down into the skin
    // as it gets there, 1 .. 0
    int Layers(float pixels, float* grown) const;
    // The hairs' swing: a bone's own speed and the wind push them, and they spring back. Once a frame
    void Swing(const std::vector<mat4>& bones, double now);
    const std::vector<vec4>& Pushed() const { return pushed_; }  // by bone, in the world

    // For the draw: its outlines as a texture, and the vertices' two attributes
    TextureRef Outlines();
    const VBOContainer& Up(int lod);   // which way is off the skin; how long it gets about there, metres
    const VBOContainer& Lie(int lod);  // which way it lies along it
    const VBOContainer& Faces(int lod);  // the triangles that have any
    unsigned Corners(int lod) const;
    void SetShells(Shaders* shaders, int layers, float grown, int bones_at) const;

   private:
    struct Coat;
    std::shared_ptr<Coat> coat_;  // (one for all of a kind in the same clothes)
    std::vector<vec3> was_, swing_, speed_;
    std::vector<vec4> pushed_;
    double when_ = -1.0;
};
