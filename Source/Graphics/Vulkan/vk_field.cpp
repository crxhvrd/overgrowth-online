// Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
// SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
// Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
// Do not copy, port or rewrite this file, in any programming language, for another project without permission.
//
// See vk_field.h
#include <Graphics/Vulkan/vk_frame.h>
#include <volk.h>
#include <vk_mem_alloc.h>

#include "vk_field.h"

#include <Graphics/Vulkan/vk_backend.h>
#include <Graphics/Vulkan/vk_compile.h>
#include <Graphics/Vulkan/vk_gl.h>
#include <Internal/filesystem.h>
#include <Internal/textfile.h>
#include <Logging/logdata.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

namespace VkField {
namespace {

constexpr uint32_t kGridPoints = 4 * 32 * 16 * 32;  // (rt_grid.glsl's)
constexpr VkDeviceSize kShapes = 48ull << 20;

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VmaAllocation alloc = NULL;
    void* mapped = NULL;
    VkDeviceSize size = 0;
};

struct Volume {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = NULL;
    VkImageView view = VK_NULL_HANDLE;
};

// (rt_gi.comp's parameters)
struct TracePush {
    float inv_view_proj[16];
    float camera[4], sun[4], sun_color[4];
    uint32_t info[4];
    float params[4];
    uint32_t debug[4];
    float look[4], shade[4], shade_at[4];
};
struct BuildPush {
    float land[4];
    float cell;
    uint32_t first, pad[2];
};

struct State {
    bool tried = false, there = false;
    VkDescriptorSetLayout build_set = VK_NULL_HANDLE, average_set = VK_NULL_HANDLE, trace_set = VK_NULL_HANDLE;
    VkPipelineLayout build_layout = VK_NULL_HANDLE, average_layout = VK_NULL_HANDLE, trace_layout = VK_NULL_HANDLE;
    VkPipeline build = VK_NULL_HANDLE, average = VK_NULL_HANDLE, trace = VK_NULL_HANDLE, resolve[2] = {};
    VkSampler nearest = VK_NULL_HANDLE, smooth = VK_NULL_HANDLE, around = VK_NULL_HANDLE;  // (clamped; clamped, its mips too; repeating)
    Volume away[kBoxes], color[kBoxes];
    bool fresh = true;  // (the volumes have no layout yet)
    Buffer points, sight, shapes, averages, heights;
    // What the CPU writes each frame, a part a frame in flight
    struct Ring {
        Buffer buffer;
        uint64_t serial = 0;
    } ring[4];
    int next = 0;
    uint32_t all = 0;  // (frames in which every point of the grid is traced)
};
State s;

bool MakeBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host, Buffer* out) {
    VkBufferCreateInfo info = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = std::max<VkDeviceSize>(size, 16);
    info.usage = usage;
    VmaAllocationCreateInfo a = {};
    a.usage = VMA_MEMORY_USAGE_AUTO;
    if (host) {
        a.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    }
    VmaAllocationInfo ai = {};
    if (vmaCreateBuffer(VkBackend::Allocator(), &info, &a, &out->buffer, &out->alloc, &ai) != VK_SUCCESS) {
        *out = Buffer();
        return false;
    }
    out->mapped = ai.pMappedData;
    out->size = info.size;
    return !host || out->mapped != NULL;
}

void FreeBuffer(Buffer* b, bool now) {
    if (b->buffer != VK_NULL_HANDLE) {
        const VkBuffer buffer = b->buffer;
        const VmaAllocation alloc = b->alloc;
        if (now) {
            vmaDestroyBuffer(VkBackend::Allocator(), buffer, alloc);
        } else {
            VkBackend::DeferDestroy([buffer, alloc]() { vmaDestroyBuffer(VkBackend::Allocator(), buffer, alloc); });
        }
    }
    *b = Buffer();
}

