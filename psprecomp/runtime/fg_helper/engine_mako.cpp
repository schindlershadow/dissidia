// SPDX-License-Identifier: GPL-2.0-or-later
// MAKO FG V1.24 (the player's download, CC BY-NC 4.0) through Bloodframe's MIT runtime.
#include "engine.h"
#include <runtime.hpp>

namespace {
struct Mako : FgEngineImpl {
    std::unique_ptr<Bloodframe::Mako::Runtime> runtime;
    void record(VkCommandBuffer cmd, int input, bool first, const float* t, int n) override {
        runtime->record(cmd, uint32_t(input), !first, {t, size_t(n)});
    }
};
}  // namespace

std::unique_ptr<FgEngineImpl> fg_engine_create(const char* arg, const FgEngineGpu& gpu, uint32_t w, uint32_t h, float flow, bool half,
                                               const FgFrame src[2], std::span<const FgFrame> out) {
    using namespace Bloodframe::Mako;
    const Model model = readModel(std::filesystem::path(reinterpret_cast<const char8_t*>(arg))   /* UTF-8; u8path is deprecated here */);
    std::vector<Frame> outputs;
    for (const FgFrame& o : out) outputs.push_back({o.image, o.view});
    Options options;
    options.flow = flow;
    options.half = half && gpu.float16;
    auto e = std::make_unique<Mako>();
    e->runtime = std::make_unique<Runtime>(gpu.physical, gpu.device, gpu.queue, gpu.family, model, w, h,
                                           std::array<Frame, 2>{{{src[0].image, src[0].view}, {src[1].image, src[1].view}}}, outputs, options);
    return e;
}
