#include "render/renderer.hpp"

#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_RADIANS
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/math.hpp"
#include "render/landscape.hpp"
#include "render/textures.hpp"

namespace ophan {

using namespace gfx;

namespace {

constexpr VkFormat kHdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kLdrFormat = VK_FORMAT_R16G16B16A16_UNORM;
constexpr VkFormat kDepthFormat = VK_FORMAT_D32_SFLOAT;
constexpr uint32_t kTransW = 256, kTransH = 64, kMsSize = 32, kSvW = 192, kSvH = 108;
constexpr int kCirrusSize = 1024;

// std140, must match shaders/frame.glsl.
struct FrameUbo {
    float viewProj[16];
    float invViewRot[16];
    float lightViewProj[16];
    float camPos[4];
    float sunDir[4];
    float sunParams[4];
    float rayleigh[4];
    float mieScat[4];
    float mieExt[4];
    float ozone[4];
    float radii[4];
    float groundAlbedo[4];
    float cloud[4];
    float flags[4];
    float screen[4];
};
static_assert(sizeof(FrameUbo) == 3 * 64 + 12 * 16, "FrameUbo layout");

void set4(float* d, double a, double b, double c, double w) {
    d[0] = static_cast<float>(a);
    d[1] = static_cast<float>(b);
    d[2] = static_cast<float>(c);
    d[3] = static_cast<float>(w);
}

VkPipeline createComputePipe(VkContext& ctx, VkPipelineLayout layout, const std::string& name) {
    VkShaderModule mod = ctx.loadShader(shaderDir() + "/" + name);
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, mod, "main", nullptr};
    ci.layout = layout;
    VkPipeline p;
    VK_CHECK(vkCreateComputePipelines(ctx.device(), VK_NULL_HANDLE, 1, &ci, nullptr, &p));
    vkDestroyShaderModule(ctx.device(), mod, nullptr);
    return p;
}

VkPipeline createFullscreenPipeline(VkContext& ctx, VkPipelineLayout layout, const std::string& frag, VkFormat colorFormat,
                                    VkFormat depthFormat) {
    VkShaderModule vs = ctx.loadShader(shaderDir() + "/fullscreen.vert.spv");
    VkShaderModule fs = ctx.loadShader(shaderDir() + "/" + frag);
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vs, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fs, "main", nullptr}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState cb{};
    cb.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = 1;
    cbs.pAttachments = &cb;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = 1;
    rci.pColorAttachmentFormats = &colorFormat;
    rci.depthAttachmentFormat = depthFormat;
    VkGraphicsPipelineCreateInfo gci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gci.pNext = &rci;
    gci.stageCount = 2;
    gci.pStages = stages;
    gci.pVertexInputState = &vi;
    gci.pInputAssemblyState = &ia;
    gci.pViewportState = &vp;
    gci.pRasterizationState = &rs;
    gci.pMultisampleState = &ms;
    gci.pDepthStencilState = &ds;
    gci.pColorBlendState = &cbs;
    gci.pDynamicState = &dy;
    gci.layout = layout;
    VkPipeline p;
    VK_CHECK(vkCreateGraphicsPipelines(ctx.device(), VK_NULL_HANDLE, 1, &gci, nullptr, &p));
    vkDestroyShaderModule(ctx.device(), vs, nullptr);
    vkDestroyShaderModule(ctx.device(), fs, nullptr);
    return p;
}

VkSampler makeSampler(VkDevice d, VkSamplerAddressMode u, VkSamplerAddressMode v, bool mips) {
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sci.addressModeU = u;
    sci.addressModeV = v;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.maxLod = mips ? 16.0f : 0.0f;
    VkSampler s;
    VK_CHECK(vkCreateSampler(d, &sci, nullptr, &s));
    return s;
}

void renderFullscreen(VkCommandBuffer cmd, VkImageView color, VkImageView depth, uint32_t w, uint32_t h) {
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = color;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = depth;
    da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    da.clearValue.depthStencil = {0.0f, 0};  // reversed Z
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {w, h}};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &ca;
    ri.pDepthAttachment = depth ? &da : nullptr;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vpt{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    VkRect2D sc{{0, 0}, {w, h}};
    vkCmdSetViewport(cmd, 0, 1, &vpt);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

}  // namespace

