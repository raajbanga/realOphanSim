#pragma once
// Sky + halo + landscape renderer (PRD §7).
//
// Work is split by what it depends on:
//   startup      transmittance and multiple-scattering LUTs, cirrus texture
//   sun change   sky-view LUT (and the landscape's shadow map)
//   every frame  halo texture publish, ambient light, HDR scene, display transform
#include <vector>

#include "gfx/vk_context.hpp"
#include "sim/gpu_sim.hpp"

namespace ophan {

class Landscape;

struct ViewSettings {
    // Camera: fixed position, rotation only.
    double yawDeg = 180.0;   // azimuth of the view direction (from north, clockwise)
    double pitchDeg = 15.0;  // elevation of the view direction
    double fovDeg = 75.0;    // vertical field of view
    double eyeHeightM = 1.7;

    double sunElevationDeg = 20.0;
    double sunAzimuthDeg = 180.0;

    // Cirrostratus veil.
    double cloudTau = 0.3;      // extinction optical thickness (vertical)
    double cloudHeightKm = 8.0;
    double cloudTexture = 0.3;  // relative standard deviation of the thickness
    double cloudTileKm = 12.0;  // size of the repeating cloud texture on the cloud plane
    bool haloEnabled = true;

    double exposureEv = 0.0;  // compensation relative to "white snow is white"
    double groundAlbedo = 0.9;
};

class Renderer {
public:
    // width/height: output size. supersample: HDR rendered at that multiple and box-filtered down.
    void init(gfx::VkContext& ctx, GpuHaloSim& sim, uint32_t width, uint32_t height, uint32_t supersample = 1);
    void destroy();
    void resize(uint32_t width, uint32_t height);
    void setLandscape(Landscape* l) { landscape_ = l; }

    // Records a frame into the LDR target (RGBA16 UNORM, sRGB-encoded). Record the halo batches first.
    void record(VkCommandBuffer cmd, const ViewSettings& v);
    // Copies the LDR target into a swapchain image, leaving it in COLOR_ATTACHMENT_OPTIMAL.
    void blitToSwapchain(VkCommandBuffer cmd, VkImage swapImage, uint32_t swapW, uint32_t swapH);

    // Synchronous readbacks (GPU must be idle).
    std::vector<float> readLdr();  // output size, RGB in [0,1], sRGB-encoded
    std::vector<float> readHdr();  // HDR size, linear RGB (relative units)
    uint32_t width() const { return w_; }
    uint32_t height() const { return h_; }
    uint32_t hdrWidth() const { return w_ * ss_; }
    uint32_t hdrHeight() const { return h_ * ss_; }

    // For the landscape pass.
    VkDescriptorSetLayout setLayout() const { return setLayout_; }
    VkDescriptorSet mainSet() const { return setMain_; }
    static VkFormat hdrFormat();
    static VkFormat depthFormat();

private:
    void createTargets();
    void destroyTargets();
    void writeDescriptors();
    void writeFrameUbo(const ViewSettings& v);

    gfx::VkContext* ctx_ = nullptr;
    GpuHaloSim* sim_ = nullptr;
    Landscape* landscape_ = nullptr;
    uint32_t w_ = 0, h_ = 0, ss_ = 1;

    gfx::Buffer frameUbo_, lighting_;
    gfx::Image transLut_, msLut_, skyViewLut_, cirrus_, hdr_, ldr_, depth_;
    VkSampler clampSampler_ = VK_NULL_HANDLE, repeatSampler_ = VK_NULL_HANDLE, haloSampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    // Sets differ only in the storage image (binding 7) each LUT pass writes.
    VkDescriptorSet setTrans_ = VK_NULL_HANDLE, setMs_ = VK_NULL_HANDLE, setSv_ = VK_NULL_HANDLE, setMain_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline transPipe_ = VK_NULL_HANDLE, msPipe_ = VK_NULL_HANDLE, svPipe_ = VK_NULL_HANDLE, ambientPipe_ = VK_NULL_HANDLE,
               skyPipe_ = VK_NULL_HANDLE, tonemapPipe_ = VK_NULL_HANDLE;
    double bakedSunElev_ = -1000.0;
};

}  // namespace ophan
