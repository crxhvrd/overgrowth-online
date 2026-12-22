// Overgrowth Online - Vulkan frame transport. Apache-2.0.
#pragma once

#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>

namespace VkFrame {
// One producer (SDL/main). Between Begin and Publish, append value commands.
// Wait returns the previous frame's CPU ownership. Sync also consumes the
// current prefix before an immediate operation. Neither implies GPU idle.
struct Stats {
    uint64_t frame = 0, commands = 0, packet_bytes = 0, async_commands = 0;
    uint32_t barriers = 0, gpu_slots = 0;
    double queue_ms = 0, replay_ms = 0, async_ms = 0;
    double barrier_ms = 0, backpressure_ms = 0;
    double input_submit_ms = -1, draw_present_ms = -1;
};
Stats Last();
void InputPolled();
void Begin(int fsaa);
void Publish();
void Wait();
void Sync();
bool Capturing();
bool Producer();
bool Replaying();
int Samples();
void SchedulePresent();
bool PresentPending();

namespace Detail {
struct Command {
    void (*invoke)(Command*);
    void (*destroy)(Command*);
};
void* Allocate(size_t bytes);
void Append(Command* cmd);
template <typename F>
struct Packet : Command {
    F call;
    explicit Packet(F&& f) : call(std::move(f)) {
        invoke = [](Command* c) { static_cast<const Packet*>(c)->call(); };
        destroy = [](Command* c) { static_cast<Packet*>(c)->~Packet(); };
    }
};
}  // namespace Detail

// Only values, owning containers and pointers into packet storage. Never
// capture a reference, this, a game object, or an asset reference counter.
template <typename F>
void Record(F f) {
    using P = Detail::Packet<F>;
    static_assert(alignof(P) <= alignof(std::max_align_t), "over-aligned Vulkan packet");
    Detail::Append(new (Detail::Allocate(sizeof(P))) P(std::move(f)));
}
const void* Copy(const void* bytes, size_t size);
}  // namespace VkFrame
