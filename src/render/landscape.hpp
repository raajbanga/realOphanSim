#pragma once
// Landscape interface: a glTF location drawn into the HDR pass (PRD §5, §7.5).
#include <vulkan/vulkan.h>

namespace ophan {

class Renderer;
struct ViewSettings;

class Landscape {
public:
    virtual ~Landscape() = default;
    // Sun shadow-map view-projection (column-major 4x4) for the current settings.
    virtual const float* lightViewProj(const ViewSettings& v) = 0;
    // Work outside the HDR render pass (shadow map).
    virtual void recordPrepass(VkCommandBuffer cmd, Renderer& r, const ViewSettings& v) = 0;
    // Draw inside the HDR pass (color RGBA16F + reversed-Z depth bound).
    virtual void recordDraw(VkCommandBuffer cmd, Renderer& r, const ViewSettings& v) = 0;
};

}  // namespace ophan