bool MakeVolume(VkFormat format, Volume* out) {
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_3D;
    ii.format = format;
    ii.extent = {(uint32_t)kAcross[0], (uint32_t)kAcross[1], (uint32_t)kAcross[2]};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VmaAllocationCreateInfo ai = {};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    if (vmaCreateImage(VkBackend::Allocator(), &ii, &ai, &out->image, &out->alloc, NULL) != VK_SUCCESS) {
        *out = Volume();
        return false;
    }
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = out->image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
    vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return vkCreateImageView(VkBackend::Device(), &vi, NULL, &out->view) == VK_SUCCESS;
}

void Shutdown() {
    VkDevice dev = VkBackend::Device();
    for (VkPipeline p : {s.build, s.average, s.trace, s.resolve[0], s.resolve[1]}) vkDestroyPipeline(dev, p, NULL);
    for (VkPipelineLayout l : {s.build_layout, s.average_layout, s.trace_layout}) vkDestroyPipelineLayout(dev, l, NULL);
    for (VkDescriptorSetLayout l : {s.build_set, s.average_set, s.trace_set}) vkDestroyDescriptorSetLayout(dev, l, NULL);
    for (VkSampler a : {s.nearest, s.smooth, s.around}) vkDestroySampler(dev, a, NULL);
    for (int i = 0; i < kBoxes; ++i) {
        for (Volume* v : {&s.away[i], &s.color[i]}) {
            vkDestroyImageView(dev, v->view, NULL);
            if (v->image != VK_NULL_HANDLE) vmaDestroyImage(VkBackend::Allocator(), v->image, v->alloc);
        }
    }
    for (Buffer* b : {&s.points, &s.sight, &s.shapes, &s.averages, &s.heights}) FreeBuffer(b, true);
    for (auto& r : s.ring) FreeBuffer(&r.buffer, true);
    s = State();
}

VkPipeline MakePipeline(const std::string& source, const char* defines, const char* name, VkPipelineLayout layout) {
    std::string text = source;
    const size_t line = text.find('\n', text.find("#version"));
    if (line != std::string::npos) {
        text.insert(line + 1, defines);
    }
    std::vector<uint32_t> spirv;
    std::string error;
    if (!VkCompile::CompileCompute(text, &spirv, &error)) {
        LOGE << "Light field: " << name << " doesn't compile: " << error << std::endl;
        return VK_NULL_HANDLE;
    }
    VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = spirv.size() * sizeof(uint32_t);
    mi.pCode = spirv.data();
    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(VkBackend::Device(), &mi, NULL, &module) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    VkComputePipelineCreateInfo pi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pi.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pi.stage.module = module;
    pi.stage.pName = "main";
    pi.layout = layout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    if (vkCreateComputePipelines(VkBackend::Device(), VK_NULL_HANDLE, 1, &pi, NULL, &pipeline) != VK_SUCCESS) {
        pipeline = VK_NULL_HANDLE;
    }
    vkDestroyShaderModule(VkBackend::Device(), module, NULL);
    return pipeline;
}

const VkDescriptorType kBufferType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, kPicture = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kOut = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;

struct Slot {
    uint32_t binding;
    VkDescriptorType type;
};
const Slot kBuildSlots[] = {{0, kBufferType}, {1, kBufferType}, {2, kBufferType}, {3, kBufferType}, {4, kBufferType}, {5, kBufferType}, {6, kBufferType}, {7, kPicture}, {8, kOut}, {9, kOut}};
const Slot kAverageSlots[] = {{6, kBufferType}, {7, kPicture}};
const Slot kTraceSlots[] = {{1, kPicture},  {3, kBufferType}, {4, kPicture},  {5, kOut},      {9, kOut},      {11, kPicture}, {12, kBufferType}, {13, kBufferType}, {14, kPicture}, {15, kPicture},
                            {16, kPicture}, {17, kPicture},   {18, kPicture}, {19, kPicture}, {20, kPicture}, {21, kPicture}, {22, kBufferType}, {23, kOut}};

