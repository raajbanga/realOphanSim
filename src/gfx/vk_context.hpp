#pragma once
// Minimal Vulkan 1.3 context shared by the GPU simulator and the viewer.
// Works on MoltenVK (portability subset) and native drivers.
#include <vulkan/vulkan.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace ophan::gfx {

#define VK_CHECK(expr)                                                                                        \
    do {                                                                                                      \
        VkResult r_ = (expr);                                                                                 \
        if (r_ != VK_SUCCESS)                                                                                 \
            throw std::runtime_error(std::string("Vulkan error ") + std::to_string(r_) + " at " #expr);      \
    } while (0)

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void* mapped = nullptr;  // non-null for host-visible buffers
};

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0, height = 0, mipLevels = 1, layers = 1;
};

class VkContext {
public:
    // instanceExtensions: e.g. those GLFW requires for a surface (may be empty for headless).
    // If surfaceFactory is set it is called with the instance to create a surface, and the
    // chosen queue family must be able to present to it.
    void init(const std::vector<const char*>& instanceExtensions, bool enableValidation,
              VkSurfaceKHR (*surfaceFactory)(VkInstance, void*) = nullptr, void* surfaceUser = nullptr);
    void destroy();

    VkInstance instance() const { return instance_; }
    VkPhysicalDevice physicalDevice() const { return phys_; }
    VkDevice device() const { return device_; }
    VkQueue queue() const { return queue_; }
    uint32_t queueFamily() const { return queueFamily_; }
    VkSurfaceKHR surface() const { return surface_; }
    VkCommandPool commandPool() const { return cmdPool_; }
    const std::string& deviceName() const { return deviceName_; }

    Buffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible);
    void destroyBuffer(Buffer& b);
    // Upload through a staging copy if the buffer is not host-visible.
    void upload(Buffer& dst, const void* data, VkDeviceSize size, VkDeviceSize offset = 0);

    Image createImage(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, uint32_t mips = 1,
                      uint32_t layers = 1, VkImageCreateFlags flags = 0);
    void destroyImage(Image& img);

    VkShaderModule loadShader(const std::string& spvPath);
    VkCommandBuffer beginOneTime();
    void endOneTime(VkCommandBuffer cmd);  // submits and waits

    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const;

private:
    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkPhysicalDevice phys_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamily_ = 0;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkCommandPool cmdPool_ = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps_{};
    std::string deviceName_;
};

// Pipeline barrier helpers (synchronization2).
void bufferBarrier(VkCommandBuffer cmd, VkBuffer buf, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                   VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);
void imageBarrier(VkCommandBuffer cmd, VkImage img, VkImageLayout oldLayout, VkImageLayout newLayout,
                  VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
                  VkAccessFlags2 dstAccess, VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT,
                  uint32_t mips = VK_REMAINING_MIP_LEVELS, uint32_t layers = VK_REMAINING_ARRAY_LAYERS);

// Compute pipeline from a SPIR-V file with the given descriptor set layout and push-constant size.
struct ComputePipeline {
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    void destroy(VkDevice d) {
        if (pipeline) vkDestroyPipeline(d, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(d, layout, nullptr);
        pipeline = VK_NULL_HANDLE;
        layout = VK_NULL_HANDLE;
    }
};
ComputePipeline createComputePipeline(VkContext& ctx, const std::string& spv, VkDescriptorSetLayout setLayout,
                                      uint32_t pushConstantBytes);

// Directory containing compiled shaders (set at build time, overridable by OPHAN_SHADER_DIR).
std::string shaderDir();

}  // namespace ophan::gfx
