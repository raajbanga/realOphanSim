#pragma once
// A glTF location (PRD §5) rendered with sun shadows and sky lighting.
#include <string>

#include "gfx/vk_context.hpp"
#include "render/landscape.hpp"

namespace ophan {

class Snowfield : public Landscape {
public:
    // Loads a .glb exported from Blender (Y-up glTF, converted to the app's Z-up world).
    void init(gfx::VkContext& ctx, Renderer& renderer, const std::string& glbPath);
    void destroy();

    const float* lightViewProj(const ViewSettings& v) override;
    void recordPrepass(VkCommandBuffer cmd, Renderer& r, const ViewSettings& v) override;
    void recordDraw(VkCommandBuffer cmd, Renderer& r, const ViewSettings& v) override;


private:
    gfx::VkContext* ctx_ = nullptr;
    gfx::Buffer vbo_, ibo_;
    uint32_t indexCount_ = 0;
    gfx::Image shadow_, snowSlopes_;
    VkSampler shadowSampler_ = VK_NULL_HANDLE, snowSampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline mainPipe_ = VK_NULL_HANDLE, shadowPipe_ = VK_NULL_HANDLE;
    float lightViewProj_[16] = {};
    bool shadowInitialized_ = false;
    double shadowSunElev_ = -1000, shadowSunAz_ = -1000;  // sun the shadow map was rendered for
};

}  // namespace ophan
