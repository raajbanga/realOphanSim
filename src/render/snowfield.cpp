#include "render/snowfield.hpp"

#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_RADIANS
#include <cgltf.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "core/math.hpp"
#include "render/renderer.hpp"
#include "render/textures.hpp"

namespace ophan {

using namespace gfx;

namespace {

constexpr uint32_t kShadowSize = 2048;
constexpr float kShadowHalfExtent = 70.0f;  // meters around the observer

struct Vertex {
    float pos[3];
    float normal[3];
    float mat[4];
};

// glTF (Y-up, +Z toward the viewer) -> app world (Z-up): inverse of Blender's export (x, z, -y).
glm::vec3 toWorld(const glm::vec3& g) { return {g.x, -g.z, g.y}; }

void loadGlb(const std::string& path, std::vector<Vertex>& verts, std::vector<uint32_t>& indices) {
    cgltf_options opts{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opts, path.c_str(), &data) != cgltf_result_success) throw std::runtime_error("cannot parse " + path);
    if (cgltf_load_buffers(&opts, data, path.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        throw std::runtime_error("cannot load buffers of " + path);
    }
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node& node = data->nodes[ni];
        if (!node.mesh) continue;
        float m[16];
        cgltf_node_transform_world(&node, m);
        glm::mat4 world = glm::make_mat4(m);
        glm::mat3 nrm = glm::transpose(glm::inverse(glm::mat3(world)));
        for (cgltf_size pi = 0; pi < node.mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node.mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;
            const cgltf_accessor *pos = nullptr, *nor = nullptr;
            for (cgltf_size a = 0; a < prim.attributes_count; ++a) {
                if (prim.attributes[a].type == cgltf_attribute_type_position) pos = prim.attributes[a].data;
                if (prim.attributes[a].type == cgltf_attribute_type_normal) nor = prim.attributes[a].data;
            }
            if (!pos || !nor) continue;
            float base[4] = {0.8f, 0.8f, 0.8f, 1.0f}, rough = 0.6f;
            if (prim.material && prim.material->has_pbr_metallic_roughness) {
                std::memcpy(base, prim.material->pbr_metallic_roughness.base_color_factor, sizeof base);
                rough = prim.material->pbr_metallic_roughness.roughness_factor;
            }
            auto first = static_cast<uint32_t>(verts.size());
            for (cgltf_size v = 0; v < pos->count; ++v) {
                float p[3], n[3];
                cgltf_accessor_read_float(pos, v, p, 3);
                cgltf_accessor_read_float(nor, v, n, 3);
                glm::vec3 wp = toWorld(glm::vec3(world * glm::vec4(p[0], p[1], p[2], 1.0f)));
                glm::vec3 wn = glm::normalize(toWorld(nrm * glm::vec3(n[0], n[1], n[2])));
                verts.push_back({{wp.x, wp.y, wp.z}, {wn.x, wn.y, wn.z}, {base[0], base[1], base[2], rough}});
            }
            if (prim.indices) {
                for (cgltf_size i = 0; i < prim.indices->count; ++i)
                    indices.push_back(first + static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i)));
            } else {
                for (cgltf_size i = 0; i < pos->count; ++i) indices.push_back(first + static_cast<uint32_t>(i));
            }
        }
    }
    cgltf_free(data);
    if (indices.empty()) throw std::runtime_error("no triangles in " + path);
}

