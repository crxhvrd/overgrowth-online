//-----------------------------------------------------------------------------
//           Name: ambienttriangle.h
//      Developer: Wolfire Games LLC
//    Description:
//        License: Read below
//-----------------------------------------------------------------------------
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

#include <Math/vec3.h>

#include <atomic>
#include <string>

// Overgrowth Online: how loud they all are (level.cpp, "oo_day_sounds"); 1 again with each level
extern std::atomic<float> g_ambient_triangle_gain;

struct AmbientTriangle {
    std::string path;
    unsigned long handles[3];
    vec3 rel_dir[3];
    float vol[3];
};