VkFormat Renderer::hdrFormat() { return kHdrFormat; }
VkFormat Renderer::depthFormat() { return kDepthFormat; }

void Renderer::init(VkContext& ctx, GpuHaloSim& sim, uint32_t width, uint32_t height, uint32_t supersample) {
    ctx_ = &ctx;
    sim_ = &sim;
    w_ = width;
    h_ = height;
    ss_ = std::max(1u, supersample);
    VkDevice d = ctx.device();

    frameUbo_ = ctx.createBuffer(sizeof(FrameUbo), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    lighting_ = ctx.createBuffer(32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    std::memset(lighting_.mapped, 0, 32);

    const VkImageUsageFlags lutUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    transLut_ = ctx.createImage(kTransW, kTransH, kHdrFormat, lutUsage);
    msLut_ = ctx.createImage(kMsSize, kMsSize, kHdrFormat, lutUsage);
    skyViewLut_ = ctx.createImage(kSvW, kSvH, kHdrFormat, lutUsage);
    VkCommandBuffer cmd = ctx.beginOneTime();
    for (Image* img : {&transLut_, &msLut_, &skyViewLut_})
        imageBarrier(cmd, img->image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    ctx.endOneTime(cmd);

    // Precomputed cirrus texture.
    {
        std::vector<float> field = makeCirrusField(kCirrusSize);
        std::vector<float> rgba(field.size() * 4, 0.0f);
        for (size_t i = 0; i < field.size(); ++i) rgba[i * 4] = field[i];
        cirrus_ = uploadTextureRgba16f(ctx, kCirrusSize, rgba);
    }

    clampSampler_ = makeSampler(d, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, false);
    repeatSampler_ = makeSampler(d, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_REPEAT, true);
    haloSampler_ = makeSampler(d, VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, false);

    // One descriptor layout for every pass.
    constexpr int kBindings = 9;
    const uint32_t ids[kBindings] = {0, 2, 3, 4, 5, 6, 7, 8, 9};
    const VkDescriptorType types[kBindings] = {
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,         VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,          VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER};
    VkDescriptorSetLayoutBinding b[kBindings]{};
    for (int i = 0; i < kBindings; ++i) {
        b[i].binding = ids[i];
        b[i].descriptorType = types[i];
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_VERTEX_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = kBindings;
    lci.pBindings = b;
    VK_CHECK(vkCreateDescriptorSetLayout(d, &lci, nullptr, &setLayout_));
    VkDescriptorPoolSize sizes[4] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
                                     {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 24},
                                     {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 4},
                                     {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = 4;
    pci.poolSizeCount = 4;
    pci.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(d, &pci, nullptr, &pool_));
    VkDescriptorSetLayout layouts[4] = {setLayout_, setLayout_, setLayout_, setLayout_};
    VkDescriptorSet sets[4];
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_;
    ai.descriptorSetCount = 4;
    ai.pSetLayouts = layouts;
    VK_CHECK(vkAllocateDescriptorSets(d, &ai, sets));
    setTrans_ = sets[0];
    setMs_ = sets[1];
    setSv_ = sets[2];
    setMain_ = sets[3];

    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &setLayout_;
    VK_CHECK(vkCreatePipelineLayout(d, &plci, nullptr, &layout_));
    transPipe_ = createComputePipe(ctx, layout_, "sky_transmittance.comp.spv");
    msPipe_ = createComputePipe(ctx, layout_, "sky_multiscatter.comp.spv");
    svPipe_ = createComputePipe(ctx, layout_, "sky_view.comp.spv");
    ambientPipe_ = createComputePipe(ctx, layout_, "ambient.comp.spv");
    skyPipe_ = createFullscreenPipeline(ctx, layout_, "sky.frag.spv", kHdrFormat, kDepthFormat);
    tonemapPipe_ = createFullscreenPipeline(ctx, layout_, "tonemap.frag.spv", kLdrFormat, VK_FORMAT_UNDEFINED);

    createTargets();
    writeDescriptors();

    // The transmittance and multiple-scattering LUTs depend only on the atmosphere: compute them once.
    writeFrameUbo(ViewSettings{});
    cmd = ctx.beginOneTime();
    auto dispatch = [&](VkPipeline p, VkDescriptorSet s, uint32_t gx, uint32_t gy, const Image& out) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &s, 0, nullptr);
        vkCmdDispatch(cmd, gx, gy, 1);
        imageBarrier(cmd, out.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_READ_BIT);
    };
    dispatch(transPipe_, setTrans_, kTransW / 8, kTransH / 8, transLut_);
    dispatch(msPipe_, setMs_, kMsSize / 8, kMsSize / 8, msLut_);
    ctx.endOneTime(cmd);
}

void Renderer::createTargets() {
    const uint32_t hw = hdrWidth(), hh = hdrHeight();
    hdr_ = ctx_->createImage(hw, hh, kHdrFormat,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    ldr_ = ctx_->createImage(w_, h_, kLdrFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    depth_ = ctx_->createImage(hw, hh, kDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    VkCommandBuffer cmd = ctx_->beginOneTime();
    imageBarrier(cmd, hdr_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);
    ctx_->endOneTime(cmd);
}

void Renderer::destroyTargets() {
    ctx_->destroyImage(hdr_);
    ctx_->destroyImage(ldr_);
    ctx_->destroyImage(depth_);
}

void Renderer::writeDescriptors() {
    VkDescriptorBufferInfo ubo{frameUbo_.buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo light{lighting_.buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorImageInfo trans{clampSampler_, transLut_.view, VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorImageInfo ms{clampSampler_, msLut_.view, VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorImageInfo sv{clampSampler_, skyViewLut_.view, VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorImageInfo halo{haloSampler_, sim_->haloImage().view, VK_IMAGE_LAYOUT_GENERAL};
    VkDescriptorImageInfo hdr{clampSampler_, hdr_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo cirrus{repeatSampler_, cirrus_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkDescriptorSet sets[4] = {setTrans_, setMs_, setSv_, setMain_};
    const Image* storage[4] = {&transLut_, &msLut_, &skyViewLut_, &skyViewLut_};
    for (int s = 0; s < 4; ++s) {
        VkDescriptorImageInfo st{VK_NULL_HANDLE, storage[s]->view, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet w[9];
        auto mk = [&](int i, uint32_t binding, VkDescriptorType t, const VkDescriptorBufferInfo* bi,
                      const VkDescriptorImageInfo* ii) {
            w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w[i].dstSet = sets[s];
            w[i].dstBinding = binding;
            w[i].descriptorCount = 1;
            w[i].descriptorType = t;
            w[i].pBufferInfo = bi;
            w[i].pImageInfo = ii;
        };
        mk(0, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &ubo, nullptr);
        mk(1, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &trans);
        mk(2, 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &ms);
        mk(3, 4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &sv);
        mk(4, 5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &halo);
        mk(5, 6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &hdr);
        mk(6, 7, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, nullptr, &st);
        mk(7, 8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &light, nullptr);
        mk(8, 9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, nullptr, &cirrus);
        vkUpdateDescriptorSets(ctx_->device(), 9, w, 0, nullptr);
    }
}

void Renderer::resize(uint32_t width, uint32_t height) {
    if (width == w_ && height == h_) return;
    vkDeviceWaitIdle(ctx_->device());
    destroyTargets();
    w_ = width;
    h_ = height;
    createTargets();
    writeDescriptors();
}

void Renderer::destroy() {
    if (!ctx_) return;
    VkDevice d = ctx_->device();
    vkDeviceWaitIdle(d);
    for (VkPipeline p : {transPipe_, msPipe_, svPipe_, ambientPipe_, skyPipe_, tonemapPipe_})
        if (p) vkDestroyPipeline(d, p, nullptr);
    vkDestroyPipelineLayout(d, layout_, nullptr);
    vkDestroyDescriptorPool(d, pool_, nullptr);
    vkDestroyDescriptorSetLayout(d, setLayout_, nullptr);
    for (VkSampler s : {clampSampler_, repeatSampler_, haloSampler_}) vkDestroySampler(d, s, nullptr);
    destroyTargets();
    for (Image* i : {&transLut_, &msLut_, &skyViewLut_, &cirrus_}) ctx_->destroyImage(*i);
    ctx_->destroyBuffer(frameUbo_);
    ctx_->destroyBuffer(lighting_);
    ctx_ = nullptr;
}

void Renderer::writeFrameUbo(const ViewSettings& v) {
    FrameUbo u{};
    const double yaw = deg2rad(v.yawDeg), pitch = deg2rad(v.pitchDeg);
    glm::vec3 eye(0.0f, 0.0f, static_cast<float>(v.eyeHeightM));
    glm::vec3 fwd(static_cast<float>(std::cos(pitch) * std::sin(yaw)), static_cast<float>(std::cos(pitch) * std::cos(yaw)),
                  static_cast<float>(std::sin(pitch)));
    glm::mat4 view = glm::lookAtRH(eye, eye + fwd, glm::vec3(0, 0, 1));
    // Reversed Z (near -> 1, far -> 0) keeps depth precision out to the horizon.
    glm::mat4 proj = glm::perspectiveRH_ZO(static_cast<float>(deg2rad(v.fovDeg)), static_cast<float>(w_) / h_, 30000.0f, 0.05f);
    proj[1][1] *= -1.0f;  // Vulkan clip space has y down
    glm::mat4 viewRot = view;
    viewRot[3] = glm::vec4(0, 0, 0, 1);
    glm::mat4 vp = proj * view;
    glm::mat4 inv = glm::inverse(proj * viewRot);
    std::memcpy(u.viewProj, glm::value_ptr(vp), 64);
    std::memcpy(u.invViewRot, glm::value_ptr(inv), 64);
    if (landscape_) std::memcpy(u.lightViewProj, landscape_->lightViewProj(v), 64);

    Vec3 sun = dirFromAltAz(deg2rad(v.sunElevationDeg), deg2rad(v.sunAzimuthDeg));
    const double sunRadius = deg2rad(0.53 / 2);
    set4(u.camPos, 0, 0, v.eyeHeightM, 0);
    set4(u.sunDir, sun.x, sun.y, sun.z, 1.0);
    set4(u.sunParams, std::cos(sunRadius), kTwoPi * (1 - std::cos(sunRadius)), 0.6, 0);
    // Earth atmosphere, per km: Hillaire 2020 Rayleigh and ozone; aerosol for clean polar air (optical depth
    // ~0.04 at 550 nm, single-scattering albedo 0.9). Hillaire's default (0.005) is far cleaner than real air and,
    // with only three wavelengths, leaves the horizon cyan.
    set4(u.rayleigh, 5.802e-3, 13.558e-3, 33.1e-3, 8.0);
    set4(u.mieScat, 30.0e-3, 30.0e-3, 30.0e-3, 1.2);
    set4(u.mieExt, 33.3e-3, 33.3e-3, 33.3e-3, 0.8);
    set4(u.ozone, 0.650e-3, 1.881e-3, 0.085e-3, 0);
    set4(u.radii, 6360.0, 6460.0, std::max(0.001, v.eyeHeightM * 1e-3), 0);
    set4(u.groundAlbedo, v.groundAlbedo, v.groundAlbedo, v.groundAlbedo, 0);
    set4(u.cloud, v.cloudTau, v.cloudHeightKm, v.cloudTexture, v.cloudTileKm);
    set4(u.flags, v.haloEnabled ? 1 : 0, landscape_ ? 1 : 0, ss_, v.exposureEv);
    set4(u.screen, hdrWidth(), hdrHeight(), 1.0 / hdrWidth(), 1.0 / hdrHeight());
    std::memcpy(frameUbo_.mapped, &u, sizeof u);
}

void Renderer::record(VkCommandBuffer cmd, const ViewSettings& v) {
    writeFrameUbo(v);
    sim_->recordPublish(cmd);

    auto dispatch = [&](VkPipeline p, VkDescriptorSet s, uint32_t gx, uint32_t gy) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, p);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1, &s, 0, nullptr);
        vkCmdDispatch(cmd, gx, gy, 1);
    };
    // The sky-view LUT depends on the sun elevation only.
    if (v.sunElevationDeg != bakedSunElev_) {
        imageBarrier(cmd, skyViewLut_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
        dispatch(svPipe_, setSv_, (kSvW + 7) / 8, (kSvH + 7) / 8);
        imageBarrier(cmd, skyViewLut_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                     VK_ACCESS_2_SHADER_READ_BIT);
        bakedSunElev_ = v.sunElevationDeg;
    }

    // Scene illuminance (the halo map converges, so this runs every frame; it is one workgroup).
    bufferBarrier(cmd, lighting_.buffer, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    dispatch(ambientPipe_, setMain_, 1, 1);
    bufferBarrier(cmd, lighting_.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);

    if (landscape_) landscape_->recordPrepass(cmd, *this, v);

    // HDR scene: sky everywhere, then the landscape over it.
    const uint32_t hw = hdrWidth(), hh = hdrHeight();
    imageBarrier(cmd, hdr_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    imageBarrier(cmd, depth_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                 VK_IMAGE_ASPECT_DEPTH_BIT);
    renderFullscreen(cmd, hdr_.view, depth_.view, hw, hh);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipe_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &setMain_, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    if (landscape_) landscape_->recordDraw(cmd, *this, v);
    vkCmdEndRendering(cmd);
    imageBarrier(cmd, hdr_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT);

    // Display transform into the LDR target.
    imageBarrier(cmd, ldr_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    renderFullscreen(cmd, ldr_.view, VK_NULL_HANDLE, w_, h_);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, tonemapPipe_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &setMain_, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    imageBarrier(cmd, ldr_.image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
}

void Renderer::blitToSwapchain(VkCommandBuffer cmd, VkImage swapImage, uint32_t sw, uint32_t sh) {
    imageBarrier(cmd, swapImage, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageBlit blit{};
    blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.srcOffsets[1] = {static_cast<int32_t>(w_), static_cast<int32_t>(h_), 1};
    blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    blit.dstOffsets[1] = {static_cast<int32_t>(sw), static_cast<int32_t>(sh), 1};
    vkCmdBlitImage(cmd, ldr_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, swapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                   VK_FILTER_LINEAR);
    imageBarrier(cmd, swapImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                 VK_PIPELINE_STAGE_2_BLIT_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
}

std::vector<float> Renderer::readLdr() {
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(w_) * h_ * 8;
    Buffer staging = ctx_->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    VkCommandBuffer cmd = ctx_->beginOneTime();
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    r.imageExtent = {w_, h_, 1};
    vkCmdCopyImageToBuffer(cmd, ldr_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.buffer, 1, &r);
    ctx_->endOneTime(cmd);
    std::vector<float> out(static_cast<size_t>(w_) * h_ * 3);
    const auto* px = static_cast<const uint16_t*>(staging.mapped);
    for (size_t i = 0; i < static_cast<size_t>(w_) * h_; ++i)
        for (int c = 0; c < 3; ++c) out[i * 3 + c] = px[i * 4 + c] / 65535.0f;
    ctx_->destroyBuffer(staging);
    return out;
}

std::vector<float> Renderer::readHdr() {
    const uint32_t hw = hdrWidth(), hh = hdrHeight();
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(hw) * hh * 8;
    Buffer staging = ctx_->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    VkCommandBuffer cmd = ctx_->beginOneTime();
    imageBarrier(cmd, hdr_.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT,
                 VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    r.imageExtent = {hw, hh, 1};
    vkCmdCopyImageToBuffer(cmd, hdr_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging.buffer, 1, &r);
    imageBarrier(cmd, hdr_.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                 VK_ACCESS_2_SHADER_READ_BIT);
    ctx_->endOneTime(cmd);
    std::vector<float> out(static_cast<size_t>(hw) * hh * 3);
    const auto* px = static_cast<const uint16_t*>(staging.mapped);
    for (size_t i = 0; i < static_cast<size_t>(hw) * hh; ++i)
        for (int c = 0; c < 3; ++c) out[i * 3 + c] = glm::unpackHalf1x16(px[i * 4 + c]);
    ctx_->destroyBuffer(staging);
    return out;
}

}  // namespace ophan
