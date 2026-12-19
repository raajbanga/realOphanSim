#pragma once
// GPU (Vulkan compute) halo simulation: the same physics as src/core, accumulated
// progressively into an equirectangular float RGB buffer on the GPU (PRD §9, M2).
#include <cstdint>
#include <vector>

#include "core/tracer.hpp"
#include "gfx/vk_context.hpp"

namespace ophan {

class GpuHaloSim {
public:
    void init(gfx::VkContext& ctx, int mapWidth = 2048, int mapHeight = 1024);
    void destroy();

    // Uploads a new job and resets accumulation. ophan: color by ray-path class.
    void setJob(const SimJob& job, bool ophan);
    void setOphan(bool ophan);  // changes coloring and resets accumulation
    // Bit k enables PathClass k; disabled classes are not accumulated. Resets accumulation.
    void setClassMask(uint32_t mask);

    // Records one batch of rays (trace + resolve into the accumulation buffer).
    // Rays per batch should stay below ~8M so per-pixel float batch sums stay precise.
    void recordBatch(VkCommandBuffer cmd, uint32_t rays);
    // Requests an accumulation reset at the next recorded batch.
    void reset() { pendingClear_ = true; launchedRays_ = 0; }

    // Writes the normalized halo map (phase function / 4pi, sr^-1) into haloImage(); call once per
    // frame after the batches. The image stays in GENERAL layout (storage write, sampled read).
    void recordPublish(VkCommandBuffer cmd);
    const gfx::Image& haloImage() const { return haloImage_; }

    double launchedRays() const { return launchedRays_; }
    int width() const { return w_; }
    int height() const { return h_; }

    // Copies the accumulation to host and normalizes it exactly like SkyMap::normalized()
    // (expected launched weight = launched rays, since mean ray weight is 1 by construction).
    std::vector<float> readNormalized();

private:

    gfx::VkContext* ctx_ = nullptr;
    int w_ = 0, h_ = 0;
    gfx::Buffer params_, faces_, pops_, invCdf_, spec_, batch_, accum_;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    gfx::ComputePipeline trace_, resolve_, publish_;
    gfx::Image haloImage_;
    VkDescriptorSetLayout pubLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pubPool_ = VK_NULL_HANDLE;
    VkDescriptorSet pubSet_ = VK_NULL_HANDLE;
    SimJob job_;
    bool ophan_ = false, haveJob_ = false, pendingClear_ = true;
    uint32_t classMask_ = 0xffffffffu;
    uint32_t batchIndex_ = 0;
    double launchedRays_ = 0;
    std::vector<uint8_t> paramBytes_;
};

}  // namespace ophan
