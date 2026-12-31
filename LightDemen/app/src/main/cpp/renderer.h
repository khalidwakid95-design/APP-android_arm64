#pragma once

#include "model_loader.h"

#include <android/native_window.h>
#include <vulkan/vulkan.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace ld {

struct ModelStats {
    uint32_t vertices = 0;
    uint32_t triangles = 0;
    uint32_t meshes = 0;
    uint32_t materials = 0;
    uint32_t textures = 0;
};

class Renderer {
public:
    Renderer();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool initialize(std::string& error);
    void shutdown();
    bool isInitialized() const { return initialized_; }

    // Surface lifecycle (called from the UI thread).
    bool attachWindow(ANativeWindow* window, std::string& error);
    void detachWindow();
    void renderFrame();

    void requestResize() { resizeRequested_.store(true); }
    void setActive(bool active) { paused_.store(!active); }

    // Uploads a parsed model. Returns "OK|verts|tris|meshes|materials|textures"
    // or "ERR|message". The previous model stays intact on parse failure.
    std::string uploadModel(ModelData&& data);

    // UI controls.
    void setMode(int mode);
    void setWireframe(bool enabled);
    void setShowGrid(bool enabled);
    void setAutoRotate(bool enabled);
    void setSolidStyle(int style);
    void setMaterialOverride(int index);
    void setRenderPreset(int preset);
    void setExposure(float exposure);
    void orbit(float dxPixels, float dyPixels);
    void zoom(float scale);
    void pan(float dxNorm, float dyNorm);
    void resetCamera();
    // Resets the camera after a new model has been uploaded.
    void resetCameraForNewModel();

    bool requestScreenshot(const std::string& path);
    std::string rendererInfo() const;
    std::string statusString();

private:
    static constexpr int kMaxFrames = 2;
    static constexpr float kDefaultYaw = 0.62f;
    static constexpr float kDefaultPitch = 0.30f;
    static constexpr float kDefaultDistance = 4.25f;

    struct FrameUbo {
        float viewProj[16];
        float invViewProj[16];
        float view[16];
        float cameraPos[4];
        float keyLightDir[4];
        float fillLightDir[4];
        float rimLightDir[4];
        float params[4];
        float extra[4];
    };

    struct MaterialPush {
        float baseColor[4];
        float pbr[4];
        float emissive[4];
    };

    struct GpuTexture {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
    };

    struct GpuMaterial {
        MaterialData data;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    // Initialization helpers.
    void destroyLocked();
    bool createInstanceLocked(std::string& error);
    bool pickDeviceLocked(std::string& error);
    bool createDeviceLocked(std::string& error);
    bool createDescriptorLayoutsLocked(std::string& error);
    bool createFrameResourcesLocked(std::string& error);
    bool createDefaultTextureLocked(std::string& error);

    // Swapchain helpers.
    bool createSwapchainLocked(std::string& error);
    bool recreateSwapchainLocked();
    void destroySwapchainLocked();
    void destroySurfaceLocked();
    bool createRenderPassLocked(std::string& error);
    bool createPipelinesLocked(std::string& error);
    bool createAttachmentsLocked(std::string& error);
    bool chooseSwapSurfaceFormat(VkFormat& format, VkColorSpaceKHR& colorSpace) const;
    bool pickDepthFormat(VkFormat& format) const;
    bool supportsFormat(VkFormat format, VkImageUsageFlags usage, VkSampleCountFlagBits samples) const;
    VkPipeline createGraphicsPipelineLocked(VkPipelineLayout layout,
                                            VkPipelineShaderStageCreateInfo* stages,
                                            uint32_t stageCount,
                                            bool vertexInput,
                                            bool linePolygon,
                                            bool depthTest,
                                            bool depthWrite,
                                            bool premultipliedBlend);

