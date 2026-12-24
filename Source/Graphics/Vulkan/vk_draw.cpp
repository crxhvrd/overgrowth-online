//-----------------------------------------------------------------------------
//           Name: vk_draw.cpp
//      Developer: Overgrowth Online (crxhvrd)
//    Description: See vk_draw.h
//        License: Apache-2.0, like the rest of the engine (see LICENSE)
//-----------------------------------------------------------------------------
#include <Graphics/Vulkan/vk_frame.h>
#include <volk.h>

#include "vk_draw.h"

#include <Graphics/Vulkan/vk_backend.h>
#include <Graphics/Vulkan/vk_compile.h>
#include <Graphics/Vulkan/vk_gl.h>
#include <Graphics/Vulkan/vk_programs.h>
#include <Graphics/Vulkan/vk_queries.h>
#include <Graphics/Vulkan/vk_rt.h>
#include <Graphics/textures.h>
#include <Graphics/graphics.h>
#include <Internal/filesystem.h>
#include <Internal/modid.h>
#include <Compat/fileio.h>
#include <Logging/logdata.h>
#include <Internal/profiler.h>
#include <Threading/job_system.h>

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace VkDraw {
namespace {

void LogOnce(const std::string& what) {
    static std::set<std::string> seen;
    if (seen.insert(what).second) {
        LOGE << "Vulkan draws: " << what << std::endl;
    }
}

// ---- what's being drawn into

Target target;
int draw_count = -1;
bool rendering = false;

struct Active {
    Target target;  // (the window resolved to its textures)
    vkgl::Attachment color[Target::kMaxColor];
    int num_color = 0;
    vkgl::Attachment depth;
    bool has_depth = false;
    bool depth_read_only = false;  // (shaders sample it: see Draw)
    uint32_t width = 0, height = 0, samples = 1;
};
Active active;

GLuint window_color = 0, window_depth = 0;
int window_size[2] = {0, 0};

// The window's textures, made again when the drawable's size changes
void EnsureWindow() {
    int w = 0, h = 0;
    VkBackend::WindowSize(&w, &h);
    if (window_color != 0 && w == window_size[0] && h == window_size[1]) {
        return;
    }
    if (window_color != 0) {
        vkgl::DeleteTextures(1, &window_color);
        vkgl::DeleteTextures(1, &window_depth);
        window_color = window_depth = 0;
    }
    window_size[0] = w;
    window_size[1] = h;
    if (w <= 0 || h <= 0) {
        return;
    }
    vkgl::CreateTextures(GL_TEXTURE_2D, 1, &window_color);
    vkgl::TextureStorage2D(window_color, 1, GL_RGBA8, w, h);
    vkgl::CreateTextures(GL_TEXTURE_2D, 1, &window_depth);
    vkgl::TextureStorage2D(window_depth, 1, GL_DEPTH_COMPONENT32F, w, h);
}

Target Resolve(const Target& t) {
    if (!t.IsWindow()) {
        return t;
    }
    EnsureWindow();
    Target r;
    r.num_color = 1;
    r.color[0].texture = window_color;
    r.depth.texture = window_depth;
    return r;
}

bool SameTarget(const Target& a, const Target& b) {
    if (a.num_color != b.num_color || !(a.depth == b.depth)) {
        return false;
    }
    for (int i = 0; i < a.num_color; ++i) {
        if (!(a.color[i] == b.color[i])) {
            return false;
        }
    }
    return true;
}

uint64_t passes = 0, draws = 0, skipped = 0, pipelines_made = 0;
uint64_t secondary_passes = 0, secondary_buffers = 0, secondary_failures = 0;
uint64_t secondary_draws = 0, worker_draws = 0;
VkPipeline bound_pipeline = VK_NULL_HANDLE;

// Every write points into this packet, including the TLAS pNext chain. Reserve
// the worst case before storing any pointers and never move a live packet.
struct ResolvedVkDraw {
    ResolvedVkDraw() = default;
    ResolvedVkDraw(const ResolvedVkDraw&) = delete;
    ResolvedVkDraw& operator=(const ResolvedVkDraw&) = delete;

    VkPipeline pipeline;
    VkPipelineLayout layout;
    VkViewport viewport;
    VkRect2D scissor;
    float line_width;
    VkCullModeFlags cull;
    VkPrimitiveTopology topology;
    VkBool32 depth_test, depth_write, depth_bias;
    VkCompareOp compare;

    VkBuffer vbufs[VertexInput::kMaxBindings + 1];
    VkDeviceSize voffs[VertexInput::kMaxBindings + 1];
    VkDeviceSize vstrides[VertexInput::kMaxBindings + 1];
    VkBuffer ib;
    VkIndexType index_type;
    uint32_t first, count, instances;
    size_t command_index;  // safe cut before this draw, or SIZE_MAX inside an occlusion query

    std::vector<VkWriteDescriptorSet> writes;
    std::vector<VkDescriptorImageInfo> images;
    std::vector<VkDescriptorBufferInfo> buffers;
    std::vector<VkBufferView> views;
    bool bind_textures;
    VkRt::DrawScene rt_scene;
    VkWriteDescriptorSetAccelerationStructureKHR rt_scene_write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR};
};

struct PassClear {
    VkClearAttachment attachments[Target::kMaxColor + 1];
    uint32_t count;
    VkClearRect rect;
};

struct PassCommand {
    enum Kind { Draw, Clear, Timestamp, BeginQuery, EndQuery };
    Kind kind;
    uint32_t index;
    const ResolvedVkDraw* draw;
    VkQueryPool pool;
    VkQueryControlFlags flags;
};

struct PassBatch {
    std::vector<std::unique_ptr<ResolvedVkDraw>> packets;
    std::vector<PassCommand> commands;
    std::vector<PassClear> clears;
    size_t used = 0;
    size_t query_begin = SIZE_MAX;
    size_t query_first_draw = 0;
    bool collecting = false;

    void Reset() {
        collecting = false;
        query_begin = SIZE_MAX;
        commands.clear();
        clears.clear();
        used = 0;
    }
};
PassBatch batch;

bool ParallelRecording();
void ReplayPass(bool allow_secondary);
void RequireInline() {
    ReplayPass(false);
}

void EndRendering() {
    if (!rendering) {
        return;
    }
    // Close a query spanning passes before sealing the command list.
    VkQueries::OnPassEnd();
    if (batch.collecting) ReplayPass(true);
    rendering = false;
    vkCmdEndRendering(VkBackend::Commands());
    for (int i = 0; i < active.num_color; ++i) {
        vkgl::EndAttachment(active.target.color[i].texture, active.target.color[i].level, active.target.color[i].layer);
    }
    if (active.has_depth) {
        vkgl::EndAttachment(active.target.depth.texture, active.target.depth.level, active.target.depth.layer);
    }
}

void ResetForShutdown();  // (below: the stand-ins and pipelines)

void Hook() {
    static bool hooked = false;
    if (!hooked) {
        hooked = true;
        VkBackend::SetBeforeTransfer(&EndRendering);
        VkBackend::OnShutdown(&ResetForShutdown);
    }
}

void BeginCommands(VkCommandBuffer cmd, const Active& a, VkRenderingFlags flags) {
    VkRenderingAttachmentInfo colors[Target::kMaxColor];
    for (int i = 0; i < a.num_color; ++i) {
        colors[i] = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colors[i].imageView = a.color[i].view;
        colors[i].imageLayout = a.color[i].layout;
        colors[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colors[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingAttachmentInfo depth = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = a.depth.view;
    depth.imageLayout = a.depth.layout;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp = a.depth_read_only ? VK_ATTACHMENT_STORE_OP_NONE : VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info = {VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.flags = flags;
    info.renderArea = {{0, 0}, {a.width, a.height}};
    info.layerCount = 1;
    info.colorAttachmentCount = (uint32_t)a.num_color;
    info.pColorAttachments = colors;
    info.pDepthAttachment = a.has_depth ? &depth : NULL;
    vkCmdBeginRendering(cmd, &info);
}

bool BeginRendering(bool depth_read_only = false) {
    if (rendering) {
        return true;
    }
    Hook();
    Active a;
    a.target = Resolve(target);
    uint32_t w = UINT32_MAX, h = UINT32_MAX, samples = 0;
    for (int i = 0; i < a.target.num_color; ++i) {
        const TargetAttachment& t = a.target.color[i];
        if (t.texture == 0 || !vkgl::BeginAttachment(t.texture, t.level, t.layer, &a.color[a.num_color])) {
            break;
        }
        const vkgl::Attachment& c = a.color[a.num_color++];
        w = std::min(w, c.width);
        h = std::min(h, c.height);
        samples = std::max(samples, c.samples);
    }
    if (a.num_color != a.target.num_color) {
        for (int i = 0; i < a.num_color; ++i) {
            vkgl::EndAttachment(a.target.color[i].texture, a.target.color[i].level, a.target.color[i].layer);
        }
        LogOnce("a render target whose colour attachment can't be drawn into");
        return false;
    }
    if (a.target.depth.texture != 0) {
        if (!vkgl::BeginAttachment(a.target.depth.texture, a.target.depth.level, a.target.depth.layer, &a.depth, depth_read_only)) {
            for (int i = 0; i < a.num_color; ++i) {
                vkgl::EndAttachment(a.target.color[i].texture, a.target.color[i].level, a.target.color[i].layer);
            }
            LogOnce("a render target whose depth attachment can't be drawn into");
            return false;
        }
        a.has_depth = true;
        a.depth_read_only = depth_read_only;
        w = std::min(w, a.depth.width);
        h = std::min(h, a.depth.height);
        samples = std::max(samples, a.depth.samples);
    }
    if (w == UINT32_MAX || w == 0 || h == 0) {
        return false;
    }
    a.width = w;
    a.height = h;
    a.samples = std::max(1u, samples);

    active = a;
    rendering = true;
    bound_pipeline = VK_NULL_HANDLE;
    ++passes;
    // Mark the recording serial now, just as for an immediate begin. Defer
    // only the command, never the attachment transitions or pass callbacks.
    VkCommandBuffer cmd = VkBackend::Commands();
    batch.collecting = a.has_depth && !target.IsWindow() && ParallelRecording();
    if (batch.collecting) {
        VkBackend::SetBeforeInline(&RequireInline);
    } else {
        BeginCommands(cmd, a, 0);
    }
    VkQueries::OnPassBegin();
    return true;
}

// ---- vertex input and uniform blocks

VertexInput vertex_input;
bool vertex_input_set = false;
uint64_t vertex_input_hash = 0;

struct Ubo {
    GLuint buffer = 0;
    size_t offset = 0, size = 0;
};
Ubo ubos[8];

uint64_t Fnv(const void* data, size_t n, uint64_t h = 1469598103934665603ull) {
    const uint8_t* p = (const uint8_t*)data;
    for (size_t i = 0; i < n; ++i) {
        h = (h ^ p[i]) * 1099511628211ull;
    }
    return h;
}

// ---- stand-ins: what GL reads where nothing is bound

struct Dummies {
    bool made = false;
    GLuint tex2d = 0, cube = 0, array = 0, tex3d = 0, cube_array = 0, depth2d = 0;
    GLuint sampler = 0, compare_sampler = 0;
    GLuint texel_buffer = 0, texel_float = 0, texel_uint = 0;
    GLuint vertex = 0, ubo = 0;
};
Dummies dummy;

void MakeDummies() {
    if (dummy.made) {
        return;
    }
    dummy.made = true;
    const uint8_t black[4] = {0, 0, 0, 255};  // (GL's incomplete texture: 0, 0, 0, 1)
    vkgl::CreateTextures(GL_TEXTURE_2D, 1, &dummy.tex2d);
    vkgl::TextureStorage2D(dummy.tex2d, 1, GL_RGBA8, 1, 1);
    vkgl::TextureSubImage2D(dummy.tex2d, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, black);
    vkgl::CreateTextures(GL_TEXTURE_CUBE_MAP, 1, &dummy.cube);
    vkgl::TextureStorage2D(dummy.cube, 1, GL_RGBA8, 1, 1);
    for (int face = 0; face < 6; ++face) {
        vkgl::TextureSubImage3D(dummy.cube, 0, 0, 0, face, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, black);
    }
    vkgl::CreateTextures(GL_TEXTURE_2D_ARRAY, 1, &dummy.array);
    vkgl::TextureStorage3D(dummy.array, 1, GL_RGBA8, 1, 1, 1);
    vkgl::TextureSubImage3D(dummy.array, 0, 0, 0, 0, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, black);
    vkgl::CreateTextures(GL_TEXTURE_3D, 1, &dummy.tex3d);
    vkgl::TextureStorage3D(dummy.tex3d, 1, GL_RGBA8, 1, 1, 1);
    vkgl::TextureSubImage3D(dummy.tex3d, 0, 0, 0, 0, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, black);
    vkgl::CreateTextures(GL_TEXTURE_CUBE_MAP_ARRAY, 1, &dummy.cube_array);
    vkgl::TextureStorage3D(dummy.cube_array, 1, GL_RGBA8, 1, 1, 6);
    vkgl::CreateTextures(GL_TEXTURE_2D, 1, &dummy.depth2d);
    vkgl::TextureStorage2D(dummy.depth2d, 1, GL_DEPTH_COMPONENT32F, 1, 1);
    vkgl::CreateSamplers(1, &dummy.sampler);
    vkgl::SamplerParameteri(dummy.sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    vkgl::SamplerParameteri(dummy.sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    vkgl::CreateSamplers(1, &dummy.compare_sampler);
    vkgl::SamplerParameteri(dummy.compare_sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    vkgl::SamplerParameteri(dummy.compare_sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    vkgl::SamplerParameteri(dummy.compare_sampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    const uint32_t zeros[4] = {0, 0, 0, 0};
    vkgl::CreateBuffers(1, &dummy.texel_buffer);
    vkgl::NamedBufferStorage(dummy.texel_buffer, sizeof(zeros), zeros, 0);
    vkgl::CreateTextures(GL_TEXTURE_BUFFER, 1, &dummy.texel_float);
    vkgl::TextureBuffer(dummy.texel_float, GL_RGBA32F, dummy.texel_buffer);
    vkgl::CreateTextures(GL_TEXTURE_BUFFER, 1, &dummy.texel_uint);
    vkgl::TextureBuffer(dummy.texel_uint, GL_R32UI, dummy.texel_buffer);
    const float vertex[4] = {0.0f, 0.0f, 0.0f, 1.0f};  // (GL's current attribute)
    vkgl::CreateBuffers(1, &dummy.vertex);
    vkgl::NamedBufferStorage(dummy.vertex, sizeof(vertex), vertex, 0);
    std::vector<uint8_t> block(65536, 0);
    vkgl::CreateBuffers(1, &dummy.ubo);
    vkgl::NamedBufferStorage(dummy.ubo, (GLsizeiptr)block.size(), block.data(), 0);
}

// ---- GL's enums as Vulkan's

VkFormat AttribFormat(GLint size, GLenum type, bool normalized) {
    const int i = std::max(1, std::min(4, (int)size)) - 1;
    switch (type) {
        case GL_FLOAT: {
            const VkFormat f[] = {VK_FORMAT_R32_SFLOAT, VK_FORMAT_R32G32_SFLOAT, VK_FORMAT_R32G32B32_SFLOAT, VK_FORMAT_R32G32B32A32_SFLOAT};
            return f[i];
        }
        case GL_HALF_FLOAT: {
            const VkFormat f[] = {VK_FORMAT_R16_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R16G16B16_SFLOAT, VK_FORMAT_R16G16B16A16_SFLOAT};
            return f[i];
        }
        case GL_UNSIGNED_BYTE: {
            const VkFormat n[] = {VK_FORMAT_R8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
            const VkFormat s[] = {VK_FORMAT_R8_USCALED, VK_FORMAT_R8G8_USCALED, VK_FORMAT_R8G8B8_USCALED, VK_FORMAT_R8G8B8A8_USCALED};
            return normalized ? n[i] : s[i];
        }
        case GL_BYTE: {
            const VkFormat n[] = {VK_FORMAT_R8_SNORM, VK_FORMAT_R8G8_SNORM, VK_FORMAT_R8G8B8_SNORM, VK_FORMAT_R8G8B8A8_SNORM};
            const VkFormat s[] = {VK_FORMAT_R8_SSCALED, VK_FORMAT_R8G8_SSCALED, VK_FORMAT_R8G8B8_SSCALED, VK_FORMAT_R8G8B8A8_SSCALED};
            return normalized ? n[i] : s[i];
        }
        case GL_UNSIGNED_SHORT: {
            const VkFormat n[] = {VK_FORMAT_R16_UNORM, VK_FORMAT_R16G16_UNORM, VK_FORMAT_R16G16B16_UNORM, VK_FORMAT_R16G16B16A16_UNORM};
            const VkFormat s[] = {VK_FORMAT_R16_USCALED, VK_FORMAT_R16G16_USCALED, VK_FORMAT_R16G16B16_USCALED, VK_FORMAT_R16G16B16A16_USCALED};
            return normalized ? n[i] : s[i];
        }
        case GL_SHORT: {
            const VkFormat n[] = {VK_FORMAT_R16_SNORM, VK_FORMAT_R16G16_SNORM, VK_FORMAT_R16G16B16_SNORM, VK_FORMAT_R16G16B16A16_SNORM};
            const VkFormat s[] = {VK_FORMAT_R16_SSCALED, VK_FORMAT_R16G16_SSCALED, VK_FORMAT_R16G16B16_SSCALED, VK_FORMAT_R16G16B16A16_SSCALED};
            return normalized ? n[i] : s[i];
        }
        default:
            LogOnce("a vertex attribute type not converted");
            return VK_FORMAT_R32_SFLOAT;
    }
}

VkBlendFactor BlendFactor(GLenum f) {
    switch (f) {
        case GL_ZERO: return VK_BLEND_FACTOR_ZERO;
        case GL_ONE: return VK_BLEND_FACTOR_ONE;
        case GL_SRC_COLOR: return VK_BLEND_FACTOR_SRC_COLOR;
        case GL_ONE_MINUS_SRC_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case GL_DST_COLOR: return VK_BLEND_FACTOR_DST_COLOR;
        case GL_ONE_MINUS_DST_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case GL_SRC_ALPHA: return VK_BLEND_FACTOR_SRC_ALPHA;
        case GL_ONE_MINUS_SRC_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case GL_DST_ALPHA: return VK_BLEND_FACTOR_DST_ALPHA;
        case GL_ONE_MINUS_DST_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case GL_CONSTANT_COLOR: return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case GL_ONE_MINUS_CONSTANT_COLOR: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case GL_CONSTANT_ALPHA: return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case GL_ONE_MINUS_CONSTANT_ALPHA: return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        case GL_SRC_ALPHA_SATURATE: return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
        default: return VK_BLEND_FACTOR_ONE;
    }
}

VkCompareOp CompareOp(GLenum f) {
    switch (f) {
        case GL_NEVER: return VK_COMPARE_OP_NEVER;
        case GL_LESS: return VK_COMPARE_OP_LESS;
        case GL_EQUAL: return VK_COMPARE_OP_EQUAL;
        case GL_LEQUAL: return VK_COMPARE_OP_LESS_OR_EQUAL;
        case GL_GREATER: return VK_COMPARE_OP_GREATER;
        case GL_NOTEQUAL: return VK_COMPARE_OP_NOT_EQUAL;
        case GL_GEQUAL: return VK_COMPARE_OP_GREATER_OR_EQUAL;
        default: return VK_COMPARE_OP_ALWAYS;
    }
}

VkPrimitiveTopology Topology(GLenum mode) {
    switch (mode) {
        case GL_POINTS: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case GL_LINES: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case GL_LINE_STRIP: return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case GL_LINE_LOOP:
            LogOnce("GL_LINE_LOOP drawn as a strip (its closing line missing)");
            return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
        case GL_TRIANGLE_STRIP: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
        case GL_TRIANGLE_FAN: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN;
        case GL_PATCHES: return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
        default: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

// The list topology of a topology's class (the pipeline's; the draw sets its own)
VkPrimitiveTopology TopologyClass(VkPrimitiveTopology t) {
    switch (t) {
        case VK_PRIMITIVE_TOPOLOGY_POINT_LIST: return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
        case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:
        case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP: return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
        case VK_PRIMITIVE_TOPOLOGY_PATCH_LIST: return VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
        default: return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
}

// ---- pipelines

struct Key {
    uint64_t program;
    uint64_t vertex;
    uint32_t color_formats[Target::kMaxColor];
    uint32_t depth_format;
    uint32_t num_color;
    uint32_t samples;
    uint32_t topology;
    uint32_t polygon_mode;
    uint32_t blend;  // enable | src << 4 | dst << 12 | alpha src << 20 (factor indices)
    uint32_t blend_alpha_dst;
    uint32_t write_masks;  // 4 bits per attachment
    uint32_t alpha_to_coverage;
};

struct KeyHash {
    size_t operator()(const Key& k) const { return (size_t)Fnv(&k, sizeof(k)); }
};
struct KeyEqual {
    bool operator()(const Key& a, const Key& b) const { return memcmp(&a, &b, sizeof(Key)) == 0; }
};
std::unordered_map<Key, VkPipeline, KeyHash, KeyEqual>& pipelines = *new std::unordered_map<Key, VkPipeline, KeyHash, KeyEqual>();  // (never destroyed: see vk_gl.cpp)

// ---- pipelines made ahead (stage 5.8). Every pipeline made is recorded on this PC
// (VkCompile::CacheDir, pipelines.txt: its program by name and optional
// stages, its state, the vertex input; with MSAA on, the scene's sample count as "S",
// so a record serves 2x, 4x and 8x). Packages ship a list recorded in test runs
// (scenario vk_pipeline_seed) beside the exe. A level's load makes the recorded ones
// for its programs on worker threads (PrecreatePipelines), and the menus warm the rest
// up (WarmUpPrograms ...), so a first draw doesn't wait for one. The pipeline cache
// (pipelines.cache) keeps the driver's work between runs

VkPipelineCache pipeline_cache = VK_NULL_HANDLE;
bool pipeline_cache_tried = false;
size_t pipeline_cache_saved = 0;  // its size on disk: it only grows, so the same size is the same cache
std::set<std::string>& records = *new std::set<std::string>();  // (never destroyed: see vk_gl.cpp)
bool records_loaded = false;
const size_t kMaxRecords = 20000;

std::string ShaderCacheDir() {
    return VkCompile::CacheDir();
}

bool ReadAll(const std::string& path, std::vector<char>& out) {
    FILE* f = my_fopen(path.c_str(), "rb");
    if (!f) {
        return false;
    }
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        out.insert(out.end(), buf, buf + n);
    }
    fclose(f);
    return true;
}

void EnsurePipelineCache() {
    if (pipeline_cache_tried) {
        return;
    }
    pipeline_cache_tried = true;
    std::vector<char> data;
    const VkPhysicalDeviceProperties& p = VkBackend::Properties();
    if (ReadAll(ShaderCacheDir() + "pipelines.cache", data) && data.size() >= 16 + VK_UUID_SIZE) {
        // (VkPipelineCacheHeaderVersionOne: this GPU's and driver's only)
        uint32_t header[4];
        memcpy(header, data.data(), sizeof(header));
        if (header[0] < 16 + VK_UUID_SIZE || header[1] != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || header[2] != p.vendorID ||
            header[3] != p.deviceID || memcmp(data.data() + 16, p.pipelineCacheUUID, VK_UUID_SIZE) != 0) {
            data.clear();
        }
    } else {
        data.clear();
    }
    VkPipelineCacheCreateInfo info = {VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
    info.initialDataSize = data.size();
    info.pInitialData = data.empty() ? NULL : data.data();
    if (vkCreatePipelineCache(VkBackend::Device(), &info, NULL, &pipeline_cache) != VK_SUCCESS) {
        info.initialDataSize = 0;
        info.pInitialData = NULL;
        data.clear();
        if (vkCreatePipelineCache(VkBackend::Device(), &info, NULL, &pipeline_cache) != VK_SUCCESS) {
            pipeline_cache = VK_NULL_HANDLE;
        }
    }
    size_t loaded = 0;
    if (!data.empty() && pipeline_cache != VK_NULL_HANDLE && vkGetPipelineCacheData(VkBackend::Device(), pipeline_cache, &loaded, NULL) == VK_SUCCESS) {
        pipeline_cache_saved = loaded;
    }
    LOGI << "Vulkan pipeline cache: " << (data.empty() ? std::string("new") : std::to_string(data.size() >> 10) + " KB from earlier runs") << std::endl;
}

void SavePipelineCache() {
    if (pipeline_cache == VK_NULL_HANDLE) {
        return;
    }
    size_t n = 0;
    if (vkGetPipelineCacheData(VkBackend::Device(), pipeline_cache, &n, NULL) != VK_SUCCESS || n == 0 || n == pipeline_cache_saved) {
        return;
    }
    std::vector<char> data(n);
    if (vkGetPipelineCacheData(VkBackend::Device(), pipeline_cache, &n, data.data()) != VK_SUCCESS) {
        return;
    }
    const std::string path = ShaderCacheDir() + "pipelines.cache";
    CreateParentDirs(path);
    FILE* f = my_fopen(path.c_str(), "wb");
    if (f) {
        const bool ok = fwrite(data.data(), 1, n, f) == n;
        if (fclose(f) == 0 && ok) {
            pipeline_cache_saved = n;
            LOGI << "Vulkan pipeline cache: " << (n >> 10) << " KB saved" << std::endl;
        }
    }
}

uint64_t VertexHash(const VertexInput& in) {
    uint64_t h = 1469598103934665603ull;
    for (const VertexAttrib& a : in.attribs) {
        // (field by field: the struct's padding bytes aren't set, and differed between
        // equal layouts)
        const uint32_t f[6] = {a.location, a.binding, (uint32_t)a.size, (uint32_t)a.type, a.normalized ? 1u : 0u, a.offset};
        h = Fnv(f, sizeof(f), h);
    }
    return Fnv(in.divisors, sizeof(in.divisors), h);
}

std::string RecordOf(const Key& key, const VkPrograms::Info& prog, const VertexInput& in, int fsaa) {
    std::ostringstream o;
    o << "2|" << (fsaa > 1 ? "M" : "1") << "|" << prog.flags << "|" << prog.name << "|";
    for (int i = 0; i < Target::kMaxColor; ++i) {
        o << (i ? "," : "") << key.color_formats[i];
    }
    o << "|" << key.depth_format << "|" << key.num_color << "|";
    if (fsaa > 1 && key.samples == (uint32_t)fsaa) {
        o << "S";
    } else {
        o << key.samples;
    }
    o << "|" << key.topology << "|" << key.polygon_mode << "|"
      << key.blend << "|" << key.blend_alpha_dst << "|" << key.write_masks << "|" << key.alpha_to_coverage << "|";
    for (size_t i = 0; i < in.attribs.size(); ++i) {
        const VertexAttrib& a = in.attribs[i];
        o << (i ? ";" : "") << a.location << ":" << a.binding << ":" << a.size << ":" << a.type << ":" << (a.normalized ? 1 : 0) << ":" << a.offset;
    }
    o << "|";
    for (int b = 0; b < VertexInput::kMaxBindings; ++b) {
        o << (b ? "," : "") << in.divisors[b];
    }
    return o.str();
}

std::vector<std::string> Split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t start = 0;
    while (true) {
        size_t at = s.find(sep, start);
        out.push_back(s.substr(start, at == std::string::npos ? std::string::npos : at - start));
        if (at == std::string::npos) {
            return out;
        }
        start = at + 1;
    }
}

uint32_t U32(const std::string& s) {
    return (uint32_t)strtoul(s.c_str(), NULL, 10);
}

// A record back to its key (program and vertex hash still to fill), vertex input,
// program name and optional stages, for MSAA setting fsaa. False: not one for this
// setting (MSAA off and on draw with other programs), or not one this build reads
bool ParseRecord(const std::string& r, int fsaa, std::string* name, uint32_t* flags, Key* key, VertexInput* in) {
    const std::vector<std::string> all = Split(r, '|');
    if (all.size() != 16 || all[0] != "2" || all[1] != (fsaa > 1 ? "M" : "1")) {
        return false;
    }
    *flags = U32(all[2]);
    const std::vector<std::string> f(all.begin() + 1, all.end());  // (the fields as before the flags)
    memset(key, 0, sizeof(*key));
    *name = f[2];
    const std::vector<std::string> formats = Split(f[3], ',');
    if (formats.empty() || formats.size() > (size_t)Target::kMaxColor) {
        return false;
    }
    for (size_t i = 0; i < formats.size(); ++i) {  // (records from when there were fewer: the rest none)
        key->color_formats[i] = U32(formats[i]);
    }
    key->depth_format = U32(f[4]);
    key->num_color = U32(f[5]);
    key->samples = f[6] == "S" ? (uint32_t)fsaa : U32(f[6]);
    key->topology = U32(f[7]);
    key->polygon_mode = U32(f[8]);
    key->blend = U32(f[9]);
    key->blend_alpha_dst = U32(f[10]);
    key->write_masks = U32(f[11]);
    key->alpha_to_coverage = U32(f[12]);
    if (key->num_color > (uint32_t)Target::kMaxColor) {
        return false;
    }
    in->attribs.clear();
    if (!f[13].empty()) {
        for (const std::string& a : Split(f[13], ';')) {
            const std::vector<std::string> v = Split(a, ':');
            if (v.size() != 6) {
                return false;
            }
            VertexAttrib va;
            va.location = U32(v[0]);
            va.binding = U32(v[1]);
            va.size = (GLint)U32(v[2]);
            va.type = (GLenum)U32(v[3]);
            va.normalized = U32(v[4]) != 0;
            va.offset = U32(v[5]);
            in->attribs.push_back(va);
        }
    }
    const std::vector<std::string> divisors = Split(f[14], ',');
    if (divisors.size() != (size_t)VertexInput::kMaxBindings) {
        return false;
    }
    for (int b = 0; b < VertexInput::kMaxBindings; ++b) {
        in->divisors[b] = U32(divisors[b]);
    }
    return true;
}

void LoadRecordFile(const std::string& path) {
    std::vector<char> data;
    if (!ReadAll(path, data)) {
        return;
    }
    std::string line;
    for (char c : data) {
        if (c == '\n') {
            if (!line.empty()) {
                records.insert(line);
            }
            line.clear();
        } else if (c != '\r') {
            line += c;
        }
    }
}

// The shipped list and this PC's (a record in either isn't written again)
void LoadRecords() {
    if (records_loaded) {
        return;
    }
    records_loaded = true;
    const std::string shipped = VkCompile::ShippedDir();
    if (!shipped.empty()) {
        LoadRecordFile(shipped + "pipelines.txt");
    }
    LoadRecordFile(ShaderCacheDir() + "pipelines.txt");
}

void Record(const Key& key, const VkPrograms::Info& prog, const VertexInput& in) {
    LoadRecords();
    if (records.size() >= kMaxRecords) {
        LogOnce("more pipelines than are recorded (the rest aren't made ahead)");
        return;
    }
    const std::string line = RecordOf(key, prog, in, VkFrame::Replaying() ? VkFrame::Samples() : Graphics::Instance()->config_.FSAA_samples());
    if (!records.insert(line).second) {
        return;
    }
    const std::string path = ShaderCacheDir() + "pipelines.txt";
    CreateParentDirs(path);
    FILE* f = my_fopen(path.c_str(), "ab");
    if (f) {
        fwrite(line.c_str(), 1, line.size(), f);
        fputc('\n', f);
        fclose(f);
    }
}

void DestroyPipelines() {
    for (auto& kv : pipelines) {
        VkPipeline p = kv.second;
        VkBackend::DeferDestroy([p]() { vkDestroyPipeline(VkBackend::Device(), p, NULL); });
    }
    pipelines.clear();
}

// (thread-safe: pipelines are made ahead on worker threads; the caller logs and counts)
VkPipeline MakePipeline(const Key& key, const VkPrograms::Info& prog, VkPrimitiveTopology topology, const VertexInput& vin) {
    PROFILER_ZONE(g_profiler_ctx, "VK pipeline creation");
    // Vertex input: each program input from its attribute, or the stand-in binding
    const uint32_t kDummyBinding = VertexInput::kMaxBindings;
    std::vector<VkVertexInputAttributeDescription> attrs;
    std::vector<VkVertexInputBindingDescription> bindings;
    uint32_t used = 0;
    for (const VkPrograms::Input& in : prog.inputs) {
        VkVertexInputAttributeDescription a = {};
        a.location = in.location;
        const VertexAttrib* found = NULL;
        for (const VertexAttrib& va : vin.attribs) {
            if (va.location == in.location) {
                found = &va;
                break;
            }
        }
        if (found != NULL && found->binding < (uint32_t)VertexInput::kMaxBindings) {
            a.binding = found->binding;
            a.format = AttribFormat(found->size, found->type, found->normalized);
            a.offset = found->offset;
        } else {
            a.binding = kDummyBinding;
            a.format = in.format != VK_FORMAT_UNDEFINED ? in.format : VK_FORMAT_R32G32B32A32_SFLOAT;
            a.offset = 0;
        }
        used |= 1u << a.binding;
        attrs.push_back(a);
    }
    for (uint32_t b = 0; b <= kDummyBinding; ++b) {
        if (used & (1u << b)) {
            VkVertexInputBindingDescription d = {};
            d.binding = b;
            d.stride = 0;  // (dynamic)
            d.inputRate = (b < kDummyBinding && vin.divisors[b] != 0) ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;
            bindings.push_back(d);
        }
    }
    VkPipelineVertexInputStateCreateInfo vi = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = (uint32_t)bindings.size();
    vi.pVertexBindingDescriptions = bindings.data();
    vi.vertexAttributeDescriptionCount = (uint32_t)attrs.size();
    vi.pVertexAttributeDescriptions = attrs.data();

    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = TopologyClass(topology);
    VkPipelineTessellationStateCreateInfo ts = {VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO};
    ts.patchControlPoints = 3;  // (glPatchParameteri(GL_PATCH_VERTICES, 3))
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = (VkPolygonMode)key.polygon_mode;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = (VkSampleCountFlagBits)key.samples;
    ms.alphaToCoverageEnable = key.alpha_to_coverage ? VK_TRUE : VK_FALSE;
    VkPipelineDepthStencilStateCreateInfo ds = {VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState blends[Target::kMaxColor] = {};
    for (uint32_t i = 0; i < key.num_color; ++i) {
        // (GL blends every draw buffer alike)
        blends[i].blendEnable = (key.blend & 1u) ? VK_TRUE : VK_FALSE;
        blends[i].srcColorBlendFactor = (VkBlendFactor)((key.blend >> 4) & 0xff);
        blends[i].dstColorBlendFactor = (VkBlendFactor)((key.blend >> 12) & 0xff);
        blends[i].colorBlendOp = VK_BLEND_OP_ADD;
        blends[i].srcAlphaBlendFactor = (VkBlendFactor)((key.blend >> 20) & 0xff);
        blends[i].dstAlphaBlendFactor = (VkBlendFactor)key.blend_alpha_dst;
        blends[i].alphaBlendOp = VK_BLEND_OP_ADD;
        blends[i].colorWriteMask = (key.write_masks >> (i * 4)) & 0xF;
    }
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = key.num_color;
    cb.pAttachments = blends;
    const VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                  VK_DYNAMIC_STATE_SCISSOR,
                                  VK_DYNAMIC_STATE_LINE_WIDTH,
                                  VK_DYNAMIC_STATE_DEPTH_BIAS,
                                  VK_DYNAMIC_STATE_CULL_MODE,
                                  VK_DYNAMIC_STATE_FRONT_FACE,
                                  VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
                                  VK_DYNAMIC_STATE_VERTEX_INPUT_BINDING_STRIDE,
                                  VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                                  VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE,
                                  VK_DYNAMIC_STATE_DEPTH_COMPARE_OP,
                                  VK_DYNAMIC_STATE_DEPTH_BIAS_ENABLE,
                                  VK_DYNAMIC_STATE_PRIMITIVE_RESTART_ENABLE};
    VkPipelineDynamicStateCreateInfo dy = {VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = (uint32_t)(sizeof(dyn) / sizeof(dyn[0]));
    dy.pDynamicStates = dyn;
    VkFormat colors[Target::kMaxColor];
    for (uint32_t i = 0; i < key.num_color; ++i) {
        colors[i] = (VkFormat)key.color_formats[i];
    }
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = key.num_color;
    ri.pColorAttachmentFormats = colors;
    ri.depthAttachmentFormat = (VkFormat)key.depth_format;

    VkGraphicsPipelineCreateInfo info = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pNext = &ri;
    info.stageCount = (uint32_t)prog.stages.size();
    info.pStages = prog.stages.data();
    info.pVertexInputState = &vi;
    info.pInputAssemblyState = &ia;
    info.pTessellationState = prog.tessellation ? &ts : NULL;
    info.pViewportState = &vp;
    info.pRasterizationState = &rs;
    info.pMultisampleState = &ms;
    info.pDepthStencilState = key.depth_format != VK_FORMAT_UNDEFINED ? &ds : NULL;
    info.pColorBlendState = &cb;
    info.pDynamicState = &dy;
    info.layout = prog.layout;
    VkPipeline p = VK_NULL_HANDLE;
    if (vkCreateGraphicsPipelines(VkBackend::Device(), pipeline_cache, 1, &info, NULL, &p) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return p;
}

// ---- the menus' warm-up

struct WarmJob {
    Key key;
    const VkPrograms::Info* prog;
    VertexInput in;
};
std::vector<WarmJob>& warm_jobs = *new std::vector<WarmJob>();
std::vector<std::pair<Key, VkPipeline> >& warm_done = *new std::vector<std::pair<Key, VkPipeline> >();  // (made, not yet in the table)
std::mutex& warm_lock = *new std::mutex();
std::vector<std::thread>& warm_threads = *new std::vector<std::thread>();
std::atomic<size_t> warm_next(0);
std::atomic<bool> warm_stop(false);
std::atomic<int> warm_running(0);
std::atomic<size_t> warm_made(0);  // (jobs finished, for the menus' notice)
bool warm_complete = false;

void WarmWorker() {
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);  // (the menus stay smooth)
    for (size_t i = warm_next++; i < warm_jobs.size() && !warm_stop; i = warm_next++) {
        const WarmJob& j = warm_jobs[i];
        VkPipeline p = MakePipeline(j.key, *j.prog, (VkPrimitiveTopology)j.key.topology, j.in);
        if (p != VK_NULL_HANDLE) {
            std::lock_guard<std::mutex> lock(warm_lock);
            warm_done.push_back(std::make_pair(j.key, p));
        }
        ++warm_made;
    }
    --warm_running;
}

void Drain() {
    std::vector<std::pair<Key, VkPipeline> > done;
    {
        std::lock_guard<std::mutex> lock(warm_lock);
        done.swap(warm_done);
    }
    for (const auto& d : done) {
        if (pipelines.count(d.first) == 0) {
            pipelines[d.first] = d.second;
            ++pipelines_made;
        } else {
            VkPipeline p = d.second;  // (made meanwhile by a draw)
            VkBackend::DeferDestroy([p]() { vkDestroyPipeline(VkBackend::Device(), p, NULL); });
        }
    }
}

void StopWarm() {
    warm_stop = true;
    for (std::thread& t : warm_threads) {
        t.join();
    }
    warm_threads.clear();
    warm_stop = false;
    Drain();
    if (warm_next < warm_jobs.size()) {
        warm_complete = false;  // (stopped part way: StartWarmUp goes on later)
    }
    warm_jobs.clear();
}

void ResetForShutdown() {
    StopWarm();
    VkBackend::SetBeforeInline(nullptr);
    batch.Reset();
    batch.packets.clear();
    rendering = false;
    window_color = window_depth = 0;  // (vk_gl destroys them, and the stand-ins)
    window_size[0] = window_size[1] = 0;
    dummy = Dummies();
    DestroyPipelines();
    SavePipelineCache();
    if (pipeline_cache != VK_NULL_HANDLE) {
        vkDestroyPipelineCache(VkBackend::Device(), pipeline_cache, NULL);
        pipeline_cache = VK_NULL_HANDLE;
    }
}

}  // namespace

// ---- targets

void SetTarget(const Target& t) {
    if (VkFrame::Capturing()) {
        VkFrame::Record([=] { SetTarget(t); });
        return;
    }
    VkFrame::Wait();
    Hook();
    if (rendering && !SameTarget(Resolve(t), active.target)) {
        EndRendering();
    }
    target = t;
}

void SetDrawCount(int count) {
    if (VkFrame::Capturing()) {
        VkFrame::Record([=] { SetDrawCount(count); });
        return;
    }
    VkFrame::Wait();
    draw_count = count;
}

void Clear(bool color, bool depth, const float rgba[4], bool scissor_test, const int scissor[4]) {
    if (VkFrame::Capturing()) {
        float value[4];
        int box[4];
        memcpy(value, rgba, sizeof(value));
        memcpy(box, scissor, sizeof(box));
        VkFrame::Record([=] { Clear(color, depth, value, scissor_test, box); });
        return;
    }
    VkFrame::Wait();
    if (rendering && depth && active.depth_read_only) {
        EndRendering();
    }
    if (!BeginRendering()) {
        return;
    }
    VkClearAttachment atts[Target::kMaxColor + 1];
    uint32_t n = 0;
    const int written = draw_count < 0 ? active.num_color : std::min(draw_count, active.num_color);
    if (color) {
        for (int i = 0; i < written; ++i) {
            atts[n] = {};
            atts[n].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            atts[n].colorAttachment = (uint32_t)i;
            memcpy(atts[n].clearValue.color.float32, rgba, sizeof(float) * 4);
            ++n;
        }
    }
    if (depth && active.has_depth) {
        atts[n] = {};
        atts[n].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        atts[n].clearValue.depthStencil.depth = 0.0f;  // (reversed-Z: GL's glClearDepth(0))
        ++n;
    }
    int x0 = 0, y0 = 0, x1 = (int)active.width, y1 = (int)active.height;
    if (scissor_test) {
        x0 = std::max(x0, scissor[0]);
        y0 = std::max(y0, scissor[1]);
        x1 = std::min(x1, scissor[0] + scissor[2]);
        y1 = std::min(y1, scissor[1] + scissor[3]);
    }
    if (n == 0 || x1 <= x0 || y1 <= y0) {
        return;
    }
    VkClearRect rect = {{{x0, y0}, {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)}}, 0, 1};
    if (batch.collecting) {
        PassClear clear = {};
        clear.count = n;
        std::copy_n(atts, n, clear.attachments);
        clear.rect = rect;
        batch.commands.push_back({PassCommand::Clear, (uint32_t)batch.clears.size()});
        batch.clears.push_back(clear);
    } else {
        vkCmdClearAttachments(VkBackend::Commands(), n, atts, 1, &rect);
    }
}

void BeginOcclusion(VkQueryPool pool, uint32_t slot, VkQueryControlFlags flags) {
    if (batch.collecting) {
        batch.query_begin = batch.commands.size();
        batch.query_first_draw = batch.used;
        batch.commands.push_back({PassCommand::BeginQuery, slot, nullptr, pool, flags});
    } else {
        vkCmdBeginQuery(VkBackend::Commands(), pool, slot, flags);
    }
}

void EndOcclusion(VkQueryPool pool, uint32_t slot) {
    if (batch.collecting) {
        batch.commands.push_back({PassCommand::EndQuery, slot, nullptr, pool});
        batch.query_begin = SIZE_MAX;
    } else {
        vkCmdEndQuery(VkBackend::Commands(), pool, slot);
    }
}

void WriteTimestamp(VkQueryPool pool, uint32_t slot) {
    if (batch.collecting) {
        batch.commands.push_back({PassCommand::Timestamp, slot, nullptr, pool});
    } else {
        vkCmdWriteTimestamp2(VkBackend::Commands(), VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool, slot);
    }
}

// ---- vertex input and blocks

void SetVertexInput(const VertexInput& input) {
    if (VkFrame::Capturing()) {
        VkFrame::Record([=] { SetVertexInput(input); });
        return;
    }
    VkFrame::Wait();
    vertex_input = input;
    vertex_input_set = true;
    vertex_input_hash = VertexHash(input);
}

void ClearVertexInput() {
    if (VkFrame::Capturing()) {
        VkFrame::Record([=] { ClearVertexInput(); });
        return;
    }
    VkFrame::Wait();
    vertex_input_set = false;
}

void SetUniformBuffer(uint32_t binding, GLuint buffer, size_t offset, size_t size) {
    if (VkFrame::Capturing()) {
        VkFrame::Record([=] { SetUniformBuffer(binding, buffer, offset, size); });
        return;
    }
    VkFrame::Wait();
    if (binding < sizeof(ubos) / sizeof(ubos[0])) {
        ubos[binding].buffer = buffer;
        ubos[binding].offset = offset;
        ubos[binding].size = size;
    }
}

// ---- draws

namespace {

template <class Units>
bool ResolveDraw(const Units* textures, ResolvedVkDraw& out, const State& st, GLuint program, GLenum mode, uint32_t first, uint32_t count, bool indexed, GLenum index_type,
                 size_t index_offset, uint32_t instances) {
    PROFILER_RANGE(resolve_timer, "VK draw resolution", 64);
    const VkPrograms::Info* prog = VkPrograms::Get(program);
    if (prog == NULL || !vertex_input_set || count == 0 || instances == 0) {
        ++skipped;
        return false;
    }
    if (indexed && index_type == GL_UNSIGNED_BYTE) {
        LogOnce("8-bit indices (not supported)");
        ++skipped;
        return false;
    }
    MakeDummies();
    // Descriptors: the program's textures (what GL has at each unit) and blocks
    const VkDeviceSize max_range = VkBackend::Properties().limits.maxUniformBufferRange;
    auto& writes = out.writes;
    auto& images = out.images;
    auto& buffers = out.buffers;
    auto& views = out.views;
    writes.clear();
    images.clear();
    buffers.clear();
    views.clear();
    writes.reserve(prog->bindings.size());
    images.reserve(prog->bindings.size());
    buffers.reserve(prog->bindings.size());
    views.reserve(prog->bindings.size());
    // (a texture read here that's also the target's depth attachment: GL allows it while
    // depth isn't written, as the transparent pass reads the scene's depth with MSAA off.
    // The pass's depth goes read-only for it)
    VkImage depth_image = VK_NULL_HANDLE;
    {
        const TargetAttachment d = rendering ? active.target.depth : Resolve(target).depth;
        vkgl::ImageInfo di;
        if (d.texture != 0 && vkgl::Image(d.texture, &di)) {
            depth_image = di.image;
        }
    }
    bool reads_depth = false;
    // (Overgrowth Online RT: a program tracing reflections reads the scene VkRt traced)
    VkRt::DrawScene& rt_scene = out.rt_scene;
    rt_scene = VkRt::DrawScene();
    auto& rt_scene_write = out.rt_scene_write;
    bool rt_needed = prog->traces;
    for (const VkPrograms::Binding& b : prog->bindings) {
        rt_needed = rt_needed || b.type == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR || b.type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    }
    if (rt_needed) {
        if (!VkRt::SceneForDraws(&rt_scene)) {
            LogOnce("a draw that traces rays with no scene traced");
            ++skipped;
            return false;
        }
        rt_scene_write.accelerationStructureCount = 1;
        rt_scene_write.pAccelerationStructures = &rt_scene.tlas;
    }
    PROFILER_RANGE(descriptors_timer, "VK resolve descriptors", 64);
    for (const VkPrograms::Binding& b : prog->bindings) {
        VkWriteDescriptorSet w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstBinding = b.binding;
        w.descriptorCount = 1;
        w.descriptorType = b.type;
        if (b.type == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR || b.type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
            if (b.type == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR) {
                w.pNext = &rt_scene_write;
            } else {
                buffers.push_back({rt_scene.materials, 0, VK_WHOLE_SIZE});
                w.pBufferInfo = &buffers.back();
            }
        } else if (b.type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
            const Ubo& u = ubos[b.unit < 8 ? b.unit : 0];
            VkDeviceSize size = 0;
            VkBuffer vb = u.buffer != 0 ? vkgl::Buffer(u.buffer, &size) : VK_NULL_HANDLE;
            VkDescriptorBufferInfo bi = {};
            if (vb == VK_NULL_HANDLE || u.offset >= size) {
                bi.buffer = vkgl::Buffer(dummy.ubo, NULL);
                bi.range = std::min<VkDeviceSize>(std::max<VkDeviceSize>(b.block_size, 16), 65536);
            } else {
                bi.buffer = vb;
                bi.offset = u.offset;
                bi.range = std::min<VkDeviceSize>(std::min<VkDeviceSize>(std::max<VkDeviceSize>(u.size, b.block_size), size - u.offset), max_range);
            }
            buffers.push_back(bi);
            w.pBufferInfo = &buffers.back();
        } else if (b.type == VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) {
            GLuint tex = 0, smp = 0;
            textures->UnitBinding((int)b.unit, Textures::kUnitBuffer, &tex, &smp);
            VkBufferView v = tex != 0 ? vkgl::TexelBuffer(tex) : VK_NULL_HANDLE;
            if (v == VK_NULL_HANDLE) {
                v = vkgl::TexelBuffer(b.integer ? dummy.texel_uint : dummy.texel_float);
            }
            views.push_back(v);
            w.pTexelBufferView = &views.back();
        } else {
            Textures::UnitKind kind = Textures::kUnit2D;
            GLuint stand_in_tex = b.shadow ? dummy.depth2d : dummy.tex2d;
            switch (b.view) {
                case VK_IMAGE_VIEW_TYPE_CUBE: kind = Textures::kUnitCube; stand_in_tex = dummy.cube; break;
                case VK_IMAGE_VIEW_TYPE_2D_ARRAY: kind = Textures::kUnit2DArray; stand_in_tex = dummy.array; break;
                case VK_IMAGE_VIEW_TYPE_3D: kind = Textures::kUnit3D; stand_in_tex = dummy.tex3d; break;
                case VK_IMAGE_VIEW_TYPE_CUBE_ARRAY: kind = Textures::kUnitCubeArray; stand_in_tex = dummy.cube_array; break;
                default: kind = b.multisampled ? Textures::kUnit2DMultisample : Textures::kUnit2D; break;
            }
            GLuint tex = 0, smp = 0;
            textures->UnitBinding((int)b.unit, kind, &tex, &smp);
            vkgl::ImageInfo ii;
            bool have = tex != 0 && vkgl::Image(tex, &ii);
            if (have && b.shadow && ii.layout != VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL) {
                have = false;  // (a colour texture where a depth comparison reads; depth read as a value is fine)
            }
            if (have && b.used && depth_image != VK_NULL_HANDLE && ii.image == depth_image) {
                reads_depth = true;
            }
            if (!have) {
                if (b.multisampled) {
                    LogOnce("a multisample sampler with nothing bound (no stand-in)");
                }
                static const bool debug_standins = getenv("OGMP_VK_DEBUG_STANDINS") != NULL;  // (diagnostics)
                if (debug_standins) {
                    static std::set<std::pair<uint64_t, uint32_t> > logged;
                    if (logged.insert(std::make_pair(prog->id, b.unit)).second) {
                        LOGI << "Vulkan stand-in: " << prog->name << " unit " << b.unit << " view " << (int)b.view << " texture " << tex << std::endl;
                    }
                }
                vkgl::Image(stand_in_tex, &ii);
                smp = 0;
            }
            VkSampler sampler = smp != 0 ? vkgl::Sampler(smp) : VK_NULL_HANDLE;
            if (sampler == VK_NULL_HANDLE) {
                sampler = vkgl::Sampler(b.shadow ? dummy.compare_sampler : dummy.sampler);
            }
            VkDescriptorImageInfo info = {sampler, ii.view, ii.layout};
            images.push_back(info);
            w.pImageInfo = &images.back();
        }
        writes.push_back(w);
    }
    PROFILER_RANGE_END(descriptors_timer);
    const bool depth_write = st.depth_test && st.depth_write;
    if (rendering && active.has_depth && (reads_depth ? !active.depth_read_only : (active.depth_read_only && depth_write))) {
        EndRendering();
    }
    if (!BeginRendering(reads_depth)) {
        ++skipped;
        return false;
    }
    if (reads_depth && depth_write) {
        LogOnce("a draw that samples the depth it writes (its depth writes dropped)");
    }
    const VkPrimitiveTopology topology = Topology(mode);

    Key key;
    memset(&key, 0, sizeof(key));
    key.program = prog->id;
    key.vertex = vertex_input_hash;
    key.num_color = (uint32_t)active.num_color;
    for (int i = 0; i < active.num_color; ++i) {
        key.color_formats[i] = (uint32_t)active.color[i].format;
    }
    key.depth_format = active.has_depth ? (uint32_t)active.depth.format : (uint32_t)VK_FORMAT_UNDEFINED;
    key.samples = active.samples;
    key.topology = (uint32_t)TopologyClass(topology);
    key.polygon_mode = st.wireframe && VkBackend::Features().fillModeNonSolid ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    if (st.blend) {
        key.blend = 1u | ((uint32_t)BlendFactor(st.blend_src) << 4) | ((uint32_t)BlendFactor(st.blend_dst) << 12) |
                    ((uint32_t)BlendFactor(st.blend_alpha_src) << 20);
        key.blend_alpha_dst = (uint32_t)BlendFactor(st.blend_alpha_dst);
    }
    // (attachments past GL's draw buffers, or that the shader doesn't write: left as they are)
    const int written = std::min(draw_count < 0 ? active.num_color : std::min(draw_count, active.num_color), (int)prog->color_outputs);
    for (int i = 0; i < written; ++i) {
        key.write_masks |= (uint32_t)(st.color_mask & 0xF) << (i * 4);
    }
    key.alpha_to_coverage = (st.alpha_to_coverage && active.samples > 1) ? 1u : 0u;

    VkPipeline pipeline;
    PROFILER_RANGE(lookup_timer, "VK pipeline lookup", 64);
    auto found = pipelines.find(key);
    PROFILER_RANGE_END(lookup_timer);
    if (found != pipelines.end()) {
        pipeline = found->second;
    } else {
        EnsurePipelineCache();
        pipeline = MakePipeline(key, *prog, topology, vertex_input);
        if (pipeline != VK_NULL_HANDLE) {
            pipelines[key] = pipeline;
            ++pipelines_made;
            Record(key, *prog, vertex_input);
        } else {
            LogOnce("vkCreateGraphicsPipelines failed for " + prog->name);
        }
        for (uint32_t b = 0; b < (uint32_t)VertexInput::kMaxBindings; ++b) {
            if (vertex_input.divisors[b] > 1) {
                LogOnce("a vertex divisor above 1 (drawn as 1)");
            }
        }
    }
    if (pipeline == VK_NULL_HANDLE) {
        ++skipped;
        return false;
    }
    out.pipeline = pipeline;
    out.layout = prog->layout;
    out.bind_textures = prog->traces;
    out.viewport = {(float)st.viewport[0], (float)st.viewport[1], (float)std::max(1, st.viewport[2]), (float)std::max(1, st.viewport[3]), 0.0f, 1.0f};
    int sx0 = 0, sy0 = 0, sx1 = (int)active.width, sy1 = (int)active.height;
    if (st.scissor_test) {
        sx0 = std::max(sx0, st.scissor[0]);
        sy0 = std::max(sy0, st.scissor[1]);
        sx1 = std::min(sx1, st.scissor[0] + st.scissor[2]);
        sy1 = std::min(sy1, st.scissor[1] + st.scissor[3]);
    }
    out.scissor = {{sx0, sy0}, {(uint32_t)std::max(0, sx1 - sx0), (uint32_t)std::max(0, sy1 - sy0)}};
    out.line_width = VkBackend::Features().wideLines ? std::max(1.0f, st.line_width) : 1.0f;
    out.cull = st.cull ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    out.topology = topology;
    out.depth_test = st.depth_test && active.has_depth;
    out.depth_write = depth_write && active.has_depth && !active.depth_read_only;
    out.compare = CompareOp(st.depth_func);
    out.depth_bias = st.polygon_offset;

    VkBuffer stand_in = vkgl::Buffer(dummy.vertex, NULL);
    for (int b = 0; b < VertexInput::kMaxBindings; ++b) {
        VkBuffer vb = vertex_input.buffers[b] != 0 ? vkgl::Buffer(vertex_input.buffers[b], NULL) : VK_NULL_HANDLE;
        out.vbufs[b] = vb != VK_NULL_HANDLE ? vb : stand_in;
        out.voffs[b] = vb != VK_NULL_HANDLE ? vertex_input.offsets[b] : 0;
        out.vstrides[b] = vb != VK_NULL_HANDLE ? vertex_input.strides[b] : 0;
    }
    out.vbufs[VertexInput::kMaxBindings] = stand_in;
    out.voffs[VertexInput::kMaxBindings] = 0;
    out.vstrides[VertexInput::kMaxBindings] = 0;
    out.ib = indexed ? vkgl::Buffer(vertex_input.element_buffer, NULL) : VK_NULL_HANDLE;
    if (indexed && out.ib == VK_NULL_HANDLE) {
        LogOnce("an indexed draw with no index buffer");
        ++skipped;
        return false;
    }
    out.index_type = index_type == GL_UNSIGNED_SHORT ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;
    out.first = indexed ? (uint32_t)(index_offset / (index_type == GL_UNSIGNED_SHORT ? 2 : 4)) : first;
    out.count = count;
    out.instances = instances;
    return true;
}

// The pipeline cache here is local to one command buffer. No renderer lookups,
// allocations, statistics or owner-only profiler calls during emission.
void EmitDraw(VkCommandBuffer cmd, VkPipeline& bound, const ResolvedVkDraw& d) {
    if (d.pipeline != bound) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d.pipeline);
        bound = d.pipeline;
    }
    vkCmdSetViewport(cmd, 0, 1, &d.viewport);
    vkCmdSetScissor(cmd, 0, 1, &d.scissor);
    vkCmdSetLineWidth(cmd, d.line_width);
    vkCmdSetDepthBias(cmd, 0.0f, 0.0f, 0.0f);
    vkCmdSetCullMode(cmd, d.cull);
    vkCmdSetFrontFace(cmd, VK_FRONT_FACE_CLOCKWISE);
    vkCmdSetPrimitiveTopology(cmd, d.topology);
    vkCmdSetDepthTestEnable(cmd, d.depth_test);
    vkCmdSetDepthWriteEnable(cmd, d.depth_write);
    vkCmdSetDepthCompareOp(cmd, d.compare);
    vkCmdSetDepthBiasEnable(cmd, d.depth_bias);
    vkCmdSetPrimitiveRestartEnable(cmd, VK_FALSE);
    vkCmdBindVertexBuffers2(cmd, 0, VertexInput::kMaxBindings + 1, d.vbufs, d.voffs, NULL, d.vstrides);
    if (d.ib != VK_NULL_HANDLE) {
        vkCmdBindIndexBuffer(cmd, d.ib, 0, d.index_type);
    }
    if (!d.writes.empty()) {
        vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d.layout, 0, (uint32_t)d.writes.size(), d.writes.data());
    }
    if (d.bind_textures) {
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, d.layout, 1, 1, &d.rt_scene.textures, 0, NULL);
    }
    if (d.ib != VK_NULL_HANDLE) {
        vkCmdDrawIndexed(cmd, d.count, d.instances, d.first, 0, 0);
    } else {
        vkCmdDraw(cmd, d.count, d.instances, d.first, 0);
    }
}

void EmitRange(VkCommandBuffer cmd, VkPipeline& bound, const PassBatch& pass, size_t first, size_t end) {
    for (size_t i = first; i < end; ++i) {
        const PassCommand& op = pass.commands[i];
        switch (op.kind) {
            case PassCommand::Draw:
                EmitDraw(cmd, bound, *op.draw);
                break;
            case PassCommand::Clear: {
                const PassClear& clear = pass.clears[op.index];
                vkCmdClearAttachments(cmd, clear.count, clear.attachments, 1, &clear.rect);
                break;
            }
            case PassCommand::Timestamp:
                vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, op.pool, op.index);
                break;
            case PassCommand::BeginQuery:
                vkCmdBeginQuery(cmd, op.pool, op.index, op.flags);
                break;
            case PassCommand::EndQuery:
                vkCmdEndQuery(cmd, op.pool, op.index);
                break;
        }
    }
}

VkCommandBuffer RecordRange(VkBackend::SecondaryPool& pool, const VkCommandBufferInheritanceInfo& inheritance,
                            const PassBatch& pass, size_t first, size_t end) {
    VkCommandBuffer cmd = pool.Acquire();
    if (cmd == VK_NULL_HANDLE) return VK_NULL_HANDLE;
    VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT | VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT;
    begin.pInheritanceInfo = &inheritance;
    if (vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS) return VK_NULL_HANDLE;
    VkPipeline bound = VK_NULL_HANDLE;
    EmitRange(cmd, bound, pass, first, end);
    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) return VK_NULL_HANDLE;
    return cmd;
}

const int kMaxRanges = 8;
const int kDrawsPerRange = 32;

// Balance by draw count. Drop cuts inside a query so the primary never
// needs inheritedQueries and begin/end always share a command buffer.
struct Ranges {
    size_t cuts[kMaxRanges + 1] = {};
    int count = 0;

    explicit Ranges(const PassBatch& pass) {
        const int n = std::min(kMaxRanges, std::min(Jobs::WorkerCount() + 1, (int)(pass.used / kDrawsPerRange)));
        for (int i = 1; i < n; ++i) {
            const size_t cut = pass.used * i / n;
            if (pass.packets[cut]->command_index != SIZE_MAX) cuts[++count] = cut;
        }
        cuts[++count] = pass.used;
    }
};

bool RecordPass(const Active& a, const PassBatch& pass, const Ranges& ranges, VkCommandBuffer* buffers) {
    VkBackend::SecondaryPool* pools = VkBackend::PrepareSecondaryPools(Jobs::WorkerCount() + 1);
    if (!pools) return false;

    // Match BeginCommands, excluding CONTENTS_SECONDARY as required for
    // inheritance. There is no stencil attachment or multiview mask.
    VkFormat colors[Target::kMaxColor];
    for (int i = 0; i < a.num_color; ++i) colors[i] = a.color[i].format;
    VkCommandBufferInheritanceRenderingInfo rendering_info = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO};
    rendering_info.colorAttachmentCount = (uint32_t)a.num_color;
    rendering_info.pColorAttachmentFormats = colors;
    rendering_info.depthAttachmentFormat = a.depth.format;
    rendering_info.rasterizationSamples = (VkSampleCountFlagBits)a.samples;
    VkCommandBufferInheritanceInfo inheritance = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO};
    inheritance.pNext = &rendering_info;

    size_t on_workers[kMaxRanges] = {};
    // Jobs can steal chunks and the caller can help. The pool follows
    // the executing thread, while the output index follows draw order.
    Jobs::ParallelFor(Jobs::JobCategory::RenderPackets, ranges.count, 1, [&](int begin, int end) {
        const int thread = Jobs::ThreadIndex();
        for (int i = begin; i < end; ++i) {
            const size_t lo = ranges.cuts[i];
            const size_t hi = ranges.cuts[i + 1];
            const size_t first = lo == 0 ? 0 : pass.packets[lo]->command_index;
            const size_t last = hi == pass.used ? pass.commands.size() : pass.packets[hi]->command_index;
            buffers[i] = RecordRange(pools[thread], inheritance, pass, first, last);
            if (thread != 0) on_workers[i] = hi - lo;
        }
    });
    for (int i = 0; i < ranges.count; ++i) {
        if (buffers[i] == VK_NULL_HANDLE) return false;
    }
    for (int i = 0; i < ranges.count; ++i) worker_draws += on_workers[i];
    return true;
}

void ReplayPass(bool allow_secondary) {
    VkBackend::SetBeforeInline(nullptr);
    VkCommandBuffer cmd = VkBackend::Commands();
    const Ranges ranges(batch);
    VkCommandBuffer buffers[kMaxRanges];
    bool recorded = false;
    if (allow_secondary && ranges.count >= 2) {
        PROFILER_ZONE(g_profiler_ctx, "VK secondary recording");
        recorded = RecordPass(active, batch, ranges, buffers);
        if (!recorded) {
            ++secondary_failures;
            LogOnce("secondary recording failed, replaying inline");
        }
    }
    // Decide before vkCmdBeginRendering so fallback never needs another
    // rendering instance, attachment transition or load/store pair.
    if (recorded) {
        PROFILER_ZONE(g_profiler_ctx, "VK execute secondaries");
        BeginCommands(cmd, active, VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT);
        vkCmdExecuteCommands(cmd, (uint32_t)ranges.count, buffers);
        ++secondary_passes;
        secondary_buffers += ranges.count;
        secondary_draws += batch.used;
        bound_pipeline = VK_NULL_HANDLE;
    } else {
        PROFILER_ZONE(g_profiler_ctx, "VK inline recording");
        BeginCommands(cmd, active, 0);
        EmitRange(cmd, bound_pipeline, batch, 0, batch.commands.size());
    }
    // All jobs have joined and Vulkan has consumed the host pointers.
    // GPU resources remain owned by the original serial-based retirement.
    batch.Reset();
}

bool ParallelRecording() {
    // The job pool's caller slot belongs to simulation while we replay.
    if (VkFrame::Producer() || VkFrame::Replaying()) return false;
    static const bool enabled = Jobs::EnabledByDefault("OGMP_VK_PARALLEL_RECORDING");
    return enabled && Jobs::WorkerCount() > 0;
}

}  // namespace

template <class Units>
static void DrawBound(const Units* textures, const State& st, GLuint program, GLenum mode, uint32_t first, uint32_t count,
                      bool indexed, GLenum index_type, size_t index_offset, uint32_t instances) {
    const size_t slot = batch.used;
    if (slot == batch.packets.size()) batch.packets.emplace_back(new ResolvedVkDraw);
    ResolvedVkDraw& draw = *batch.packets[slot];
    if (!ResolveDraw(textures, draw, st, program, mode, first, count, indexed, index_type, index_offset, instances)) {
        return;
    }
    if (batch.collecting) {
        // Resolution can end the previous pass, e.g. on a depth layout
        // change. Compact the new pass by moving ownership, never the data.
        if (slot != batch.used) batch.packets[slot].swap(batch.packets[batch.used]);
        draw.command_index = batch.commands.size();
        if (batch.query_begin != SIZE_MAX) {
            draw.command_index = batch.used == batch.query_first_draw ? batch.query_begin : SIZE_MAX;
        }
        batch.commands.push_back({PassCommand::Draw, 0, &draw});
        ++batch.used;
    } else {
        PROFILER_RANGE(commands_timer, "VK command recording", 64);
        EmitDraw(VkBackend::Commands(), bound_pipeline, draw);
    }
    ++draws;
}

void Draw(const State& st, GLuint program, GLenum mode, uint32_t first, uint32_t count, bool indexed, GLenum index_type,
          size_t index_offset, uint32_t instances) {
    if (VkFrame::Capturing()) {
        // Copy once directly into the stream. Unit bindings hold only IDs.
        using Units = Textures::UnitBindings;
        auto* snapshot = new (VkFrame::Detail::Allocate(sizeof(Units))) Units;
        Textures::Instance()->SnapshotUnits(*snapshot);
        const Units* units = snapshot;
        VkFrame::Record([=] {
            DrawBound(units, st, program, mode, first, count, indexed, index_type, index_offset, instances);
        });
        return;
    }
    VkFrame::Wait();
    DrawBound(Textures::Instance(), st, program, mode, first, count, indexed, index_type, index_offset, instances);
}

// ---- the window

void Present() {
    VkFrame::Sync();
    EndRendering();
    if (window_color == 0) {
        const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        VkBackend::Present(black);
        return;
    }
    const float unused[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const GLuint frame = window_color;
    VkBackend::Present(unused, [frame](VkImage image, uint32_t width, uint32_t height) { vkgl::BlitToSwapchain(frame, image, width, height); });
}

GLuint WindowColor() {
    VkFrame::Sync();
    EnsureWindow();
    return window_color;
}

bool ReadPixels(int x, int y, int w, int h, GLenum format, GLenum type, void* out, size_t out_size, int color) {
    VkFrame::Sync();
    EndRendering();
    Target t = Resolve(target);
    const TargetAttachment* a = NULL;
    if (format == GL_DEPTH_COMPONENT) {
        a = t.depth.texture != 0 ? &t.depth : NULL;
    } else if (color >= 0 && color < t.num_color) {
        a = &t.color[color];
    }
    if (a == NULL || a->texture == 0) {
        memset(out, 0, out_size);
        return false;
    }
    vkgl::GetTextureSubImage(a->texture, a->level, x, y, std::max(0, a->layer), w, h, 1, format, type, (GLsizei)out_size, out);
    return true;
}

void Blit(const Target& src, int src_color, const int src_rect[4], const Target& dst, int dst_color, const int dst_rect[4], bool depth,
          bool linear) {
    if (VkFrame::Capturing()) {
        int from[4], to[4];
        memcpy(from, src_rect, sizeof(from));
        memcpy(to, dst_rect, sizeof(to));
        VkFrame::Record([=] { Blit(src, src_color, from, dst, dst_color, to, depth, linear); });
        return;
    }
    VkFrame::Wait();
    EndRendering();
    Target s = Resolve(src), d = Resolve(dst);
    const TargetAttachment* sa = depth ? &s.depth : (src_color < s.num_color ? &s.color[src_color] : NULL);
    const TargetAttachment* da = depth ? &d.depth : (dst_color < d.num_color ? &d.color[dst_color] : NULL);
    if (sa == NULL || da == NULL || sa->texture == 0 || da->texture == 0) {
        LogOnce("a blit with a missing attachment");
        return;
    }
    vkgl::Blit(sa->texture, sa->level, sa->layer, src_rect, da->texture, da->level, da->layer, dst_rect, depth, linear);
}

void PrecreatePipelines() {
    VkFrame::Sync();
    if (VkBackend::Device() == VK_NULL_HANDLE) {
        return;
    }
    StopWarm();  // (what the menus made so far is kept)
    const auto start = std::chrono::steady_clock::now();
    EnsurePipelineCache();
    LoadRecords();
    std::unordered_map<std::string, const VkPrograms::Info*> by_name;
    VkPrograms::ForEach([&](const VkPrograms::Info& info) { by_name[info.name] = &info; });
    const int fsaa = Graphics::Instance()->config_.FSAA_samples();
    struct Job {
        Key key;
        const VkPrograms::Info* prog;
        VertexInput in;
        VkPipeline result;
    };
    std::vector<Job> jobs;
    std::unordered_set<Key, KeyHash, KeyEqual> queued;
    for (const std::string& r : records) {
        Job j;
        std::string name;
        uint32_t flags = 0;
        if (!ParseRecord(r, fsaa, &name, &flags, &j.key, &j.in)) {
            continue;
        }
        auto it = by_name.find(name);
        if (it == by_name.end()) {
            continue;
        }
        j.prog = it->second;
        j.key.program = j.prog->id;
        j.key.vertex = VertexHash(j.in);
        j.result = VK_NULL_HANDLE;
        if (pipelines.count(j.key) != 0 || !queued.insert(j.key).second) {
            continue;
        }
        jobs.push_back(j);
    }
    if (jobs.empty()) {
        return;
    }
    unsigned threads = std::thread::hardware_concurrency();
    threads = std::max(1u, std::min(8u, threads > 1 ? threads - 1 : 1u));
    threads = (unsigned)std::min<size_t>(threads, jobs.size());
    std::atomic<size_t> next(0);
    auto work = [&]() {
        for (size_t i = next++; i < jobs.size(); i = next++) {
            jobs[i].result = MakePipeline(jobs[i].key, *jobs[i].prog, (VkPrimitiveTopology)jobs[i].key.topology, jobs[i].in);
        }
    };
    std::vector<std::thread> workers;
    for (unsigned t = 1; t < threads; ++t) {
        workers.emplace_back(work);
    }
    work();
    for (std::thread& t : workers) {
        t.join();
    }
    size_t made = 0;
    for (const Job& j : jobs) {
        if (j.result != VK_NULL_HANDLE) {
            pipelines[j.key] = j.result;
            ++pipelines_made;
            ++made;
        }
    }
    SavePipelineCache();
    LOGI << "Vulkan: " << made << " of " << jobs.size() << " recorded pipelines made ahead ("
         << (int)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << " ms, " << threads
         << " threads)" << std::endl;
}

std::vector<std::pair<std::string, uint32_t> > WarmUpPrograms() {
    VkFrame::Sync();
    LoadRecords();
    const int fsaa = Graphics::Instance()->config_.FSAA_samples();
    std::set<std::pair<std::string, uint32_t> > seen;
    std::vector<std::pair<std::string, uint32_t> > out;
    for (const std::string& r : records) {
        std::string name;
        uint32_t flags = 0;
        Key key;
        VertexInput in;
        if (ParseRecord(r, fsaa, &name, &flags, &key, &in) && seen.insert(std::make_pair(name, flags)).second) {
            out.push_back(std::make_pair(name, flags));
        }
    }
    return out;
}

void StartWarmUp(bool all_threads) {
    VkFrame::Sync();
    if (!warm_threads.empty() || warm_complete || VkBackend::Device() == VK_NULL_HANDLE) {
        return;
    }
    static bool hooked = false;
    if (!hooked) {
        hooked = true;
        VkPrograms::OnBeforeDestroy(&StopWarm);
    }
    EnsurePipelineCache();
    LoadRecords();
    std::unordered_map<std::string, const VkPrograms::Info*> by_name;
    VkPrograms::ForEach([&](const VkPrograms::Info& info) { by_name[info.name] = &info; });
    const int fsaa = Graphics::Instance()->config_.FSAA_samples();
    std::unordered_set<Key, KeyHash, KeyEqual> queued;
    warm_jobs.clear();
    for (const std::string& r : records) {
        WarmJob j;
        std::string name;
        uint32_t flags = 0;
        if (!ParseRecord(r, fsaa, &name, &flags, &j.key, &j.in)) {
            continue;
        }
        auto it = by_name.find(name);
        if (it == by_name.end()) {
            continue;
        }
        j.prog = it->second;
        j.key.program = j.prog->id;
        j.key.vertex = VertexHash(j.in);
        if (pipelines.count(j.key) == 0 && queued.insert(j.key).second) {
            warm_jobs.push_back(j);
        }
    }
    warm_complete = true;
    if (warm_jobs.empty()) {
        return;
    }
    const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
    const unsigned threads = all_threads ? std::max(1u, std::min(24u, cores > 2 ? cores - 2 : 1u)) : std::max(1u, std::min(3u, cores / 4));
    warm_next = 0;
    warm_made = 0;
    warm_stop = false;
    warm_running = (int)threads;
    for (unsigned t = 0; t < threads; ++t) {
        warm_threads.emplace_back(&WarmWorker);
    }
    LOGI << "Vulkan: warming up " << warm_jobs.size() << " recorded pipelines on " << threads << " threads" << std::endl;
}

bool WarmUpDone() {
    VkFrame::Wait();
    return warm_complete && warm_running == 0;
}

bool WarmUpProgress(size_t* done, size_t* total) {
    VkFrame::Wait();
    if (warm_complete && warm_threads.empty()) {
        return false;
    }
    *total = warm_threads.empty() ? 0 : warm_jobs.size();
    *done = std::min<size_t>(warm_made, *total);
    return true;
}

void DrainWarmUp() {
    VkFrame::Sync();
    Drain();
    if (!warm_threads.empty() && warm_running == 0) {
        StopWarm();  // (joins the finished threads)
        SavePipelineCache();
        LOGI << "Vulkan: pipeline warm-up done (" << pipelines.size() << " pipelines)" << std::endl;
    }
}

void StopWarmUp() {
    VkFrame::Sync();
    StopWarm();
}

Stats GetStats() {
    VkFrame::Wait();
    Stats s;
    s.draws = draws;
    s.pipelines = pipelines.size();
    s.passes = passes;
    s.skipped = skipped;
    s.secondary_passes = secondary_passes;
    s.secondary_buffers = secondary_buffers;
    s.secondary_failures = secondary_failures;
    s.secondary_draws = secondary_draws;
    s.worker_draws = worker_draws;
    return s;
}

}  // namespace VkDraw