template <size_t N>
bool MakeLayout(const Slot (&slots)[N], uint32_t push, VkDescriptorSetLayout* set, VkPipelineLayout* layout) {
    VkDescriptorSetLayoutBinding b[N] = {};
    for (size_t i = 0; i < N; ++i) {
        b[i].binding = slots[i].binding;
        b[i].descriptorType = slots[i].type;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    li.bindingCount = (uint32_t)N;
    li.pBindings = b;
    VkPushConstantRange range = {VK_SHADER_STAGE_COMPUTE_BIT, 0, push};
    VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1;
    pi.pSetLayouts = set;
    pi.pushConstantRangeCount = 1;
    pi.pPushConstantRanges = &range;
    return vkCreateDescriptorSetLayout(VkBackend::Device(), &li, NULL, set) == VK_SUCCESS && vkCreatePipelineLayout(VkBackend::Device(), &pi, NULL, layout) == VK_SUCCESS;
}

// What is bound, gathered and pushed at once
struct Bound {
    VkDescriptorBufferInfo buffers[24];
    VkDescriptorImageInfo images[24];
    VkWriteDescriptorSet writes[24] = {};
    uint32_t count = 0;
    void Add(uint32_t binding, VkDescriptorType type) {
        VkWriteDescriptorSet& w = writes[count];
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstBinding = binding;
        w.descriptorCount = 1;
        w.descriptorType = type;
        if (type == kBufferType) {
            w.pBufferInfo = &buffers[count];
        } else {
            w.pImageInfo = &images[count];
        }
        ++count;
    }
    void Data(uint32_t binding, VkBuffer buffer, VkDeviceSize from = 0, VkDeviceSize size = VK_WHOLE_SIZE) {
        buffers[count] = {buffer, from, size};
        Add(binding, kBufferType);
    }
    void Texture(uint32_t binding, VkSampler sampler, VkImageView view, VkImageLayout layout) {
        images[count] = {sampler, view, layout};
        Add(binding, kPicture);
    }
    void Out(uint32_t binding, VkImageView view) {
        images[count] = {VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_GENERAL};
        Add(binding, kOut);
    }
    void Push(VkCommandBuffer cmd, VkPipelineLayout layout) { vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, count, writes); }
};

void Barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 from, VkAccessFlags2 wrote, VkPipelineStageFlags2 to, VkAccessFlags2 reads) {
    VkMemoryBarrier2 b = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = from;
    b.srcAccessMask = wrote;
    b.dstStageMask = to;
    b.dstAccessMask = reads;
    VkDependencyInfo dep = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void ComputeBarrier(VkCommandBuffer cmd) {
    Barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
}

bool Read(const char* file, std::string* text) {
    const int kPathSize = 1024;
    char path[kPathSize];
    if (FindFilePath(file, path, kPathSize, kDataPaths | kModPaths, false) != -1) {
        textFileRead(path, text);
    }
    if (text->empty()) {
        LOGE << "Light field: no " << file << std::endl;
    }
    return !text->empty();
}

bool Start() {
    if (s.tried) {
        return s.there;
    }
    s.tried = true;
    VkFormatProperties away = {}, color = {};
    vkGetPhysicalDeviceFormatProperties(VkBackend::PhysicalDevice(), VK_FORMAT_R8G8_SNORM, &away);
    vkGetPhysicalDeviceFormatProperties(VkBackend::PhysicalDevice(), VK_FORMAT_R8G8B8A8_UNORM, &color);
    const VkFormatFeatureFlags needed = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if (VkBackend::Properties().limits.maxPushConstantsSize < sizeof(TracePush) || VkBackend::MaxPushDescriptors() < 18 || !VkBackend::Features().shaderStorageImageExtendedFormats ||
        (away.optimalTilingFeatures & needed) != needed || (color.optimalTilingFeatures & needed) != needed) {
        LOGI << "Light field: not on this graphics card" << std::endl;
        return false;
    }
    VkBackend::OnShutdown(Shutdown);
    std::string build, field, grid;
    if (!Read("Data/GLSL/gi_field_build.comp", &build) || !Read("Data/GLSL/gi_field.comp", &field) || !Read("Data/GLSL/rt_grid.glsl", &grid)) {
        return false;
    }
    if (!MakeLayout(kBuildSlots, sizeof(BuildPush), &s.build_set, &s.build_layout) || !MakeLayout(kAverageSlots, sizeof(BuildPush), &s.average_set, &s.average_layout) ||
        !MakeLayout(kTraceSlots, sizeof(TracePush), &s.trace_set, &s.trace_layout)) {
        LOGE << "Light field: couldn't make its layouts" << std::endl;
        return false;
    }
    VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = VK_LOD_CLAMP_NONE;
    bool good = vkCreateSampler(VkBackend::Device(), &si, NULL, &s.nearest) == VK_SUCCESS;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    good = good && vkCreateSampler(VkBackend::Device(), &si, NULL, &s.smooth) == VK_SUCCESS;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    good = good && vkCreateSampler(VkBackend::Device(), &si, NULL, &s.around) == VK_SUCCESS;
    for (int i = 0; i < kBoxes; ++i) {
        good = good && MakeVolume(VK_FORMAT_R8G8_SNORM, &s.away[i]) && MakeVolume(VK_FORMAT_R8G8B8A8_UNORM, &s.color[i]);
    }
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, copied = storage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    good = good && MakeBuffer(kGridPoints * 32, copied, false, &s.points) && MakeBuffer(kGridPoints * 64 * sizeof(uint32_t), storage, false, &s.sight) &&
           MakeBuffer(kShapes, copied, false, &s.shapes) && MakeBuffer(kPictures * 16, copied, false, &s.averages) && MakeBuffer(16, copied, false, &s.heights);
    if (!good) {
        LOGE << "Light field: couldn't make its volumes" << std::endl;
        return false;
    }
    s.build = MakePipeline(build, "#define BUILD 1\n", "gi_field_build.comp", s.build_layout);
    s.average = MakePipeline(build, "#define AVERAGE 1\n", "gi_field_build.comp #AVERAGE", s.average_layout);
    const std::string whole = field + "\n" + grid;
    s.trace = MakePipeline(whole, "#define FIELD 1\n#define GRID_TRACE 1\n", "gi_field.comp #GRID_TRACE", s.trace_layout);
    s.resolve[0] = MakePipeline(whole, "#define FIELD 1\n#define GRID_RESOLVE 1\n", "gi_field.comp #GRID_RESOLVE", s.trace_layout);
    s.resolve[1] = MakePipeline(whole, "#define FIELD 1\n#define GRID_RESOLVE 1\n#define MSAA_DEPTH 1\n", "gi_field.comp #GRID_RESOLVE #MSAA_DEPTH", s.trace_layout);
    s.there = s.build != VK_NULL_HANDLE && s.average != VK_NULL_HANDLE && s.trace != VK_NULL_HANDLE && s.resolve[0] != VK_NULL_HANDLE && s.resolve[1] != VK_NULL_HANDLE;
    if (s.there) {
        LOGI << "Light field: on (" << kBoxes << " boxes of " << kAcross[0] << " x " << kAcross[1] << " x " << kAcross[2] << ")" << std::endl;
    }
    return s.there;
}

// The volumes' layout, once, and everything in them and in the buffers cleared
void Clear(VkCommandBuffer cmd) {
    VkImageMemoryBarrier2 b[kBoxes * 2] = {};
    for (int i = 0; i < kBoxes * 2; ++i) {
        b[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b[i].dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b[i].dstAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT;
        b[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b[i].srcQueueFamilyIndex = b[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b[i].image = i < kBoxes ? s.away[i].image : s.color[i - kBoxes].image;
        b[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    }
    VkDependencyInfo dep = {VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.imageMemoryBarrierCount = kBoxes * 2;
    dep.pImageMemoryBarriers = b;
    vkCmdPipelineBarrier2(cmd, &dep);
    vkCmdFillBuffer(cmd, s.points.buffer, 0, VK_WHOLE_SIZE, 0);
    vkCmdFillBuffer(cmd, s.averages.buffer, 0, VK_WHOLE_SIZE, 0);
    s.fresh = false;
}

}  // namespace

bool Available() {
    return VkBackend::Ready() && Start();
}

size_t ShapesRoom() {
    return (size_t)kShapes;
}

bool Light(const VkRt::LightingPass& p, const Work& work, bool mask) {
    VkFrame::Sync();
    vkgl::ImageInfo sky, clouds, land;
    if (!Available() || p.depth == 0 || p.mask == 0 || p.gi_sh0 == 0 || p.gi_sh1 == 0 || p.sky == 0 || p.width == 0 || p.height == 0 || !vkgl::Image(p.sky, &sky) ||
        sky.layers != 6 || !vkgl::Image(p.cloud_map, &clouds) || clouds.layers != 1 || clouds.samples != 1) {
        return false;
    }
    // (no colour map of the land: the clouds' map stands in, for a texture must be bound. Nothing reads it then)
    const bool painted = work.land && work.land_color != 0 && vkgl::Image(work.land_color, &land) && land.layers == 1 && land.samples == 1;
    if (!painted) {
        land = clouds;
    }
    // What the CPU gives this frame: into this part of the ring
    size_t bricks = 0;
    for (const auto& b : work.bricks) bricks += b.size();
    const VkDeviceSize align = std::max<VkDeviceSize>(16, VkBackend::Properties().limits.minStorageBufferOffsetAlignment);
    VkDeviceSize whole = 0;
    const auto place = [&](VkDeviceSize bytes) {
        const VkDeviceSize at = whole;
        whole = (whole + std::max<VkDeviceSize>(bytes, 16) + align - 1) / align * align;
        return at;
    };
    const VkDeviceSize boxes_at = place(8 * 16);
    const VkDeviceSize lights_at = place(p.light_count * 32);
    VkDeviceSize bricks_at[kBoxes];
    for (int i = 0; i < kBoxes; ++i) bricks_at[i] = place(work.bricks[i].size() * sizeof(Brick));
    const VkDeviceSize list_at = place(work.list.size() * 4), things_at = place(work.things.size() * sizeof(Thing)), kinds_at = place(work.kinds.size() * sizeof(Kind));
    const VkDeviceSize shapes_at = place(work.shapes.size());
    const bool heights = work.heights != nullptr && !work.heights->empty();
    const VkDeviceSize heights_at = place(heights ? work.heights->size() * 4 : 0);
    State::Ring& ring = s.ring[s.next];
    s.next = (s.next + 1) % 4;
    if (ring.serial > VkBackend::CompletedSerial()) {
        VkBackend::WaitSerial(ring.serial);
    }
    if (ring.buffer.size < whole) {
        FreeBuffer(&ring.buffer, false);
        if (!MakeBuffer(std::max<VkDeviceSize>(whole + whole / 2, 1 << 18), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, &ring.buffer)) {
            return false;
        }
    }
    vkgl::ImageInfo depth, images[3];
    const GLuint names[3] = {p.mask, p.gi_sh0, p.gi_sh1};
    if (!vkgl::BeginExternal(p.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, &depth)) {
        return false;
    }
    int begun = 0;
    while (begun < 3 && vkgl::BeginExternal(names[begun], VK_IMAGE_LAYOUT_GENERAL, &images[begun])) {
        ++begun;
    }
    if (begun < 3) {
        for (int i = 0; i < begun; ++i) vkgl::EndExternal(names[i]);
        vkgl::EndExternal(p.depth);
        return false;
    }
    char* to = (char*)ring.buffer.mapped;
    const auto put = [&](VkDeviceSize at, const void* from, size_t bytes) {
        if (bytes > 0) memcpy(to + at, from, bytes);
    };
    float boxes[8][4] = {};
    for (int i = 0; i < kBoxes; ++i) {
        const float cell = work.cell[i];
        for (int k = 0; k < 3; ++k) {
            boxes[i][k] = work.low[i][k] + cell;
            boxes[4 + i][k] = work.low[i][k] + cell * (kAcross[k] - 2);
        }
        boxes[i][3] = cell;
        put(bricks_at[i], work.bricks[i].data(), work.bricks[i].size() * sizeof(Brick));
    }
    put(boxes_at, boxes, sizeof(boxes));
    put(lights_at, p.lights, p.lights != nullptr ? p.light_count * 32 : 0);
    put(list_at, work.list.data(), work.list.size() * 4);
    put(things_at, work.things.data(), work.things.size() * sizeof(Thing));
    put(kinds_at, work.kinds.data(), work.kinds.size() * sizeof(Kind));
    put(shapes_at, work.shapes.data(), work.shapes.size());
    if (heights) put(heights_at, work.heights->data(), work.heights->size() * 4);
    vmaFlushAllocation(VkBackend::Allocator(), ring.buffer.alloc, 0, VK_WHOLE_SIZE);

    VkCommandBuffer cmd = VkBackend::TransferCommands();
    ring.serial = VkBackend::RecordingSerial();
    // (last frame's reads and writes of all this first)
    Barrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT);
    if (s.fresh) {
        Clear(cmd);
        s.all = 3;
    }
    if (work.start_over) {
        s.all = 3;  // (each time a bounce more)
    }
    if (heights && s.heights.size < work.heights->size() * 4) {
        FreeBuffer(&s.heights, false);
        MakeBuffer(work.heights->size() * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, &s.heights);
    }
    if (heights && s.heights.size >= work.heights->size() * 4) {
        const VkBufferCopy copy = {heights_at, 0, work.heights->size() * 4};
        vkCmdCopyBuffer(cmd, ring.buffer.buffer, s.heights.buffer, 1, &copy);
    }
    if (!work.shapes.empty() && work.shapes_at + work.shapes.size() <= s.shapes.size) {
        const VkBufferCopy copy = {shapes_at, work.shapes_at, work.shapes.size()};
        vkCmdCopyBuffer(cmd, ring.buffer.buffer, s.shapes.buffer, 1, &copy);
    }
    Barrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
    if (!work.averages.empty() || bricks > 0) {
        VkBackend::GpuPart time("Light field built");
        BuildPush push = {};
        for (const Work::Average& a : work.averages) {
            vkgl::ImageInfo picture;
            if (a.slot >= kPictures || !vkgl::Image(a.texture, &picture) || picture.layers != 1 || picture.samples != 1) {
                continue;
            }
            Bound bound;
            bound.Data(6, s.averages.buffer);
            bound.Texture(7, s.smooth, picture.view, picture.layout);
            push.first = a.slot;
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s.average);
            bound.Push(cmd, s.average_layout);
            vkCmdPushConstants(cmd, s.average_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
            vkCmdDispatch(cmd, 1, 1, 1);
        }
        ComputeBarrier(cmd);
        push.land[0] = 1.0f / std::max(1.0f, work.land_wide);
        push.land[1] = (float)work.land_across;
        push.land[2] = work.land && s.heights.size >= (VkDeviceSize)work.land_across * work.land_across * 4 && work.land_across > 1 ? 1.0f : 0.0f;
        push.land[3] = work.land_wide / (float)std::max(1, work.land_across);
        for (int i = 0; i < kBoxes; ++i) {
            if (work.bricks[i].empty()) {
                continue;
            }
            Bound bound;
            const VkBuffer data = ring.buffer.buffer;
            bound.Data(0, data, bricks_at[i], work.bricks[i].size() * sizeof(Brick));
            bound.Data(1, data, list_at, std::max<VkDeviceSize>(16, work.list.size() * 4));
            bound.Data(2, data, things_at, std::max<VkDeviceSize>(16, work.things.size() * sizeof(Thing)));
            bound.Data(3, data, kinds_at, std::max<VkDeviceSize>(16, work.kinds.size() * sizeof(Kind)));
            bound.Data(4, s.shapes.buffer);
            bound.Data(5, s.heights.buffer);
            bound.Data(6, s.averages.buffer);
            bound.Texture(7, s.smooth, land.view, land.layout);
            bound.Out(8, s.away[i].view);
            bound.Out(9, s.color[i].view);
            push.cell = work.cell[i];
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s.build);
            bound.Push(cmd, s.build_layout);
            vkCmdPushConstants(cmd, s.build_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
            vkCmdDispatch(cmd, (uint32_t)work.bricks[i].size(), 1, 1);
        }
        ComputeBarrier(cmd);
    }

    Bound bound;
    bound.Texture(1, s.nearest, depth.view, depth.layout);
    bound.Data(3, ring.buffer.buffer, lights_at, std::max<VkDeviceSize>(32, p.light_count * 32));
    bound.Texture(4, s.smooth, sky.view, sky.layout);
    bound.Out(5, images[1].view);
    bound.Out(9, images[2].view);
    bound.Texture(11, s.smooth, clouds.view, clouds.layout);
    bound.Data(12, s.points.buffer);
    bound.Data(13, s.sight.buffer);
    for (uint32_t i = 0; i < kBoxes; ++i) {
        bound.Texture(14 + i, s.around, s.away[i].view, VK_IMAGE_LAYOUT_GENERAL);
        bound.Texture(18 + i, s.nearest, s.color[i].view, VK_IMAGE_LAYOUT_GENERAL);
    }
    bound.Data(22, ring.buffer.buffer, boxes_at, 8 * 16);
    bound.Out(23, images[0].view);
    TracePush push = {};
    memcpy(push.inv_view_proj, p.inv_view_proj, sizeof(push.inv_view_proj));
    for (int i = 0; i < 3; ++i) {
        push.camera[i] = p.camera[i];
        push.sun[i] = p.sun[i];
        push.sun_color[i] = p.sun_color[i];
    }
    push.sun[3] = std::max(0.0f, std::min(1.0f, p.gi_lights));
    push.sun_color[3] = p.time;
    push.info[0] = p.width;
    push.info[1] = p.height;
    push.info[2] = p.frame;
    push.info[3] = p.lights != nullptr ? p.light_count : 0;
    push.params[1] = p.gi_emission;
    push.params[2] = p.gi_sky_lod;
    push.params[3] = p.gi_sky_scale;
    push.debug[1] = (uint32_t)(p.gi_grid * 100.0f + 0.5f) << 8;
    push.debug[2] = (s.all > 0 ? 4u : 0u) | (mask ? 8u : 0u);
    push.debug[3] = (uint32_t)(std::max(0.0f, std::min(1.0f, p.snow)) * 255.0f + 0.5f) << 8;
    push.look[0] = std::max(0.0f, p.gi_strength);
    push.look[1] = std::max(0.0f, p.ambient_contrib);
    push.look[2] = std::max(0.0f, p.gi_bounce);
    memcpy(push.shade, p.cloud_shade, sizeof(push.shade));
    memcpy(push.shade_at, p.cloud_shade_at, sizeof(push.shade_at));
    {
        VkBackend::GpuPart time("Light field grid");
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s.trace);
        bound.Push(cmd, s.trace_layout);
        vkCmdPushConstants(cmd, s.trace_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
        // (a box's points: an 8th, a 16th, a 32nd, a 64th of them a frame, as vk_rt.cpp's TraceGi)
        const uint32_t a_box = kGridPoints / 4;
        const uint32_t groups = s.all > 0 ? kGridPoints : a_box / 8 + a_box / 16 + a_box / 32 + a_box / 64;
        s.all -= s.all > 0 ? 1 : 0;
        vkCmdDispatch(cmd, 256, groups / 256, 1);
        ComputeBarrier(cmd);
    }
    {
        VkBackend::GpuPart time("Light field picture");
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s.resolve[depth.samples > 1 ? 1 : 0]);
        vkCmdDispatch(cmd, (p.width + 7) / 8, (p.height + 7) / 8, 1);
    }
    for (GLuint name : names) vkgl::EndExternal(name);
    vkgl::EndExternal(p.depth);
    return true;
}

}  // namespace VkField