    // Resource helpers.
    uint32_t findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags properties) const;
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                      VkBuffer& buffer, VkDeviceMemory& memory) const;
    bool createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                                 VkBuffer& buffer, VkDeviceMemory& memory);
    bool uploadBufferData(VkBuffer buffer, VkDeviceMemory memory, const void* data, VkDeviceSize size);
    bool createTexture(const TextureData& data, GpuTexture& out);
    void destroyTexture(GpuTexture& tex) const;
    bool createAttachmentImage(VkFormat format, VkImageUsageFlags usage, VkSampleCountFlagBits samples,
                               VkImageAspectFlags aspect, VkImage& image, VkDeviceMemory& memory,
                               VkImageView& view) const;
    VkShaderModule createShaderModule(const unsigned char* data, size_t size) const;
    VkCommandBuffer beginSingleTimeCommands() const;
    void endSingleTimeCommands(VkCommandBuffer cmd) const;
    void updateFrameUbo(int frame, float dt);
    bool recordCommandBuffer(int frame, uint32_t imageIndex, VkBuffer screenshotBuffer, bool doCapture);
    void captureScreenshot(const std::string& path, VkBuffer buffer, VkDeviceMemory memory);
    void updateCamera();

    std::string currentMaterialColor(int index) const;

    mutable std::mutex mutex_;
    bool initialized_ = false;

    // Instance / device.
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    uint32_t queueFamily_ = 0;
    VkPhysicalDeviceProperties deviceProps_{};
    VkPhysicalDeviceFeatures deviceFeatures_{};
    bool fillModeNonSolid_ = false;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    std::string gpuName_;
    std::string apiVersion_;

    // Window / swapchain.
    ANativeWindow* window_ = nullptr;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    std::vector<VkImage> swapImages_;
    std::vector<VkImageView> swapViews_;
    VkFormat swapFormat_ = VK_FORMAT_R8G8B8A8_UNORM;
    VkColorSpaceKHR swapColorSpace_ = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D swapExtent_{0, 0};
    VkFormat depthFormat_ = VK_FORMAT_D24_UNORM_S8_UINT;
    VkSampleCountFlagBits sampleCount_ = VK_SAMPLE_COUNT_1_BIT;
    VkRenderPass renderPass_ = VK_NULL_HANDLE;
    VkPipeline backgroundPipeline_ = VK_NULL_HANDLE;
    VkPipeline gridPipeline_ = VK_NULL_HANDLE;
    VkPipeline meshPipeline_ = VK_NULL_HANDLE;
    VkPipeline wirePipeline_ = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> framebuffers_;
    VkImage msaaImage_ = VK_NULL_HANDLE;
    VkDeviceMemory msaaMemory_ = VK_NULL_HANDLE;
    VkImageView msaaView_ = VK_NULL_HANDLE;
    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory_ = VK_NULL_HANDLE;
    VkImageView depthView_ = VK_NULL_HANDLE;
    std::vector<VkSemaphore> renderFinishedSemaphores_;
    std::vector<VkFence> imagesInFlight_;
    bool swapchainReady_ = false;
    bool captureSupported_ = false;

    // Descriptor + pipeline layouts.
    VkDescriptorSetLayout frameSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout materialSetLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout backgroundLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout gridLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout meshLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool framePool_ = VK_NULL_HANDLE;
    VkDescriptorPool materialPool_ = VK_NULL_HANDLE;

    // Per-frame resources.
    VkFence frameFences_[kMaxFrames] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkSemaphore imageAvailable_[kMaxFrames] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkCommandBuffer commandBuffers_[kMaxFrames] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkBuffer uniformBuffers_[kMaxFrames] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    VkDeviceMemory uniformMemory_[kMaxFrames] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    FrameUbo* uniformMapped_[kMaxFrames] = {nullptr, nullptr};
    VkDescriptorSet frameDescriptorSets_[kMaxFrames] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    int currentFrame_ = 0;

    // Scene resources.
    std::vector<GpuTexture> textures_; // [0] is the 1x1 white fallback texture.
    VkBuffer vertexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory vertexMemory_ = VK_NULL_HANDLE;
    VkBuffer indexBuffer_ = VK_NULL_HANDLE;
    VkDeviceMemory indexMemory_ = VK_NULL_HANDLE;
    std::vector<SubmeshData> submeshes_;
    std::vector<GpuMaterial> materials_;
    uint32_t totalIndexCount_ = 0;
    ModelStats stats_;

    // Camera and UI state.
    float yaw_ = kDefaultYaw;
    float pitch_ = kDefaultPitch;
    float distance_ = kDefaultDistance;
    bool autoFit_ = true;
    float targetX_ = 0.0f;
    float targetY_ = 0.72f;
    float targetZ_ = 0.0f;
    int mode_ = 0;
    int solidStyle_ = 0;
    int renderPreset_ = 0;
    int materialOverride_ = 0;
    float exposure_ = 1.0f;
    bool wireframe_ = false;
    bool showGrid_ = true;
    bool autoRotate_ = true;

    // Timing / status.
    std::chrono::steady_clock::time_point lastFrameTime_;
    std::chrono::steady_clock::time_point lastRecreateAttempt_;
    std::chrono::steady_clock::time_point fpsWindowStart_;
    uint32_t fpsFrameCount_ = 0;
    float elapsedSeconds_ = 0.0f;
    std::atomic<float> fps_{0.0f};
    std::atomic<bool> paused_{false};
    std::atomic<bool> resizeRequested_{false};
    std::string lastError_;

    // Screenshot request.
    bool screenshotPending_ = false;
    std::string screenshotPath_;
};

} // namespace ld
