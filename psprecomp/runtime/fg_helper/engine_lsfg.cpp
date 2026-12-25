// SPDX-License-Identifier: GPL-2.0-or-later
// LSFG 4.0 through LSFG4-VK (GPL-3.0-only, so this program as a whole is GPL-3.0) with the player's own Lossless.dll.
#include "engine.h"
#include <ff4/session.hpp>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace {
constexpr float kFlow = 0.5f;   // LSFG's own scale: the client's 0.8 is meant for MAKO

struct Lsfg : FgEngineImpl {
    std::unique_ptr<ff4::Session> session;
    FgFrame src[2];
    std::vector<VkImage> out;
    uint32_t w, h, batch = 0;

    void record(VkCommandBuffer cmd, int input, bool first, const float* t, int n) override {
        // The history bank toggles with every input, and so do the sources: one number serves both.
        const ff4::Step step = first ? ff4::Step::seed : n ? ff4::Step::interpolate : ff4::Step::advance;
        session->record(cmd, uint32_t(input), step, t, uint32_t(n), batch++ % 3, input == 1);
        if (!first) return;
        // No frame before this one: outputs asked for repeat it.
        VkImageCopy all{};
        all.srcSubresource = all.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        all.extent = {w, h, 1};
        for (int i = 0; i < n; i++) vkCmdCopyImage(cmd, src[input].image, VK_IMAGE_LAYOUT_GENERAL, out[i], VK_IMAGE_LAYOUT_GENERAL, 1, &all);
    }
};
}  // namespace

std::unique_ptr<FgEngineImpl> fg_engine_create(const char* arg, const FgEngineGpu& gpu, uint32_t w, uint32_t h, float, bool,
                                               const FgFrame src[2], std::span<const FgFrame> out) {
    std::ifstream f(std::filesystem::path(reinterpret_cast<const char8_t*>(arg))   /* UTF-8; u8path is deprecated here */, std::ios::binary | std::ios::ate);
    const std::streamoff size = f ? std::streamoff(f.tellg()) : -1;
    if (size <= 0 || uint64_t(size) > ff4::maxFileBytes) throw std::runtime_error("LSFG: cannot read Lossless.dll");
    std::vector<uint8_t> dll(static_cast<size_t>(size));
    f.seekg(0);
    if (!f.read(reinterpret_cast<char*>(dll.data()), size)) throw std::runtime_error("LSFG: cannot read Lossless.dll");

    auto e = std::make_unique<Lsfg>();
    e->src[0] = src[0]; e->src[1] = src[1]; e->w = w; e->h = h;
    for (const FgFrame& o : out) e->out.push_back(o.image);
    e->session = std::make_unique<ff4::Session>(ff4::Device{gpu.physical, gpu.device}, ff4::Config{{w, h}, kFlow, uint32_t(out.size() + 1)},
                                                ff4::Images{src[0].image, src[1].image, e->out}, dll);
    return e;
}