VkPipeline createMeshPipeline(VkContext& ctx, VkPipelineLayout layout, const char* vs, const char* fs, VkFormat color,
                              VkFormat depth, bool shadow) {
    VkShaderModule vmod = ctx.loadShader(shaderDir() + "/" + vs);
    VkShaderModule fmod = fs ? ctx.loadShader(shaderDir() + "/" + fs) : VK_NULL_HANDLE;
    VkPipelineShaderStageCreateInfo stages[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vmod, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fmod, "main", nullptr}};
    VkVertexInputBindingDescription bind{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[3] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, pos)},
                                                  {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
                                                  {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vertex, mat)}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &bind;
    vi.vertexAttributeDescriptionCount = shadow ? 1 : 3;
    vi.pVertexAttributeDescriptions = attrs;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1;
    vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1.0f;
    rs.depthBiasEnable = shadow ? VK_TRUE : VK_FALSE;
    rs.depthBiasConstantFactor = 1.5f;
    rs.depthBiasSlopeFactor = 2.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = shadow ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_GREATER_OR_EQUAL;  // main pass is reversed-Z
    VkPipelineColorBlendAttachmentState cb{};
    cb.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cbs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cbs.attachmentCount = shadow ? 0 : 1;
    cbs.pAttachments = &cb;
    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2;
    dy.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo rci{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rci.colorAttachmentCount = shadow ? 0 : 1;
    rci.pColorAttachmentFormats = &color;
    rci.depthAttachmentFormat = depth;
    VkGraphicsPipelineCreateInfo gci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gci.pNext = &rci;
    gci.stageCount = fs ? 2 : 1;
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
    vkDestroyShaderModule(ctx.device(), vmod, nullptr);
    if (fmod) vkDestroyShaderModule(ctx.device(), fmod, nullptr);
    return p;
}

}  // namespace

