// SPDX-License-Identifier: GPL-2.0-or-later
// What main.cpp needs from an engine. Each helper program links exactly one engine_*.cpp. Vulkan is loaded with volk.
#pragma once
#include <volk.h>
#include <cstdint>
#include <memory>
#include <span>

struct FgFrame { VkImage image; VkImageView view; };

struct FgEngineImpl {                         // images are GENERAL while it records
    /// One batch: sources[input] is the new real frame (first: there is none before it); outputs[i] at t[i] for i < n,
    /// n = 0: history only. Batches are submitted in order, at most 3 are in flight.
    virtual void record(VkCommandBuffer cmd, int input, bool first, const float* t, int n) = 0;
    virtual ~FgEngineImpl() = default;
};

struct FgEngineGpu {
    VkPhysicalDevice physical;
    VkDevice device;
    VkQueue queue;
    uint32_t family;
    bool float16;   // shaderFloat16 is enabled
};

/// `arg` is the program's argument (Lossless.dll, or the model folder). flow, half and period are the client's request. Throws.
std::unique_ptr<FgEngineImpl> fg_engine_create(const char* arg, const FgEngineGpu& gpu, uint32_t w, uint32_t h, float flow, bool half,
                                               uint32_t period, const FgFrame src[2], std::span<const FgFrame> out);
