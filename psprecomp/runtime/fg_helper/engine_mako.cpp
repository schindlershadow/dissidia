// SPDX-License-Identifier: GPL-2.0-or-later
// MAKO FG V1.24 (the player's download, CC BY-NC 4.0) through Bloodframe's MIT runtime.
#include "engine.h"
#include <runtime.hpp>

namespace {
// The model from the folder `arg` (UTF-8). The library names a file it cannot read with path::string(), which on Windows is the
// ANSI code page and throws for a character that page lacks: that error is said here instead.
Bloodframe::Mako::Model load(const char* arg) {
    try {
        return Bloodframe::Mako::readModel(std::filesystem::path(reinterpret_cast<const char8_t*>(arg)));
    } catch (const std::exception& e) {
        const std::string what = e.what();
        if (!dynamic_cast<const std::filesystem::filesystem_error*>(&e) && what.find("missing or oversized file") == std::string::npos) throw;
        throw std::runtime_error("MAKO-FG: missing or oversized file in " + std::string(arg));
    }
}

struct Mako : FgEngineImpl {
    std::unique_ptr<Bloodframe::Mako::Runtime> runtime;
    void record(VkCommandBuffer cmd, int input, bool first, const float* t, int n) override {
        runtime->record(cmd, uint32_t(input), !first, {t, size_t(n)});
    }
};
}  // namespace

std::unique_ptr<FgEngineImpl> fg_engine_create(const char* arg, const FgEngineGpu& gpu, uint32_t w, uint32_t h, float flow, bool half,
                                               uint32_t period, const FgFrame src[2], std::span<const FgFrame> out) {
    using namespace Bloodframe::Mako;
    const Model model = load(arg);
    std::vector<Frame> outputs;
    for (const FgFrame& o : out) outputs.push_back({o.image, o.view});
    Options options;
    options.flow = flow;
    options.half = half && gpu.float16;
    options.performance = period >= 3;   // V1.24 has no search intervals: MAKO's Performance and up is its narrower search
    auto e = std::make_unique<Mako>();
    e->runtime = std::make_unique<Runtime>(gpu.physical, gpu.device, gpu.queue, gpu.family, model, w, h,
                                           std::array<Frame, 2>{{{src[0].image, src[0].view}, {src[1].image, src[1].view}}}, outputs, options);
    return e;
}
