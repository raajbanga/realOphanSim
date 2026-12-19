#include "sim/gpu_sim.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "core/optics.hpp"
#include "core/path_class.hpp"

namespace ophan {

using namespace gfx;

namespace {

constexpr int kMaxPoly = 12;
constexpr uint32_t kMaxFacesTotal = 1024;
constexpr uint32_t kMaxPops = 16;
constexpr uint32_t kInvCdfSize = 4096;
constexpr uint32_t kRaysPerThread = 4;

struct GpuFace {
    float plane[4];
    float info[4];
    float cdf[12];
    float verts[kMaxPoly][4];
};
static_assert(sizeof(GpuFace) == 16 * 17, "GpuFace must match std430 Face");

struct GpuPop {
    uint32_t a[4];
    float b[4];
    float c[4];
};

// std140 SimParams, see shaders/halo_common.glsl.
struct GpuParams {
    float sunDir[4];
    float sunT1[4];
    float sunT2[4];
    float mono[4];
    uint32_t counts[4];
    uint32_t run[4];
    float specRange[4];
    float classColor[static_cast<int>(PathClass::Count)][4];
};

void put3(float* dst, const Vec3& v, float w) {
    dst[0] = static_cast<float>(v.x);
    dst[1] = static_cast<float>(v.y);
    dst[2] = static_cast<float>(v.z);
    dst[3] = w;
}

}  // namespace

void GpuHaloSim::init(VkContext& ctx, int mapWidth, int mapHeight) {
    ctx_ = &ctx;
    w_ = mapWidth;
    h_ = mapHeight;
    const VkDeviceSize mapBytes = static_cast<VkDeviceSize>(w_) * h_ * 3 * sizeof(float);
    params_ = ctx.createBuffer(sizeof(GpuParams), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    faces_ = ctx.createBuffer(sizeof(GpuFace) * kMaxFacesTotal, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    pops_ = ctx.createBuffer(sizeof(GpuPop) * kMaxPops, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    invCdf_ = ctx.createBuffer(sizeof(float) * kInvCdfSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    spec_ = ctx.createBuffer(sizeof(float) * 4 * 1024, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    batch_ = ctx.createBuffer(mapBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    accum_ = ctx.createBuffer(mapBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);

    VkCommandBuffer cmd = ctx.beginOneTime();
    vkCmdFillBuffer(cmd, batch_.buffer, 0, VK_WHOLE_SIZE, 0);
    vkCmdFillBuffer(cmd, accum_.buffer, 0, VK_WHOLE_SIZE, 0);
    ctx.endOneTime(cmd);

    VkDescriptorSetLayoutBinding b[7]{};
    for (uint32_t i = 0; i < 7; ++i) {
        b[i].binding = i;
        b[i].descriptorType = i == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = 7;
    lci.pBindings = b;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device(), &lci, nullptr, &setLayout_));
    VkDescriptorPoolSize sizes[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6}};
    VkDescriptorPoolCreateInfo pci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pci.maxSets = 1;
    pci.poolSizeCount = 2;
    pci.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(ctx.device(), &pci, nullptr, &pool_));
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &setLayout_;
    VK_CHECK(vkAllocateDescriptorSets(ctx.device(), &ai, &set_));
    const Buffer* bufs[7] = {&params_, &faces_, &pops_, &invCdf_, &spec_, &batch_, &accum_};
    VkDescriptorBufferInfo infos[7];
    VkWriteDescriptorSet writes[7];
    for (uint32_t i = 0; i < 7; ++i) {
        infos[i] = {bufs[i]->buffer, 0, VK_WHOLE_SIZE};
        writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        writes[i].dstSet = set_;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = b[i].descriptorType;
        writes[i].pBufferInfo = &infos[i];
    }
    vkUpdateDescriptorSets(ctx.device(), 7, writes, 0, nullptr);

    trace_ = createComputePipeline(ctx, shaderDir() + "/halo_trace.comp.spv", setLayout_, 8);
    resolve_ = createComputePipeline(ctx, shaderDir() + "/halo_resolve.comp.spv", setLayout_, 8);
    paramBytes_.resize(sizeof(GpuParams));

    // Normalized halo texture for renderers.
    haloImage_ = ctx.createImage(static_cast<uint32_t>(w_), static_cast<uint32_t>(h_), VK_FORMAT_R16G16B16A16_SFLOAT,
                                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    cmd = ctx.beginOneTime();
    imageBarrier(cmd, haloImage_.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    ctx.endOneTime(cmd);
    VkDescriptorSetLayoutBinding pb[2] = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo plci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    plci.bindingCount = 2;
    plci.pBindings = pb;
    VK_CHECK(vkCreateDescriptorSetLayout(ctx.device(), &plci, nullptr, &pubLayout_));
    VkDescriptorPoolSize psz[2] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1}};
    VkDescriptorPoolCreateInfo ppci{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    ppci.maxSets = 1;
    ppci.poolSizeCount = 2;
    ppci.pPoolSizes = psz;
    VK_CHECK(vkCreateDescriptorPool(ctx.device(), &ppci, nullptr, &pubPool_));
    VkDescriptorSetAllocateInfo pai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    pai.descriptorPool = pubPool_;
    pai.descriptorSetCount = 1;
    pai.pSetLayouts = &pubLayout_;
    VK_CHECK(vkAllocateDescriptorSets(ctx.device(), &pai, &pubSet_));
    VkDescriptorBufferInfo accInfo{accum_.buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorImageInfo imgInfo{VK_NULL_HANDLE, haloImage_.view, VK_IMAGE_LAYOUT_GENERAL};
    VkWriteDescriptorSet pw[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    pw[0].dstSet = pw[1].dstSet = pubSet_;
    pw[0].dstBinding = 0;
    pw[0].descriptorCount = 1;
    pw[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    pw[0].pBufferInfo = &accInfo;
    pw[1].dstBinding = 1;
    pw[1].descriptorCount = 1;
    pw[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    pw[1].pImageInfo = &imgInfo;
    vkUpdateDescriptorSets(ctx.device(), 2, pw, 0, nullptr);
    publish_ = createComputePipeline(ctx, shaderDir() + "/halo_publish.comp.spv", pubLayout_, 12);
}

void GpuHaloSim::recordPublish(VkCommandBuffer cmd) {
    // Previous frame's sampling of the image must finish before it is rewritten.
    imageBarrier(cmd, haloImage_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT);
    struct {
        float invLaunched;
        uint32_t w, h;
    } pc{launchedRays_ > 0 && !pendingClear_ ? static_cast<float>(1.0 / launchedRays_) : 0.0f, static_cast<uint32_t>(w_),
         static_cast<uint32_t>(h_)};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, publish_.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, publish_.layout, 0, 1, &pubSet_, 0, nullptr);
    vkCmdPushConstants(cmd, publish_.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
    vkCmdDispatch(cmd, (static_cast<uint32_t>(w_) + 15) / 16, (static_cast<uint32_t>(h_) + 15) / 16, 1);
    imageBarrier(cmd, haloImage_.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_READ_BIT);
}

void GpuHaloSim::destroy() {
    if (!ctx_) return;
    VkDevice d = ctx_->device();
    vkDeviceWaitIdle(d);
    trace_.destroy(d);
    resolve_.destroy(d);
    publish_.destroy(d);
    if (pubPool_) vkDestroyDescriptorPool(d, pubPool_, nullptr);
    if (pubLayout_) vkDestroyDescriptorSetLayout(d, pubLayout_, nullptr);
    ctx_->destroyImage(haloImage_);
    if (pool_) vkDestroyDescriptorPool(d, pool_, nullptr);
    if (setLayout_) vkDestroyDescriptorSetLayout(d, setLayout_, nullptr);
    for (Buffer* b : {&params_, &faces_, &pops_, &invCdf_, &spec_, &batch_, &accum_}) ctx_->destroyBuffer(*b);
    ctx_ = nullptr;
}

void GpuHaloSim::setJob(const SimJob& job, bool ophan) {
    vkDeviceWaitIdle(ctx_->device());  // tables and params are host-visible and in use by the GPU
    job_ = job;
    ophan_ = ophan;
    haveJob_ = true;
    if (job.populations.size() > kMaxPops) throw std::runtime_error("too many populations for GPU sim");
    PreparedJob prepared(job_);  // computes mean projected areas and sun frame

    std::vector<GpuFace> faces;
    std::vector<GpuPop> pops;
    double total = 0;
    for (const auto& p : job_.populations) total += std::max(0.0, p.weight);
    double cum = 0;
    for (size_t pi = 0; pi < job_.populations.size(); ++pi) {
        const Population& p = job_.populations[pi];
        GpuPop gp{};
        gp.a[0] = static_cast<uint32_t>(faces.size());
        gp.a[1] = static_cast<uint32_t>(p.crystal.faces().size());
        gp.a[2] = static_cast<uint32_t>(p.orientation.mode);
        gp.a[3] = p.orientation.spinSigmaDeg >= 180.0 ? 1u : 0u;
        cum += std::max(0.0, p.weight) / total;
        gp.b[0] = pi + 1 == job_.populations.size() ? 1.0f : static_cast<float>(cum);
        gp.b[1] = static_cast<float>(deg2rad(p.orientation.tiltSigmaDeg));
        gp.b[2] = static_cast<float>(deg2rad(p.orientation.rollSigmaDeg));
        gp.b[3] = static_cast<float>(deg2rad(p.orientation.spinSigmaDeg));
        gp.c[0] = static_cast<float>(1.0 / prepared.meanProjectedArea(pi));
        pops.push_back(gp);
        for (const Face& f : p.crystal.faces()) {
            if (f.polygon.size() > kMaxPoly) throw std::runtime_error("face has too many vertices for GPU sim");
            GpuFace g{};
            put3(g.plane, f.plane.normal, static_cast<float>(f.plane.offset));
            g.info[0] = static_cast<float>(f.area);
            g.info[1] = static_cast<float>(static_cast<int>(f.plane.kind));
            g.info[2] = static_cast<float>(f.plane.kindIndex);
            g.info[3] = static_cast<float>(f.polygon.size());
            for (size_t t = 0; t < f.triangleCdf.size(); ++t) g.cdf[t] = static_cast<float>(f.triangleCdf[t]);
            for (size_t v = 0; v < f.polygon.size(); ++v) put3(g.verts[v], f.polygon[v], 1.0f);
            faces.push_back(g);
        }
    }
    if (faces.size() > kMaxFacesTotal) throw std::runtime_error("too many faces for GPU sim");
    ctx_->upload(faces_, faces.data(), sizeof(GpuFace) * faces.size());
    ctx_->upload(pops_, pops.data(), sizeof(GpuPop) * pops.size());

    // Spectral tables: inverse CDF for wavelength sampling, and per-nm (rgb weight, n).
    const SpectralSampler& s = prepared.spectrum();
    std::vector<float> inv(kInvCdfSize);
    for (uint32_t i = 0; i < kInvCdfSize; ++i)
        inv[i] = static_cast<float>(s.sample(std::min(0.999999999, static_cast<double>(i) / (kInvCdfSize - 1))));
    ctx_->upload(invCdf_, inv.data(), sizeof(float) * inv.size());
    int nSpec = static_cast<int>(std::ceil(job_.maxWavelengthNm - job_.minWavelengthNm)) + 1;
    if (nSpec > 1024) throw std::runtime_error("wavelength range too wide for GPU table");
    std::vector<float> spec(static_cast<size_t>(nSpec) * 4);
    for (int i = 0; i < nSpec; ++i) {
        double l = job_.minWavelengthNm + i;
        Vec3 w = s.rgbWeight(l);
        put3(&spec[static_cast<size_t>(i) * 4], w, static_cast<float>(iceRefractiveIndex(l)));
    }
    ctx_->upload(spec_, spec.data(), sizeof(float) * spec.size());

    GpuParams gp{};
    put3(gp.sunDir, prepared.sunDir(), static_cast<float>(prepared.cosSunRadius()));
    put3(gp.sunT1, prepared.sunTangent1(), 0);
    put3(gp.sunT2, prepared.sunTangent2(), 0);
    gp.mono[0] = static_cast<float>(job_.monoWavelengthNm);
    gp.mono[1] = static_cast<float>(job_.monoWavelengthNm > 0 ? iceRefractiveIndex(job_.monoWavelengthNm) : 1.31);
    gp.counts[0] = static_cast<uint32_t>(pops.size());
    gp.counts[1] = static_cast<uint32_t>(job_.maxInteractions);
    gp.counts[2] = static_cast<uint32_t>(w_);
    gp.counts[3] = static_cast<uint32_t>(h_);
    gp.run[0] = classMask_;
    gp.run[2] = ophan_ ? 1u : 0u;
    gp.run[3] = kRaysPerThread;
    gp.specRange[0] = static_cast<float>(job_.minWavelengthNm);
    gp.specRange[1] = static_cast<float>(job_.maxWavelengthNm);
    gp.specRange[2] = static_cast<float>(kInvCdfSize);
    gp.specRange[3] = static_cast<float>(nSpec);
    for (int k = 0; k < static_cast<int>(PathClass::Count); ++k)
        put3(gp.classColor[k], pathClassColor(static_cast<PathClass>(k)), 1.0f);
    std::memcpy(paramBytes_.data(), &gp, sizeof gp);
    std::memcpy(params_.mapped, paramBytes_.data(), sizeof gp);
    reset();
}

void GpuHaloSim::setOphan(bool ophan) {
    if (ophan == ophan_) return;
    ophan_ = ophan;
    vkDeviceWaitIdle(ctx_->device());
    reinterpret_cast<GpuParams*>(paramBytes_.data())->run[2] = ophan ? 1u : 0u;
    std::memcpy(params_.mapped, paramBytes_.data(), sizeof(GpuParams));
    reset();
}

void GpuHaloSim::setClassMask(uint32_t mask) {
    if (mask == classMask_) return;
    vkDeviceWaitIdle(ctx_->device());
    classMask_ = mask;
    reinterpret_cast<GpuParams*>(paramBytes_.data())->run[0] = mask;
    if (haveJob_) std::memcpy(params_.mapped, paramBytes_.data(), sizeof(GpuParams));
    reset();
}

void GpuHaloSim::recordBatch(VkCommandBuffer cmd, uint32_t rays) {
    if (!haveJob_) return;
    uint32_t tpc[2] = {0x6a09e667u ^ (batchIndex_++ * 0x9e3779b9u), rays};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, trace_.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, trace_.layout, 0, 1, &set_, 0, nullptr);
    vkCmdPushConstants(cmd, trace_.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof tpc, tpc);
    uint32_t threads = (rays + kRaysPerThread - 1) / kRaysPerThread;
    vkCmdDispatch(cmd, (threads + 63) / 64, 1, 1);
    bufferBarrier(cmd, batch_.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
    bufferBarrier(cmd, accum_.buffer, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_READ_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                  VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);

    uint32_t pc[2] = {static_cast<uint32_t>(w_) * static_cast<uint32_t>(h_) * 3u, pendingClear_ ? 1u : 0u};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, resolve_.pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, resolve_.layout, 0, 1, &set_, 0, nullptr);
    vkCmdPushConstants(cmd, resolve_.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, pc);
    vkCmdDispatch(cmd, (pc[0] + 255) / 256, 1, 1);
    bufferBarrier(cmd, accum_.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                      VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                  VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT);
    bufferBarrier(cmd, batch_.buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
    if (pendingClear_) launchedRays_ = 0;
    pendingClear_ = false;
    launchedRays_ += rays;
}

std::vector<float> GpuHaloSim::readNormalized() {
    Buffer staging = ctx_->createBuffer(accum_.size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    VkCommandBuffer cmd = ctx_->beginOneTime();
    VkBufferCopy region{0, 0, accum_.size};
    vkCmdCopyBuffer(cmd, accum_.buffer, staging.buffer, 1, &region);
    ctx_->endOneTime(cmd);
    std::vector<float> out(static_cast<size_t>(w_) * h_ * 3);
    std::memcpy(out.data(), staging.mapped, out.size() * sizeof(float));
    ctx_->destroyBuffer(staging);
    const double dPhi = kTwoPi / w_;
    for (int y = 0; y < h_; ++y) {
        double eTop = kPi / 2 - kPi * y / h_, eBot = kPi / 2 - kPi * (y + 1) / h_;
        double scale = 1.0 / (std::max(1.0, launchedRays_) * dPhi * (std::sin(eTop) - std::sin(eBot)));
        for (int i = 0; i < w_ * 3; ++i) out[static_cast<size_t>(y) * w_ * 3 + i] *= static_cast<float>(scale);
    }
    return out;
}

}  // namespace ophan