void Snowfield::init(VkContext& ctx, Renderer& renderer, const std::string& glbPath) {
    ctx_ = &ctx;
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    loadGlb(glbPath, verts, indices);
    indexCount_ = static_cast<uint32_t>(indices.size());
    vbo_ = ctx.createBuffer(verts.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, false);
    ibo_ = ctx.createBuffer(indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT, false);
    ctx.upload(vbo_, verts.data(), verts.size() * sizeof(Vertex));
    ctx.upload(ibo_, indices.data(), indices.size() * sizeof(uint32_t));

    shadow_ = ctx.createImage(kShadowSize, kShadowSize, VK_FORMAT_D32_SFLOAT,
                              VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
    VK_CHECK(vkCreateSampler(ctx.device(), &sci, nullptr, &shadowSampler_));

    // Precomputed wind-packed snow detail: an 8 m tile, 1.5 cm relief (std dev).
    {
        constexpr int n = 512;
        std::vector<float> slopes = makeSnowSlopeField(n, 8.0f, 0.015f);
        std::vector<float> rgba(static_cast<size_t>(n) * n * 4, 0.0f);
        for (size_t i = 0; i < static_cast<size_t>(n) * n; ++i) {
            rgba[i * 4 + 0] = slopes[i * 2 + 0];
            rgba[i * 4 + 1] = slopes[i * 2 + 1];
        }
        snowSlopes_ = uploadTextureRgba16f(ctx, n, rgba);
        VkSamplerCreateInfo ssci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        ssci.magFilter = ssci.minFilter = VK_FILTER_LINEAR;
        ssci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        ssci.addressModeU = ssci.addressModeV = ssci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        ssci.maxLod = 16.0f;
        VK_CHECK(vkCreateSampler(ctx.device(), &ssci, nullptr, &snowSampler_));
    }

    VkDescriptorSetLayoutBinding b[2] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = 2;
    lci.pBindings = b;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device(), &lci, nullptr, &setLayout_));
    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = 1;
    pci.poolSizeCount = 1;
    pci.pPoolSizes = &ps;
    VK_CHECK(vkCreateDescriptorPool(ctx.device(), &pci, nullptr, &pool_));
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &setLayout_;
    VK_CHECK(vkAllocateDescriptorSets(ctx.device(), &ai, &set_));
    VkDescriptorImageInfo ii[2] = {{shadowSampler_, shadow_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                   {snowSampler_, snowSlopes_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    for (uint32_t i = 0; i < 2; ++i) {
        w[i].dstSet = set_;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &ii[i];
    }
    vkUpdateDescriptorSets(ctx.device(), 2, w, 0, nullptr);

    VkDescriptorSetLayout layouts[2] = {renderer.setLayout(), setLayout_};
    VkPipelineLayoutCreateInfo plci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    plci.setLayoutCount = 2;
    plci.pSetLayouts = layouts;
    VK_CHECK(vkCreatePipelineLayout(ctx.device(), &plci, nullptr, &layout_));
    mainPipe_ = createMeshPipeline(ctx, layout_, "terrain.vert.spv", "terrain.frag.spv", Renderer::hdrFormat(),
                                   Renderer::depthFormat(), false);
    shadowPipe_ = createMeshPipeline(ctx, layout_, "shadow.vert.spv", nullptr, VK_FORMAT_UNDEFINED, VK_FORMAT_D32_SFLOAT, true);
}

void Snowfield::destroy() {
    if (!ctx_) return;
    VkDevice d = ctx_->device();
    vkDeviceWaitIdle(d);
    vkDestroyPipeline(d, mainPipe_, nullptr);
    vkDestroyPipeline(d, shadowPipe_, nullptr);
    vkDestroyPipelineLayout(d, layout_, nullptr);
    vkDestroyDescriptorPool(d, pool_, nullptr);
    vkDestroyDescriptorSetLayout(d, setLayout_, nullptr);
    vkDestroySampler(d, shadowSampler_, nullptr);
    vkDestroySampler(d, snowSampler_, nullptr);
    ctx_->destroyImage(shadow_);
    ctx_->destroyImage(snowSlopes_);
    ctx_->destroyBuffer(vbo_);
    ctx_->destroyBuffer(ibo_);
    ctx_ = nullptr;
}

const float* Snowfield::lightViewProj(const ViewSettings& v) {
    Vec3 s = dirFromAltAz(deg2rad(std::max(v.sunElevationDeg, 1.0)), deg2rad(v.sunAzimuthDeg));
    glm::vec3 sun(static_cast<float>(s.x), static_cast<float>(s.y), static_cast<float>(s.z));
    glm::vec3 up = std::fabs(sun.z) > 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
    glm::mat4 view = glm::lookAtRH(sun * 400.0f, glm::vec3(0.0f), up);
    glm::mat4 proj = glm::orthoRH_ZO(-kShadowHalfExtent, kShadowHalfExtent, -kShadowHalfExtent, kShadowHalfExtent, 1.0f, 900.0f);
    glm::mat4 lvp = proj * view;
    std::memcpy(lightViewProj_, glm::value_ptr(lvp), 64);
    return lightViewProj_;
}

void Snowfield::recordPrepass(VkCommandBuffer cmd, Renderer& r, const ViewSettings& v) {
    // The shadow map depends only on the sun.
    if (shadowInitialized_ && v.sunElevationDeg == shadowSunElev_ && v.sunAzimuthDeg == shadowSunAz_) return;
    shadowSunElev_ = v.sunElevationDeg;
    shadowSunAz_ = v.sunAzimuthDeg;
    imageBarrier(cmd, shadow_.image, shadowInitialized_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                 VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                 VK_IMAGE_ASPECT_DEPTH_BIT);
    shadowInitialized_ = true;
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = shadow_.view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth.clearValue.depthStencil = {1.0f, 0};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {kShadowSize, kShadowSize}};
    ri.layerCount = 1;
    ri.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &ri);
    VkViewport vp{0, 0, static_cast<float>(kShadowSize), static_cast<float>(kShadowSize), 0, 1};
    VkRect2D sc{{0, 0}, {kShadowSize, kShadowSize}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipe_);
    VkDescriptorSet sets[2] = {r.mainSet(), set_};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, sets, 0, nullptr);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vbo_.buffer, &off);
    vkCmdBindIndexBuffer(cmd, ibo_.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, indexCount_, 1, 0, 0, 0);
    vkCmdEndRendering(cmd);
    imageBarrier(cmd, shadow_.image, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
}

void Snowfield::recordDraw(VkCommandBuffer cmd, Renderer& r, const ViewSettings&) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mainPipe_);
    VkDescriptorSet sets[2] = {r.mainSet(), set_};
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 2, sets, 0, nullptr);
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vbo_.buffer, &off);
    vkCmdBindIndexBuffer(cmd, ibo_.buffer, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, indexCount_, 1, 0, 0, 0);
}

}  // namespace ophan
