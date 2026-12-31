#ifndef VK_USE_PLATFORM_ANDROID_KHR
#define VK_USE_PLATFORM_ANDROID_KHR
#endif

#include "renderer.h"
#include "math3d.h"

#include "fullscreen_vert_spv.h"
#include "background_frag_spv.h"
#include "grid_frag_spv.h"
#include "mesh_vert_spv.h"
#include "mesh_frag_spv.h"

#include "stb_image_write.h"

#include <android/log.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <thread>
#include <utility>

#define LD_TAG "LightDemenRenderer"
#define LD_LOGI(...) __android_log_print(ANDROID_LOG_INFO, LD_TAG, __VA_ARGS__)
#define LD_LOGW(...) __android_log_print(ANDROID_LOG_WARN, LD_TAG, __VA_ARGS__)
#define LD_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LD_TAG, __VA_ARGS__)

namespace ld {
namespace {

constexpr int kMaxMaterialSets = 512;

std::string sanitizeError(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        if (c == '|' || c == '\n' || c == '\r' || c == '\t') out.push_back(' ');
        else out.push_back(c);
    }
    return out;
}

} // namespace

Renderer::Renderer() {
    const auto now = std::chrono::steady_clock::now();
    lastFrameTime_ = now;
    fpsWindowStart_ = now;
    lastRecreateAttempt_ = now - std::chrono::seconds(1);
}

Renderer::~Renderer() {
    shutdown();
}

bool Renderer::initialize(std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    static_assert(sizeof(FrameUbo) == 288, "FrameUbo must match std140 shader layout");
    static_assert(sizeof(MaterialPush) == 48, "MaterialPush must match shader push constants");

    destroyLocked();

    // Reset runtime state for a clean initialization (also used by retry).
    paused_.store(false);
    resizeRequested_.store(false);
    screenshotPending_ = false;
    screenshotPath_.clear();
    window_ = nullptr;
    swapchainReady_ = false;
    captureSupported_ = false;
    lastError_.clear();
    gpuName_.clear();
    apiVersion_.clear();
    textures_.clear();
    submeshes_.clear();
    materials_.clear();
    stats_ = ModelStats{};
    totalIndexCount_ = 0;
    mode_ = 0;
    solidStyle_ = 0;
    renderPreset_ = 0;
    materialOverride_ = 0;
    exposure_ = 1.0f;
    wireframe_ = false;
    showGrid_ = true;
    autoRotate_ = true;
    yaw_ = kDefaultYaw;
    pitch_ = kDefaultPitch;
    distance_ = kDefaultDistance;
    targetX_ = 0.0f;
    targetY_ = 0.72f;
    targetZ_ = 0.0f;
    elapsedSeconds_ = 0.0f;
    fpsFrameCount_ = 0;
    fps_.store(0.0f);
    currentFrame_ = 0;

    if (!createInstanceLocked(error)) {
        destroyLocked();
        return false;
    }
    if (!pickDeviceLocked(error)) {
        destroyLocked();
        return false;
    }
    if (!createDeviceLocked(error)) {
        destroyLocked();
        return false;
    }
    if (!createDescriptorLayoutsLocked(error)) {
        destroyLocked();
        return false;
    }
    if (!createFrameResourcesLocked(error)) {
        destroyLocked();
        return false;
    }
    if (!createDefaultTextureLocked(error)) {
        destroyLocked();
        return false;
    }

    initialized_ = true;
    const auto now = std::chrono::steady_clock::now();
    lastFrameTime_ = now;
    fpsWindowStart_ = now;
    lastRecreateAttempt_ = now - std::chrono::seconds(1);
    LD_LOGI("Initialized on %s (%s)", gpuName_.c_str(), apiVersion_.c_str());
    return true;
}

void Renderer::shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    destroyLocked();
}

bool Renderer::createInstanceLocked(std::string& error) {
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Light Demen";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "SA Groups";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_0;

    const char* extensions[] = {
        VK_KHR_SURFACE_EXTENSION_NAME,
        VK_KHR_ANDROID_SURFACE_EXTENSION_NAME
    };

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = 2;
    createInfo.ppEnabledExtensionNames = extensions;

    VkResult res = vkCreateInstance(&createInfo, nullptr, &instance_);
    if (res != VK_SUCCESS) {
        instance_ = VK_NULL_HANDLE;
        error = "Vulkan instance could not be created (code " + std::to_string(static_cast<int>(res)) + ")";
        return false;
    }
    return true;
}

bool Renderer::pickDeviceLocked(std::string& error) {
    uint32_t deviceCount = 0;
    VkResult res = vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
    if (res != VK_SUCCESS || deviceCount == 0) {
        error = "No Vulkan-capable GPU found on this device";
        return false;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());

    physicalDevice_ = VK_NULL_HANDLE;
    for (VkPhysicalDevice candidate : devices) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(candidate, &props);
        if (props.apiVersion < VK_API_VERSION_1_0) continue;

        uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, nullptr);
        if (familyCount == 0) continue;
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(candidate, &familyCount, families.data());
        for (uint32_t i = 0; i < familyCount; ++i) {
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[i].queueCount > 0) {
                physicalDevice_ = candidate;
                queueFamily_ = i;
                deviceProps_ = props;
                break;
            }
        }
        if (physicalDevice_ != VK_NULL_HANDLE) break;
    }

    if (physicalDevice_ == VK_NULL_HANDLE) {
        error = "No Vulkan GPU with graphics support was found";
        return false;
    }

    vkGetPhysicalDeviceFeatures(physicalDevice_, &deviceFeatures_);
    gpuName_ = deviceProps_.deviceName;
    const uint32_t v = deviceProps_.apiVersion;
    apiVersion_ = "Vulkan " + std::to_string(VK_VERSION_MAJOR(v)) + "." +
                  std::to_string(VK_VERSION_MINOR(v)) + "." + std::to_string(VK_VERSION_PATCH(v));
    return true;
}

bool Renderer::createDeviceLocked(std::string& error) {
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = queueFamily_;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;

    VkPhysicalDeviceFeatures enabledFeatures{};
    enabledFeatures.fillModeNonSolid = deviceFeatures_.fillModeNonSolid;

    const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = 1;
    deviceInfo.ppEnabledExtensionNames = deviceExtensions;
    deviceInfo.pEnabledFeatures = &enabledFeatures;

    VkResult res = vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_);
    if (res != VK_SUCCESS) {
        device_ = VK_NULL_HANDLE;
        error = "Vulkan device could not be created (code " + std::to_string(static_cast<int>(res)) + ")";
        return false;
    }
    vkGetDeviceQueue(device_, queueFamily_, 0, &queue_);
    fillModeNonSolid_ = enabledFeatures.fillModeNonSolid == VK_TRUE;

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamily_;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    res = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
    if (res != VK_SUCCESS) {
        error = "Vulkan command pool could not be created";
        return false;
    }
    return true;
}

bool Renderer::createDescriptorLayoutsLocked(std::string& error) {
    {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = 1;
        info.pBindings = &binding;
        if (vkCreateDescriptorSetLayout(device_, &info, nullptr, &frameSetLayout_) != VK_SUCCESS) {
            error = "Frame descriptor layout failed";
            return false;
        }
    }
    {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.bindingCount = 1;
        info.pBindings = &binding;
        if (vkCreateDescriptorSetLayout(device_, &info, nullptr, &materialSetLayout_) != VK_SUCCESS) {
            error = "Material descriptor layout failed";
            return false;
        }
    }

    {
        VkDescriptorPoolSize sizes[] = {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8}
        };
        VkDescriptorPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        info.maxSets = 8;
        info.poolSizeCount = 1;
        info.pPoolSizes = sizes;
        if (vkCreateDescriptorPool(device_, &info, nullptr, &framePool_) != VK_SUCCESS) {
            error = "Frame descriptor pool failed";
            return false;
        }
    }
    {
        VkDescriptorPoolSize sizes[] = {
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMaxMaterialSets}
        };
        VkDescriptorPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        info.maxSets = kMaxMaterialSets;
        info.poolSizeCount = 1;
        info.pPoolSizes = sizes;
        if (vkCreateDescriptorPool(device_, &info, nullptr, &materialPool_) != VK_SUCCESS) {
            error = "Material descriptor pool failed";
            return false;
        }
    }

    // Background and grid use only the per-frame UBO.
    {
        VkDescriptorSetLayout setLayouts[] = {frameSetLayout_};
        VkPipelineLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        info.setLayoutCount = 1;
        info.pSetLayouts = setLayouts;
        if (vkCreatePipelineLayout(device_, &info, nullptr, &backgroundLayout_) != VK_SUCCESS) {
            error = "Background pipeline layout failed";
            return false;
        }
        if (vkCreatePipelineLayout(device_, &info, nullptr, &gridLayout_) != VK_SUCCESS) {
            error = "Grid pipeline layout failed";
            return false;
        }
    }

    // Mesh pipelines use the frame UBO, a material texture and material push constants.
    {
        VkDescriptorSetLayout setLayouts[] = {frameSetLayout_, materialSetLayout_};
        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(MaterialPush);
        VkPipelineLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        info.setLayoutCount = 2;
        info.pSetLayouts = setLayouts;
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &pushRange;
        if (vkCreatePipelineLayout(device_, &info, nullptr, &meshLayout_) != VK_SUCCESS) {
            error = "Mesh pipeline layout failed";
            return false;
        }
    }
    return true;
}

bool Renderer::createFrameResourcesLocked(std::string& error) {
    for (int i = 0; i < kMaxFrames; ++i) {
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        if (vkCreateFence(device_, &fenceInfo, nullptr, &frameFences_[i]) != VK_SUCCESS) {
            error = "Fence creation failed";
            return false;
        }

        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(device_, &semInfo, nullptr, &imageAvailable_[i]) != VK_SUCCESS) {
            error = "Semaphore creation failed";
            return false;
        }

        if (!createBuffer(sizeof(FrameUbo), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          uniformBuffers_[i], uniformMemory_[i])) {
            error = "Uniform buffer allocation failed";
            return false;
        }
        if (vkMapMemory(device_, uniformMemory_[i], 0, sizeof(FrameUbo), 0,
                        reinterpret_cast<void**>(&uniformMapped_[i])) != VK_SUCCESS) {
            error = "Uniform buffer mapping failed";
            return false;
        }
    }

    VkCommandBufferAllocateInfo cmdInfo{};
    cmdInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdInfo.commandPool = commandPool_;
    cmdInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdInfo.commandBufferCount = kMaxFrames;
    if (vkAllocateCommandBuffers(device_, &cmdInfo, commandBuffers_) != VK_SUCCESS) {
        error = "Command buffer allocation failed";
        return false;
    }

    VkDescriptorSetLayout layouts[kMaxFrames] = {frameSetLayout_, frameSetLayout_};
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = framePool_;
    allocInfo.descriptorSetCount = kMaxFrames;
    allocInfo.pSetLayouts = layouts;
    if (vkAllocateDescriptorSets(device_, &allocInfo, frameDescriptorSets_) != VK_SUCCESS) {
        error = "Frame descriptor set allocation failed";
        return false;
    }

    for (int i = 0; i < kMaxFrames; ++i) {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = uniformBuffers_[i];
        bufferInfo.offset = 0;
        bufferInfo.range = sizeof(FrameUbo);
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = frameDescriptorSets_[i];
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }
    return true;
}

uint32_t Renderer::findMemoryType(uint32_t typeBits, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) &&
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool Renderer::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                            VkBuffer& buffer, VkDeviceMemory& memory) const {
    buffer = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    if (size == 0 || device_ == VK_NULL_HANDLE) return false;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer) != VK_SUCCESS) {
        buffer = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(device_, buffer, &req);
    uint32_t typeIndex = findMemoryType(req.memoryTypeBits, props);
    if (typeIndex == UINT32_MAX) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = req.size;
    allocInfo.memoryTypeIndex = typeIndex;
    if (vkAllocateMemory(device_, &allocInfo, nullptr, &memory) != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindBufferMemory(device_, buffer, memory, 0) != VK_SUCCESS) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

VkCommandBuffer Renderer::beginSingleTimeCommands() const {
    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(device_, &allocInfo, &cmd) != VK_SUCCESS) return VK_NULL_HANDLE;

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &beginInfo);
    return cmd;
}

void Renderer::endSingleTimeCommands(VkCommandBuffer cmd) const {
    if (cmd == VK_NULL_HANDLE) return;
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    vkQueueSubmit(queue_, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue_);
    vkFreeCommandBuffers(device_, commandPool_, 1, &cmd);
}

bool Renderer::uploadBufferData(VkBuffer buffer, VkDeviceMemory memory, const void* data, VkDeviceSize size) {
    (void)buffer;
    (void)memory;
    (void)data;
    (void)size;
    return true;
}

bool Renderer::createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage,
                                       VkBuffer& buffer, VkDeviceMemory& memory) {
    buffer = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    if (size == 0 || !data) return false;

    if (!createBuffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                      buffer, memory)) {
        return false;
    }

    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    if (!createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, stagingMemory)) {
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }

    void* mapped = nullptr;
    if (vkMapMemory(device_, stagingMemory, 0, size, 0, &mapped) != VK_SUCCESS) {
        vkDestroyBuffer(device_, staging, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    std::memcpy(mapped, data, static_cast<size_t>(size));
    vkUnmapMemory(device_, stagingMemory);

    VkCommandBuffer cmd = beginSingleTimeCommands();
    if (cmd == VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, staging, nullptr);
        vkFreeMemory(device_, stagingMemory, nullptr);
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        buffer = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    VkBufferCopy copyRegion{};
    copyRegion.size = size;
    vkCmdCopyBuffer(cmd, staging, buffer, 1, &copyRegion);
    endSingleTimeCommands(cmd);

    vkDestroyBuffer(device_, staging, nullptr);
    vkFreeMemory(device_, stagingMemory, nullptr);
    return true;
}

void Renderer::destroyTexture(GpuTexture& tex) const {
    if (device_ == VK_NULL_HANDLE) return;
    if (tex.sampler != VK_NULL_HANDLE) vkDestroySampler(device_, tex.sampler, nullptr);
    if (tex.view != VK_NULL_HANDLE) vkDestroyImageView(device_, tex.view, nullptr);
    if (tex.image != VK_NULL_HANDLE) vkDestroyImage(device_, tex.image, nullptr);
    if (tex.memory != VK_NULL_HANDLE) vkFreeMemory(device_, tex.memory, nullptr);
    tex = GpuTexture{};
}

bool Renderer::createTexture(const TextureData& data, GpuTexture& out) {
    out = GpuTexture{};
    if (device_ == VK_NULL_HANDLE || data.width <= 0 || data.height <= 0) return false;
    const size_t expected = static_cast<size_t>(data.width) * static_cast<size_t>(data.height) * 4;
    if (data.pixels.size() < expected) return false;

    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;

    auto cleanup = [&]() {
        if (sampler != VK_NULL_HANDLE) vkDestroySampler(device_, sampler, nullptr);
        if (view != VK_NULL_HANDLE) vkDestroyImageView(device_, view, nullptr);
        if (image != VK_NULL_HANDLE) vkDestroyImage(device_, image, nullptr);
        if (memory != VK_NULL_HANDLE) vkFreeMemory(device_, memory, nullptr);
        if (staging != VK_NULL_HANDLE) vkDestroyBuffer(device_, staging, nullptr);
        if (stagingMemory != VK_NULL_HANDLE) vkFreeMemory(device_, stagingMemory, nullptr);
    };

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    imageInfo.extent = {static_cast<uint32_t>(data.width), static_cast<uint32_t>(data.height), 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(device_, &imageInfo, nullptr, &image) != VK_SUCCESS) {
        cleanup();
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device_, image, &req);
    const uint32_t typeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (typeIndex == UINT32_MAX) {
        cleanup();
        return false;
    }
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = req.size;
    allocInfo.memoryTypeIndex = typeIndex;
    if (vkAllocateMemory(device_, &allocInfo, nullptr, &memory) != VK_SUCCESS ||
        vkBindImageMemory(device_, image, memory, 0) != VK_SUCCESS) {
        cleanup();
        return false;
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(device_, &viewInfo, nullptr, &view) != VK_SUCCESS) {
        cleanup();
        return false;
    }

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxAnisotropy = 1.0f;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = 0.0f;
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    if (vkCreateSampler(device_, &samplerInfo, nullptr, &sampler) != VK_SUCCESS) {
        cleanup();
        return false;
    }

    if (!createBuffer(expected, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging, stagingMemory)) {
        cleanup();
        return false;
    }
    void* mapped = nullptr;
    if (vkMapMemory(device_, stagingMemory, 0, expected, 0, &mapped) != VK_SUCCESS) {
        cleanup();
        return false;
    }
    std::memcpy(mapped, data.pixels.data(), expected);
    vkUnmapMemory(device_, stagingMemory);

    VkCommandBuffer cmd = beginSingleTimeCommands();
    if (cmd == VK_NULL_HANDLE) {
        cleanup();
        return false;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {static_cast<uint32_t>(data.width), static_cast<uint32_t>(data.height), 1};
    vkCmdCopyBufferToImage(cmd, staging, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    endSingleTimeCommands(cmd);
    vkDestroyBuffer(device_, staging, nullptr);
    vkFreeMemory(device_, stagingMemory, nullptr);

    out.image = image;
    out.memory = memory;
    out.view = view;
    out.sampler = sampler;
    return true;
}

bool Renderer::createDefaultTextureLocked(std::string& error) {
    TextureData white;
    white.width = 1;
    white.height = 1;
    white.pixels = {255, 255, 255, 255};
    GpuTexture tex;
    if (!createTexture(white, tex)) {
        error = "Default texture creation failed";
        return false;
    }
    textures_.clear();
    textures_.push_back(tex);
    return true;
}

VkShaderModule Renderer::createShaderModule(const unsigned char* data, size_t size) const {
    if (!data || size == 0 || (size % 4) != 0) return VK_NULL_HANDLE;
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = size;
    info.pCode = reinterpret_cast<const uint32_t*>(data);
    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device_, &info, nullptr, &module) != VK_SUCCESS) return VK_NULL_HANDLE;
    return module;
}

bool Renderer::supportsFormat(VkFormat format, VkImageUsageFlags usage, VkSampleCountFlagBits samples) const {
    VkImageFormatProperties props{};
    const VkResult res = vkGetPhysicalDeviceImageFormatProperties(
        physicalDevice_, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0, &props);
    if (res != VK_SUCCESS) return false;
    return (props.sampleCounts & samples) == samples;
}

bool Renderer::pickDepthFormat(VkFormat& format) const {
    const VkFormat candidates[] = {
        VK_FORMAT_D32_SFLOAT,
        VK_FORMAT_D24_UNORM_S8_UINT,
        VK_FORMAT_D16_UNORM
    };
    for (VkFormat candidate : candidates) {
        if (supportsFormat(candidate, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_SAMPLE_COUNT_1_BIT)) {
            format = candidate;
            return true;
        }
    }
    return false;
}

bool Renderer::chooseSwapSurfaceFormat(VkFormat& format, VkColorSpaceKHR& colorSpace) const {
    uint32_t count = 0;
    VkResult res = vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &count, nullptr);
    if (res != VK_SUCCESS || count == 0) return false;
    std::vector<VkSurfaceFormatKHR> formats(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice_, surface_, &count, formats.data());

    if (formats.size() == 1 && formats[0].format == VK_FORMAT_UNDEFINED) {
        format = VK_FORMAT_R8G8B8A8_UNORM;
        colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        return true;
    }

    // Prefer RGBA8 UNORM + sRGB nonlinear, then BGRA8, then anything.
    auto findFormat = [&](VkFormat wanted, bool requireSrgb) -> bool {
        for (const auto& f : formats) {
            if (f.format != wanted) continue;
            if (!requireSrgb || f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                format = f.format;
                colorSpace = f.colorSpace;
                return true;
            }
        }
        return false;
    };
    if (findFormat(VK_FORMAT_R8G8B8A8_UNORM, true)) return true;
    if (findFormat(VK_FORMAT_R8G8B8A8_UNORM, false)) return true;
    if (findFormat(VK_FORMAT_B8G8R8A8_UNORM, true)) return true;
    if (findFormat(VK_FORMAT_B8G8R8A8_UNORM, false)) return true;
    if (findFormat(VK_FORMAT_R8G8B8A8_SRGB, false)) return true;
    if (findFormat(VK_FORMAT_B8G8R8A8_SRGB, false)) return true;

    for (const auto& f : formats) {
        if (f.format != VK_FORMAT_UNDEFINED) {
            format = f.format;
            colorSpace = f.colorSpace;
            return true;
        }
    }
    return false;
}

bool Renderer::createAttachmentImage(VkFormat format, VkImageUsageFlags usage, VkSampleCountFlagBits samples,
                                     VkImageAspectFlags aspect, VkImage& image, VkDeviceMemory& memory,
                                     VkImageView& view) const {
    image = VK_NULL_HANDLE;
    memory = VK_NULL_HANDLE;
    view = VK_NULL_HANDLE;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent = {swapExtent_.width, swapExtent_.height, 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = samples;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(device_, &imageInfo, nullptr, &image) != VK_SUCCESS) {
        image = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device_, image, &req);
    const uint32_t typeIndex = findMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (typeIndex == UINT32_MAX) {
        vkDestroyImage(device_, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = req.size;
    allocInfo.memoryTypeIndex = typeIndex;
    if (vkAllocateMemory(device_, &allocInfo, nullptr, &memory) != VK_SUCCESS) {
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device_, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }
    if (vkBindImageMemory(device_, image, memory, 0) != VK_SUCCESS) {
        vkFreeMemory(device_, memory, nullptr);
        memory = VK_NULL_HANDLE;
        vkDestroyImage(device_, image, nullptr);
        image = VK_NULL_HANDLE;
        return false;
    }

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = aspect;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(device_, &viewInfo, nullptr, &view) != VK_SUCCESS) {
        view = VK_NULL_HANDLE;
        vkDestroyImage(device_, image, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        image = VK_NULL_HANDLE;
        memory = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

void Renderer::destroySwapchainLocked() {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
    if (device_ != VK_NULL_HANDLE) {
        for (VkSemaphore sem : renderFinishedSemaphores_) {
            if (sem != VK_NULL_HANDLE) vkDestroySemaphore(device_, sem, nullptr);
        }
        renderFinishedSemaphores_.clear();
        imagesInFlight_.clear();

        for (VkFramebuffer fb : framebuffers_) {
            if (fb != VK_NULL_HANDLE) vkDestroyFramebuffer(device_, fb, nullptr);
        }
        framebuffers_.clear();

        for (VkImageView view : swapViews_) {
            if (view != VK_NULL_HANDLE) vkDestroyImageView(device_, view, nullptr);
        }
        swapViews_.clear();
        swapImages_.clear();

        if (msaaView_ != VK_NULL_HANDLE) { vkDestroyImageView(device_, msaaView_, nullptr); msaaView_ = VK_NULL_HANDLE; }
        if (msaaImage_ != VK_NULL_HANDLE) { vkDestroyImage(device_, msaaImage_, nullptr); msaaImage_ = VK_NULL_HANDLE; }
        if (msaaMemory_ != VK_NULL_HANDLE) { vkFreeMemory(device_, msaaMemory_, nullptr); msaaMemory_ = VK_NULL_HANDLE; }
        if (depthView_ != VK_NULL_HANDLE) { vkDestroyImageView(device_, depthView_, nullptr); depthView_ = VK_NULL_HANDLE; }
        if (depthImage_ != VK_NULL_HANDLE) { vkDestroyImage(device_, depthImage_, nullptr); depthImage_ = VK_NULL_HANDLE; }
        if (depthMemory_ != VK_NULL_HANDLE) { vkFreeMemory(device_, depthMemory_, nullptr); depthMemory_ = VK_NULL_HANDLE; }

        if (wirePipeline_ != VK_NULL_HANDLE) { vkDestroyPipeline(device_, wirePipeline_, nullptr); wirePipeline_ = VK_NULL_HANDLE; }
        if (meshPipeline_ != VK_NULL_HANDLE) { vkDestroyPipeline(device_, meshPipeline_, nullptr); meshPipeline_ = VK_NULL_HANDLE; }
        if (gridPipeline_ != VK_NULL_HANDLE) { vkDestroyPipeline(device_, gridPipeline_, nullptr); gridPipeline_ = VK_NULL_HANDLE; }
        if (backgroundPipeline_ != VK_NULL_HANDLE) { vkDestroyPipeline(device_, backgroundPipeline_, nullptr); backgroundPipeline_ = VK_NULL_HANDLE; }
        if (renderPass_ != VK_NULL_HANDLE) { vkDestroyRenderPass(device_, renderPass_, nullptr); renderPass_ = VK_NULL_HANDLE; }
        if (swapchain_ != VK_NULL_HANDLE) { vkDestroySwapchainKHR(device_, swapchain_, nullptr); swapchain_ = VK_NULL_HANDLE; }
    }
    swapchainReady_ = false;
    captureSupported_ = false;
    swapExtent_ = {0, 0};
}

void Renderer::destroySurfaceLocked() {
    if (surface_ != VK_NULL_HANDLE && instance_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    surface_ = VK_NULL_HANDLE;
}

void Renderer::destroyLocked() {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
    destroySwapchainLocked();
    destroySurfaceLocked();

    if (device_ != VK_NULL_HANDLE) {
        if (vertexBuffer_ != VK_NULL_HANDLE) { vkDestroyBuffer(device_, vertexBuffer_, nullptr); vertexBuffer_ = VK_NULL_HANDLE; }
        if (vertexMemory_ != VK_NULL_HANDLE) { vkFreeMemory(device_, vertexMemory_, nullptr); vertexMemory_ = VK_NULL_HANDLE; }
        if (indexBuffer_ != VK_NULL_HANDLE) { vkDestroyBuffer(device_, indexBuffer_, nullptr); indexBuffer_ = VK_NULL_HANDLE; }
        if (indexMemory_ != VK_NULL_HANDLE) { vkFreeMemory(device_, indexMemory_, nullptr); indexMemory_ = VK_NULL_HANDLE; }

        for (GpuTexture& tex : textures_) destroyTexture(tex);
        textures_.clear();

        if (materialPool_ != VK_NULL_HANDLE) { vkDestroyDescriptorPool(device_, materialPool_, nullptr); materialPool_ = VK_NULL_HANDLE; }
        if (framePool_ != VK_NULL_HANDLE) { vkDestroyDescriptorPool(device_, framePool_, nullptr); framePool_ = VK_NULL_HANDLE; }

        if (meshLayout_ != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device_, meshLayout_, nullptr); meshLayout_ = VK_NULL_HANDLE; }
        if (gridLayout_ != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device_, gridLayout_, nullptr); gridLayout_ = VK_NULL_HANDLE; }
        if (backgroundLayout_ != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device_, backgroundLayout_, nullptr); backgroundLayout_ = VK_NULL_HANDLE; }
        if (materialSetLayout_ != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(device_, materialSetLayout_, nullptr); materialSetLayout_ = VK_NULL_HANDLE; }
        if (frameSetLayout_ != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(device_, frameSetLayout_, nullptr); frameSetLayout_ = VK_NULL_HANDLE; }

        for (int i = 0; i < kMaxFrames; ++i) {
            if (frameFences_[i] != VK_NULL_HANDLE) { vkDestroyFence(device_, frameFences_[i], nullptr); frameFences_[i] = VK_NULL_HANDLE; }
            if (imageAvailable_[i] != VK_NULL_HANDLE) { vkDestroySemaphore(device_, imageAvailable_[i], nullptr); imageAvailable_[i] = VK_NULL_HANDLE; }
            if (uniformBuffers_[i] != VK_NULL_HANDLE) { vkDestroyBuffer(device_, uniformBuffers_[i], nullptr); uniformBuffers_[i] = VK_NULL_HANDLE; }
            if (uniformMemory_[i] != VK_NULL_HANDLE) { vkFreeMemory(device_, uniformMemory_[i], nullptr); uniformMemory_[i] = VK_NULL_HANDLE; }
            uniformMapped_[i] = nullptr;
            commandBuffers_[i] = VK_NULL_HANDLE;
            frameDescriptorSets_[i] = VK_NULL_HANDLE;
        }
        if (commandPool_ != VK_NULL_HANDLE) { vkDestroyCommandPool(device_, commandPool_, nullptr); commandPool_ = VK_NULL_HANDLE; }

        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }

    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }

    physicalDevice_ = VK_NULL_HANDLE;
    queue_ = VK_NULL_HANDLE;
    queueFamily_ = 0;
    fillModeNonSolid_ = false;
    window_ = nullptr;
    submeshes_.clear();
    materials_.clear();
    totalIndexCount_ = 0;
    swapchainReady_ = false;
    captureSupported_ = false;
    initialized_ = false;
}

bool Renderer::createSwapchainLocked(std::string& error) {
    if (device_ == VK_NULL_HANDLE || surface_ == VK_NULL_HANDLE) {
        error = "Vulkan surface is not ready";
        return false;
    }

    VkSurfaceCapabilitiesKHR caps{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice_, surface_, &caps) != VK_SUCCESS) {
        error = "Could not query display surface";
        return false;
    }

    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkColorSpaceKHR colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    if (!chooseSwapSurfaceFormat(format, colorSpace)) {
        error = "Display does not expose a Vulkan swapchain format";
        return false;
    }

    uint32_t modeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_, &modeCount, nullptr);
    if (modeCount == 0) {
        error = "Display has no Vulkan present modes";
        return false;
    }
    std::vector<VkPresentModeKHR> modes(modeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice_, surface_, &modeCount, modes.data());
    VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;
    bool hasFifo = false;
    for (VkPresentModeKHR m : modes) {
        if (m == VK_PRESENT_MODE_FIFO_KHR) { hasFifo = true; break; }
    }
    if (!hasFifo) presentMode = modes[0];

    uint32_t imageCount = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) imageCount = caps.maxImageCount;

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu) {
        const int w = ANativeWindow_getWidth(window_);
        const int h = ANativeWindow_getHeight(window_);
        extent.width = static_cast<uint32_t>(std::max(w, 1));
        extent.height = static_cast<uint32_t>(std::max(h, 1));
        extent.width = std::max(caps.minImageExtent.width, std::min(caps.maxImageExtent.width, extent.width));
        extent.height = std::max(caps.minImageExtent.height, std::min(caps.maxImageExtent.height, extent.height));
    }
    if (extent.width == 0 || extent.height == 0) {
        error = "Display surface has zero size";
        return false;
    }

    VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const bool canCapture = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (canCapture) usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    VkCompositeAlphaFlagBitsKHR composite = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if (!(caps.supportedCompositeAlpha & composite)) {
        const VkCompositeAlphaFlagBitsKHR options[] = {
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
        };
        bool found = false;
        for (auto opt : options) {
            if (caps.supportedCompositeAlpha & opt) { composite = opt; found = true; break; }
        }
        if (!found) {
            error = "No supported composite alpha mode";
            return false;
        }
    }

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface_;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = format;
    createInfo.imageColorSpace = colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = usage;
    createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.queueFamilyIndexCount = 0;
    createInfo.pQueueFamilyIndices = nullptr;
    createInfo.preTransform = caps.currentTransform;
    createInfo.compositeAlpha = composite;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;
    createInfo.oldSwapchain = VK_NULL_HANDLE;

    VkSwapchainKHR newSwapchain = VK_NULL_HANDLE;
    VkResult res = vkCreateSwapchainKHR(device_, &createInfo, nullptr, &newSwapchain);
    if (res != VK_SUCCESS) {
        error = "Swapchain creation failed (code " + std::to_string(static_cast<int>(res)) + ")";
        return false;
    }
    swapchain_ = newSwapchain;
    swapFormat_ = format;
    swapColorSpace_ = colorSpace;
    swapExtent_ = extent;
    captureSupported_ = canCapture;

    uint32_t actualCount = 0;
    vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, nullptr);
    swapImages_.resize(actualCount);
    if (vkGetSwapchainImagesKHR(device_, swapchain_, &actualCount, swapImages_.data()) != VK_SUCCESS ||
        actualCount == 0) {
        error = "Could not read swapchain images";
        destroySwapchainLocked();
        return false;
    }

    swapViews_.resize(swapImages_.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < swapImages_.size(); ++i) {
        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = swapImages_[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = swapFormat_;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(device_, &viewInfo, nullptr, &swapViews_[i]) != VK_SUCCESS) {
            error = "Swapchain image view creation failed";
            destroySwapchainLocked();
            return false;
        }
    }

    if (!pickDepthFormat(depthFormat_)) {
        error = "No supported depth format for Vulkan rendering";
        destroySwapchainLocked();
        return false;
    }

    sampleCount_ = VK_SAMPLE_COUNT_1_BIT;
    const bool colorMsaa = supportsFormat(swapFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            VK_SAMPLE_COUNT_4_BIT);
    const bool depthMsaa = supportsFormat(depthFormat_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
            VK_SAMPLE_COUNT_4_BIT);
    if (colorMsaa && depthMsaa &&
        (deviceProps_.limits.framebufferColorSampleCounts & VK_SAMPLE_COUNT_4_BIT) &&
        (deviceProps_.limits.framebufferDepthSampleCounts & VK_SAMPLE_COUNT_4_BIT)) {
        sampleCount_ = VK_SAMPLE_COUNT_4_BIT;
    }

    if (!createRenderPassLocked(error)) {
        destroySwapchainLocked();
        return false;
    }
    if (!createPipelinesLocked(error)) {
        destroySwapchainLocked();
        return false;
    }
    if (!createAttachmentsLocked(error)) {
        destroySwapchainLocked();
        return false;
    }

    renderFinishedSemaphores_.assign(swapImages_.size(), VK_NULL_HANDLE);
    imagesInFlight_.assign(swapImages_.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < swapImages_.size(); ++i) {
        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(device_, &semInfo, nullptr, &renderFinishedSemaphores_[i]) != VK_SUCCESS) {
            error = "Render semaphore creation failed";
            destroySwapchainLocked();
            return false;
        }
    }

    swapchainReady_ = true;
    lastError_.clear();
    LD_LOGI("Swapchain ready: %ux%u, format=%d, samples=%d, images=%zu, capture=%d",
            swapExtent_.width, swapExtent_.height, static_cast<int>(swapFormat_),
            static_cast<int>(sampleCount_), swapImages_.size(), canCapture ? 1 : 0);
    return true;
}

bool Renderer::recreateSwapchainLocked() {
    destroySwapchainLocked();
    std::string error;
    lastRecreateAttempt_ = std::chrono::steady_clock::now();
    if (!createSwapchainLocked(error)) {
        lastError_ = sanitizeError(error);
        LD_LOGW("Swapchain recreate failed: %s", lastError_.c_str());
        return false;
    }
    return true;
}

bool Renderer::createRenderPassLocked(std::string& error) {
    const bool multisampled = sampleCount_ != VK_SAMPLE_COUNT_1_BIT;

    VkAttachmentDescription attachments[3]{};
    uint32_t attachmentCount = 0;

    if (multisampled) {
        // 0: multisampled color, 1: swapchain resolve target, 2: multisampled depth.
        attachments[0].format = swapFormat_;
        attachments[0].samples = sampleCount_;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        attachments[1].format = swapFormat_;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        attachments[2].format = depthFormat_;
        attachments[2].samples = sampleCount_;
        attachments[2].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[2].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[2].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachmentCount = 3;
    } else {
        // 0: swapchain color, 1: depth.
        attachments[0].format = swapFormat_;
        attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[0].finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        attachments[1].format = depthFormat_;
        attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
        attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachmentCount = 2;
    }

    VkAttachmentReference colorRef{};
    colorRef.attachment = 0;
    colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference resolveRef{};
    resolveRef.attachment = 1;
    resolveRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depthRef{};
    depthRef.attachment = multisampled ? 2 : 1;
    depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pResolveAttachments = multisampled ? &resolveRef : nullptr;
    subpass.pDepthStencilAttachment = &depthRef;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                               VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = attachmentCount;
    renderPassInfo.pAttachments = attachments;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies = &dependency;

    if (vkCreateRenderPass(device_, &renderPassInfo, nullptr, &renderPass_) != VK_SUCCESS) {
        renderPass_ = VK_NULL_HANDLE;
        error = "Vulkan render pass creation failed";
        return false;
    }
    return true;
}

VkPipeline Renderer::createGraphicsPipelineLocked(VkPipelineLayout layout,
                                                  VkPipelineShaderStageCreateInfo* stages,
                                                  uint32_t stageCount,
                                                  bool vertexInput,
                                                  bool linePolygon,
                                                  bool depthTest,
                                                  bool depthWrite,
                                                  bool premultipliedBlend) {
    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(Vertex);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkVertexInputAttributeDescription attributes[4]{};
    attributes[0].location = 0;
    attributes[0].binding = 0;
    attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributes[0].offset = offsetof(Vertex, pos);
    attributes[1].location = 1;
    attributes[1].binding = 0;
    attributes[1].format = VK_FORMAT_R32G32B32_SFLOAT;
    attributes[1].offset = offsetof(Vertex, normal);
    attributes[2].location = 2;
    attributes[2].binding = 0;
    attributes[2].format = VK_FORMAT_R32G32_SFLOAT;
    attributes[2].offset = offsetof(Vertex, uv);
    attributes[3].location = 3;
    attributes[3].binding = 0;
    attributes[3].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attributes[3].offset = offsetof(Vertex, color);

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    if (vertexInput) {
        vertexInputInfo.vertexBindingDescriptionCount = 1;
        vertexInputInfo.pVertexBindingDescriptions = &binding;
        vertexInputInfo.vertexAttributeDescriptionCount = 4;
        vertexInputInfo.pVertexAttributeDescriptions = attributes;
    }

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = linePolygon ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = VK_CULL_MODE_NONE;
    rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterizer.depthBiasEnable = VK_FALSE;
    rasterizer.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = sampleCount_;
    multisampling.sampleShadingEnable = VK_FALSE;

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = depthTest ? VK_TRUE : VK_FALSE;
    depthStencil.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.stencilTestEnable = VK_FALSE;

    VkPipelineColorBlendAttachmentState blendAttachment{};
    blendAttachment.blendEnable = premultipliedBlend ? VK_TRUE : VK_FALSE;
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    blendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                     VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = 1;
    colorBlending.pAttachments = &blendAttachment;

    VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 2;
    dynamicState.pDynamicStates = dynamicStates;

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = stageCount;
    pipelineInfo.pStages = stages;
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = layout;
    pipelineInfo.renderPass = renderPass_;
    pipelineInfo.subpass = 0;
    pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
    pipelineInfo.basePipelineIndex = -1;

    VkPipeline pipeline = VK_NULL_HANDLE;
    VkResult res = vkCreateGraphicsPipelines(device_, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline);
    if (res != VK_SUCCESS) {
        LD_LOGE("vkCreateGraphicsPipelines failed (code %d)", static_cast<int>(res));
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

bool Renderer::createPipelinesLocked(std::string& error) {
    VkShaderModule fullscreenVert = createShaderModule(fullscreen_vert_spv, fullscreen_vert_spv_len);
    VkShaderModule backgroundFrag = createShaderModule(background_frag_spv, background_frag_spv_len);
    VkShaderModule gridFrag = createShaderModule(grid_frag_spv, grid_frag_spv_len);
    VkShaderModule meshVert = createShaderModule(mesh_vert_spv, mesh_vert_spv_len);
    VkShaderModule meshFrag = createShaderModule(mesh_frag_spv, mesh_frag_spv_len);

    auto cleanupModules = [&]() {
        if (fullscreenVert != VK_NULL_HANDLE) vkDestroyShaderModule(device_, fullscreenVert, nullptr);
        if (backgroundFrag != VK_NULL_HANDLE) vkDestroyShaderModule(device_, backgroundFrag, nullptr);
        if (gridFrag != VK_NULL_HANDLE) vkDestroyShaderModule(device_, gridFrag, nullptr);
        if (meshVert != VK_NULL_HANDLE) vkDestroyShaderModule(device_, meshVert, nullptr);
        if (meshFrag != VK_NULL_HANDLE) vkDestroyShaderModule(device_, meshFrag, nullptr);
    };

    if (fullscreenVert == VK_NULL_HANDLE || backgroundFrag == VK_NULL_HANDLE ||
        gridFrag == VK_NULL_HANDLE || meshVert == VK_NULL_HANDLE || meshFrag == VK_NULL_HANDLE) {
        cleanupModules();
        error = "Shader module creation failed";
        return false;
    }

    auto makeStage = [](VkShaderStageFlagBits stage, VkShaderModule module) {
        VkPipelineShaderStageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage = stage;
        info.module = module;
        info.pName = "main";
        return info;
    };

    {
        VkPipelineShaderStageCreateInfo stages[] = {
            makeStage(VK_SHADER_STAGE_VERTEX_BIT, fullscreenVert),
            makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, backgroundFrag)
        };
        backgroundPipeline_ = createGraphicsPipelineLocked(
            backgroundLayout_, stages, 2, false, false, false, false, false);
    }
    {
        VkPipelineShaderStageCreateInfo stages[] = {
            makeStage(VK_SHADER_STAGE_VERTEX_BIT, fullscreenVert),
            makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, gridFrag)
        };
        gridPipeline_ = createGraphicsPipelineLocked(
            gridLayout_, stages, 2, false, false, false, false, true);
    }
    {
        VkPipelineShaderStageCreateInfo stages[] = {
            makeStage(VK_SHADER_STAGE_VERTEX_BIT, meshVert),
            makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, meshFrag)
        };
        meshPipeline_ = createGraphicsPipelineLocked(
            meshLayout_, stages, 2, true, false, true, true, false);
    }
    if (fillModeNonSolid_) {
        VkPipelineShaderStageCreateInfo stages[] = {
            makeStage(VK_SHADER_STAGE_VERTEX_BIT, meshVert),
            makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, meshFrag)
        };
        wirePipeline_ = createGraphicsPipelineLocked(
            meshLayout_, stages, 2, true, true, true, false, false);
        if (wirePipeline_ == VK_NULL_HANDLE) {
            LD_LOGW("Wireframe pipeline unavailable; continuing without wireframe overlay");
        }
    }

    cleanupModules();

    if (backgroundPipeline_ == VK_NULL_HANDLE || gridPipeline_ == VK_NULL_HANDLE ||
        meshPipeline_ == VK_NULL_HANDLE) {
        error = "Vulkan graphics pipeline creation failed";
        return false;
    }
    return true;
}

bool Renderer::createAttachmentsLocked(std::string& error) {
    const bool multisampled = sampleCount_ != VK_SAMPLE_COUNT_1_BIT;
    if (multisampled) {
        if (!createAttachmentImage(swapFormat_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                                   sampleCount_, VK_IMAGE_ASPECT_COLOR_BIT,
                                   msaaImage_, msaaMemory_, msaaView_)) {
            error = "MSAA color attachment creation failed";
            return false;
        }
    }
    if (!createAttachmentImage(depthFormat_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                               sampleCount_, VK_IMAGE_ASPECT_DEPTH_BIT,
                               depthImage_, depthMemory_, depthView_)) {
        error = "Depth attachment creation failed";
        return false;
    }

    framebuffers_.assign(swapViews_.size(), VK_NULL_HANDLE);
    for (size_t i = 0; i < swapViews_.size(); ++i) {
        VkImageView attachments[3]{};
        uint32_t count = 0;
        if (multisampled) {
            attachments[count++] = msaaView_;
            attachments[count++] = swapViews_[i];
            attachments[count++] = depthView_;
        } else {
            attachments[count++] = swapViews_[i];
            attachments[count++] = depthView_;
        }
        VkFramebufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        info.renderPass = renderPass_;
        info.attachmentCount = count;
        info.pAttachments = attachments;
        info.width = swapExtent_.width;
        info.height = swapExtent_.height;
        info.layers = 1;
        if (vkCreateFramebuffer(device_, &info, nullptr, &framebuffers_[i]) != VK_SUCCESS) {
            error = "Framebuffer creation failed";
            return false;
        }
    }
    return true;
}

void Renderer::updateFrameUbo(int frame, float dt) {
    elapsedSeconds_ += dt;

    const Vec3 target{targetX_, targetY_, targetZ_};
    const float cp = std::cos(pitch_);
    const float sp = std::sin(pitch_);
    const float cy = std::cos(yaw_);
    const float sy = std::sin(yaw_);
    const Vec3 eye = target + Vec3{cp * sy, sp, cp * cy} * distance_;

    float view[16];
    mat4LookAt(eye, target, Vec3{0.0f, 1.0f, 0.0f}, view);

    const float aspect = static_cast<float>(swapExtent_.width) / static_cast<float>(std::max(swapExtent_.height, 1u));
    // Keep the model framed on portrait screens: the default vertical FOV is
    // narrow horizontally, so pull the camera back until the model fits.
    if (autoFit_) {
        const float halfTan = std::tan(0.66f * 0.5f);
        const float fitAspect = clampf(aspect, 0.2f, 1.0f);
        distance_ = clampf(1.45f / (halfTan * fitAspect), 2.2f, 11.0f);
    }
    float projection[16];
    mat4Perspective(0.66f, aspect, 0.05f, 120.0f, projection);

    float viewProj[16];
    mat4Multiply(projection, view, viewProj);
    float invViewProj[16];
    if (!mat4Inverse(viewProj, invViewProj)) {
        mat4Identity(invViewProj);
    }

    FrameUbo ubo{};
    std::memcpy(ubo.viewProj, viewProj, sizeof(viewProj));
    std::memcpy(ubo.invViewProj, invViewProj, sizeof(invViewProj));
    std::memcpy(ubo.view, view, sizeof(view));
    ubo.cameraPos[0] = eye.x; ubo.cameraPos[1] = eye.y; ubo.cameraPos[2] = eye.z;
    ubo.cameraPos[3] = elapsedSeconds_;
    // Direction from the model towards each studio light.
    ubo.keyLightDir[0] = 0.45f; ubo.keyLightDir[1] = 0.80f; ubo.keyLightDir[2] = 0.55f;
    ubo.keyLightDir[3] = static_cast<float>(mode_);
    ubo.fillLightDir[0] = -0.70f; ubo.fillLightDir[1] = 0.25f; ubo.fillLightDir[2] = 0.45f;
    ubo.fillLightDir[3] = exposure_;
    ubo.rimLightDir[0] = -0.25f; ubo.rimLightDir[1] = 0.40f; ubo.rimLightDir[2] = -0.85f;
    ubo.rimLightDir[3] = 1.0f;
    ubo.params[0] = static_cast<float>(solidStyle_);
    ubo.params[1] = static_cast<float>(renderPreset_);
    ubo.params[2] = wireframe_ ? 1.0f : 0.0f;
    ubo.params[3] = aspect;
    ubo.extra[0] = showGrid_ ? 1.0f : 0.0f;
    ubo.extra[1] = 1.0f;
    ubo.extra[2] = 0.0f;
    ubo.extra[3] = 0.0f;

    if (uniformMapped_[frame]) {
        std::memcpy(uniformMapped_[frame], &ubo, sizeof(FrameUbo));
    }
}

std::string Renderer::currentMaterialColor(int index) const {
    (void)index;
    return {};
}

bool Renderer::recordCommandBuffer(int frame, uint32_t imageIndex, VkBuffer screenshotBuffer, bool doCapture) {
    VkCommandBuffer cmd = commandBuffers_[frame];
    if (cmd == VK_NULL_HANDLE) return false;

    if (vkResetCommandBuffer(cmd, 0) != VK_SUCCESS) return false;
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) return false;

    VkClearValue clearColor{};
    clearColor.color.float32[0] = 0.010f;
    clearColor.color.float32[1] = 0.013f;
    clearColor.color.float32[2] = 0.020f;
    clearColor.color.float32[3] = 1.0f;
    VkClearValue clearDepth{};
    clearDepth.depthStencil.depth = 1.0f;
    clearDepth.depthStencil.stencil = 0;

    VkClearValue clearValues[3]{};
    const bool multisampled = sampleCount_ != VK_SAMPLE_COUNT_1_BIT;
    uint32_t clearCount = 2;
    if (multisampled) {
        clearValues[0] = clearColor;
        clearValues[1] = clearColor;
        clearValues[2] = clearDepth;
        clearCount = 3;
    } else {
        clearValues[0] = clearColor;
        clearValues[1] = clearDepth;
    }

    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = renderPass_;
    renderPassInfo.framebuffer = framebuffers_[imageIndex];
    renderPassInfo.renderArea.offset = {0, 0};
    renderPassInfo.renderArea.extent = swapExtent_;
    renderPassInfo.clearValueCount = clearCount;
    renderPassInfo.pClearValues = clearValues;
    vkCmdBeginRenderPass(cmd, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(swapExtent_.width);
    viewport.height = static_cast<float>(swapExtent_.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{{0, 0}, swapExtent_};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // 1. Studio background gradient.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, backgroundPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, backgroundLayout_, 0, 1,
                            &frameDescriptorSets_[frame], 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    // 2. Procedural ground grid + contact shadow.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, gridPipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, gridLayout_, 0, 1,
                            &frameDescriptorSets_[frame], 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    // 3. Model (opaque PBR + optional wireframe overlay).
    const bool hasModel = totalIndexCount_ > 0 && vertexBuffer_ != VK_NULL_HANDLE &&
                          indexBuffer_ != VK_NULL_HANDLE && meshPipeline_ != VK_NULL_HANDLE;
    if (hasModel) {
        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertexBuffer_, &offset);
        vkCmdBindIndexBuffer(cmd, indexBuffer_, 0, VK_INDEX_TYPE_UINT32);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 1,
                                &frameDescriptorSets_[frame], 0, nullptr);

        // Filled surface pass.
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPipeline_);
        for (const SubmeshData& sm : submeshes_) {
            if (sm.materialIndex >= materials_.size()) continue;
            const GpuMaterial& mat = materials_[sm.materialIndex];
            if (mat.set == VK_NULL_HANDLE) continue;

            MaterialPush pc{};
            bool useOverride = false;
            float overrideColor[3] = {1.0f, 1.0f, 1.0f};
            switch (materialOverride_) {
                case 1: overrideColor[0] = 0.82f; overrideColor[1] = 0.82f; overrideColor[2] = 0.86f; useOverride = true; break;
                case 2: overrideColor[0] = 1.00f; overrideColor[1] = 0.46f; overrideColor[2] = 0.10f; useOverride = true; break;
                case 3: overrideColor[0] = 0.04f; overrideColor[1] = 0.55f; overrideColor[2] = 0.62f; useOverride = true; break;
                case 4: overrideColor[0] = 0.72f; overrideColor[1] = 0.04f; overrideColor[2] = 0.10f; useOverride = true; break;
                case 5: overrideColor[0] = 0.015f; overrideColor[1] = 0.018f; overrideColor[2] = 0.025f; useOverride = true; break;
                default: break;
            }

            if (useOverride) {
                pc.baseColor[0] = overrideColor[0];
                pc.baseColor[1] = overrideColor[1];
                pc.baseColor[2] = overrideColor[2];
                pc.baseColor[3] = 1.0f;
                pc.pbr[2] = 0.0f; // texture ignored while previewing an override swatch
            } else {
                pc.baseColor[0] = mat.data.baseColor[0];
                pc.baseColor[1] = mat.data.baseColor[1];
                pc.baseColor[2] = mat.data.baseColor[2];
                pc.baseColor[3] = 1.0f;
                pc.pbr[2] = mat.data.textureIndex > 0 ? 1.0f : 0.0f;
            }
            pc.pbr[0] = mat.data.roughness;
            pc.pbr[1] = mat.data.metallic;
            pc.pbr[3] = 0.0f;
            pc.emissive[0] = mat.data.emissive[0];
            pc.emissive[1] = mat.data.emissive[1];
            pc.emissive[2] = mat.data.emissive[2];
            pc.emissive[3] = 0.0f;

            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 1, 1,
                                    &mat.set, 0, nullptr);
            vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MaterialPush), &pc);
            vkCmdDrawIndexed(cmd, sm.indexCount, 1, sm.firstIndex, 0, 0);
        }

        // Optional wireframe overlay.
        if (wireframe_ && wirePipeline_ != VK_NULL_HANDLE) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, wirePipeline_);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 0, 1,
                                    &frameDescriptorSets_[frame], 0, nullptr);
            for (const SubmeshData& sm : submeshes_) {
                if (sm.materialIndex >= materials_.size()) continue;
                const GpuMaterial& mat = materials_[sm.materialIndex];
                if (mat.set == VK_NULL_HANDLE) continue;
                MaterialPush pc{};
                pc.pbr[0] = 1.0f;
                pc.pbr[1] = 0.0f;
                pc.pbr[2] = 0.0f;
                pc.pbr[3] = 1.0f; // wire mode flag
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout_, 1, 1,
                                        &mat.set, 0, nullptr);
                vkCmdPushConstants(cmd, meshLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MaterialPush), &pc);
                vkCmdDrawIndexed(cmd, sm.indexCount, 1, sm.firstIndex, 0, 0);
            }
        }
    }

    vkCmdEndRenderPass(cmd);

    // 4. Optional screenshot copy, recorded before present.
    if (doCapture && screenshotBuffer != VK_NULL_HANDLE) {
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = swapImages_[imageIndex];
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        barrier.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {swapExtent_.width, swapExtent_.height, 1};
        vkCmdCopyImageToBuffer(cmd, swapImages_[imageIndex], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               screenshotBuffer, 1, &region);

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = 0;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    return vkEndCommandBuffer(cmd) == VK_SUCCESS;
}

void Renderer::captureScreenshot(const std::string& path, VkBuffer buffer, VkDeviceMemory memory) {
    void* mapped = nullptr;
    if (vkMapMemory(device_, memory, 0, VK_WHOLE_SIZE, 0, &mapped) != VK_SUCCESS || !mapped) {
        LD_LOGW("Screenshot: could not map readback buffer");
        return;
    }
    const int w = static_cast<int>(swapExtent_.width);
    const int h = static_cast<int>(swapExtent_.height);
    const size_t count = static_cast<size_t>(w) * static_cast<size_t>(h) * 4;
    std::vector<uint8_t> pixels(count);
    std::memcpy(pixels.data(), mapped, count);
    vkUnmapMemory(device_, memory);

    const bool bgra = swapFormat_ == VK_FORMAT_B8G8R8A8_UNORM || swapFormat_ == VK_FORMAT_B8G8R8A8_SRGB;
    if (bgra) {
        for (size_t i = 0; i + 2 < count; i += 4) std::swap(pixels[i], pixels[i + 2]);
    }
    const int ok = stbi_write_png(path.c_str(), w, h, 4, pixels.data(), w * 4);
    if (ok) LD_LOGI("Screenshot saved (%dx%d)", w, h);
    else LD_LOGW("Screenshot PNG could not be written");
}

bool Renderer::attachWindow(ANativeWindow* window, std::string& error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || instance_ == VK_NULL_HANDLE) {
        error = "Vulkan engine is not initialized";
        return false;
    }
    if (!window) {
        error = "No display surface";
        return false;
    }

    if (window_ == window && swapchainReady_) return true;

    // Tear down any previous surface / swapchain first.
    destroySwapchainLocked();
    destroySurfaceLocked();
    window_ = window;

    VkAndroidSurfaceCreateInfoKHR surfaceInfo{};
    surfaceInfo.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    surfaceInfo.window = window;
    VkResult res = vkCreateAndroidSurfaceKHR(instance_, &surfaceInfo, nullptr, &surface_);
    if (res != VK_SUCCESS) {
        surface_ = VK_NULL_HANDLE;
        window_ = nullptr;
        error = "Android Vulkan surface could not be created (code " + std::to_string(static_cast<int>(res)) + ")";
        return false;
    }

    if (!createSwapchainLocked(error)) {
        destroySurfaceLocked();
        window_ = nullptr;
        return false;
    }
    lastRecreateAttempt_ = std::chrono::steady_clock::now();
    return true;
}

void Renderer::detachWindow() {
    std::lock_guard<std::mutex> lock(mutex_);
    destroySwapchainLocked();
    destroySurfaceLocked();
    window_ = nullptr;
}

std::string Renderer::uploadModel(ModelData&& data) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || device_ == VK_NULL_HANDLE) {
        return "ERR|Renderer is not initialized yet";
    }
    if (data.vertices.empty() || data.indices.empty() || data.submeshes.empty()) {
        return "ERR|Model has no drawable geometry";
    }

    // Cap material count to the descriptor pool budget.
    if (data.materials.size() > static_cast<size_t>(kMaxMaterialSets)) {
        data.materials.resize(static_cast<size_t>(kMaxMaterialSets));
    }
    for (SubmeshData& sm : data.submeshes) {
        if (sm.materialIndex >= data.materials.size()) sm.materialIndex = 0;
    }
    if (data.materials.empty()) data.materials.push_back(MaterialData{});

    // ---- Geometry upload (new resources first; old model stays live on failure).
    VkBuffer newVertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory newVertexMemory = VK_NULL_HANDLE;
    VkBuffer newIndexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory newIndexMemory = VK_NULL_HANDLE;

    auto cleanupNewGeometry = [&]() {
        if (newVertexBuffer != VK_NULL_HANDLE) vkDestroyBuffer(device_, newVertexBuffer, nullptr);
        if (newVertexMemory != VK_NULL_HANDLE) vkFreeMemory(device_, newVertexMemory, nullptr);
        if (newIndexBuffer != VK_NULL_HANDLE) vkDestroyBuffer(device_, newIndexBuffer, nullptr);
        if (newIndexMemory != VK_NULL_HANDLE) vkFreeMemory(device_, newIndexMemory, nullptr);
    };

    const VkDeviceSize vbSize = static_cast<VkDeviceSize>(data.vertices.size()) * sizeof(Vertex);
    const VkDeviceSize ibSize = static_cast<VkDeviceSize>(data.indices.size()) * sizeof(uint32_t);
    if (!createDeviceLocalBuffer(data.vertices.data(), vbSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                 newVertexBuffer, newVertexMemory) ||
        !createDeviceLocalBuffer(data.indices.data(), ibSize, VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                 newIndexBuffer, newIndexMemory)) {
        cleanupNewGeometry();
        return "ERR|GPU memory allocation failed for this model";
    }

    // ---- Textures.
    std::vector<GpuTexture> newTextures;
    newTextures.reserve(1 + data.textures.size());
    GpuTexture defaultTex{};
    if (!textures_.empty()) defaultTex = textures_[0];
    else defaultTex = GpuTexture{};
    if (defaultTex.view == VK_NULL_HANDLE) {
        cleanupNewGeometry();
        return "ERR|Default GPU texture is missing";
    }
    newTextures.push_back(defaultTex);

    // Maps a 1-based ModelData texture index to an index in newTextures (0 = fallback).
    std::vector<uint32_t> textureRemap(data.textures.size(), 0);
    for (size_t i = 0; i < data.textures.size(); ++i) {
        GpuTexture gpu{};
        if (createTexture(data.textures[i], gpu)) {
            textureRemap[i] = static_cast<uint32_t>(newTextures.size());
            newTextures.push_back(gpu);
        }
    }

    auto destroyNewTextures = [&]() {
        for (size_t i = 1; i < newTextures.size(); ++i) destroyTexture(newTextures[i]);
    };

    // ---- New descriptor pool + material sets.
    VkDescriptorPool newPool = VK_NULL_HANDLE;
    {
        VkDescriptorPoolSize sizes[] = {
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, static_cast<uint32_t>(data.materials.size())}
        };
        VkDescriptorPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        info.maxSets = static_cast<uint32_t>(data.materials.size());
        info.poolSizeCount = 1;
        info.pPoolSizes = sizes;
        if (vkCreateDescriptorPool(device_, &info, nullptr, &newPool) != VK_SUCCESS) {
            newPool = VK_NULL_HANDLE;
            destroyNewTextures();
            cleanupNewGeometry();
            return "ERR|GPU material allocation failed";
        }
    }

    std::vector<VkDescriptorSet> newSets(data.materials.size(), VK_NULL_HANDLE);
    {
        std::vector<VkDescriptorSetLayout> layouts(data.materials.size(), materialSetLayout_);
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = newPool;
        allocInfo.descriptorSetCount = static_cast<uint32_t>(layouts.size());
        allocInfo.pSetLayouts = layouts.data();
        if (vkAllocateDescriptorSets(device_, &allocInfo, newSets.data()) != VK_SUCCESS) {
            vkDestroyDescriptorPool(device_, newPool, nullptr);
            destroyNewTextures();
            cleanupNewGeometry();
            return "ERR|GPU material descriptors could not be allocated";
        }
    }

    std::vector<GpuMaterial> newMaterials(data.materials.size());
    for (size_t i = 0; i < data.materials.size(); ++i) {
        newMaterials[i].data = data.materials[i];
        newMaterials[i].set = newSets[i];
        uint32_t texIndex = 0;
        const uint32_t rawTex = data.materials[i].textureIndex;
        if (rawTex > 0 && rawTex <= textureRemap.size()) texIndex = textureRemap[rawTex - 1];
        VkDescriptorImageInfo imageInfo{};
        imageInfo.sampler = newTextures[texIndex].sampler;
        imageInfo.imageView = newTextures[texIndex].view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = newSets[i];
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imageInfo;
        vkUpdateDescriptorSets(device_, 1, &write, 0, nullptr);
    }

    // ---- Commit: swap in the new model and release the previous one.
    if (vertexBuffer_ != VK_NULL_HANDLE) vkDestroyBuffer(device_, vertexBuffer_, nullptr);
    if (vertexMemory_ != VK_NULL_HANDLE) vkFreeMemory(device_, vertexMemory_, nullptr);
    if (indexBuffer_ != VK_NULL_HANDLE) vkDestroyBuffer(device_, indexBuffer_, nullptr);
    if (indexMemory_ != VK_NULL_HANDLE) vkFreeMemory(device_, indexMemory_, nullptr);

    vertexBuffer_ = newVertexBuffer;
    vertexMemory_ = newVertexMemory;
    indexBuffer_ = newIndexBuffer;
    indexMemory_ = newIndexMemory;

    for (size_t i = 1; i < textures_.size(); ++i) {
        destroyTexture(textures_[i]);
    }
    textures_ = std::move(newTextures);

    if (materialPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, materialPool_, nullptr);
    }
    materialPool_ = newPool;
    materials_ = std::move(newMaterials);
    submeshes_ = std::move(data.submeshes);
    totalIndexCount_ = static_cast<uint32_t>(data.indices.size());

    stats_.vertices = static_cast<uint32_t>(data.vertices.size());
    stats_.triangles = static_cast<uint32_t>(data.indices.size() / 3);
    stats_.meshes = static_cast<uint32_t>(submeshes_.size());
    stats_.materials = static_cast<uint32_t>(materials_.size());
    stats_.textures = static_cast<uint32_t>(data.textures.size());

    LD_LOGI("Uploaded model: %u verts, %u tris, %u submeshes, %u materials, %u textures",
            stats_.vertices, stats_.triangles, stats_.meshes, stats_.materials, stats_.textures);

    return "OK|" + std::to_string(stats_.vertices) + "|" + std::to_string(stats_.triangles) + "|" +
           std::to_string(stats_.meshes) + "|" + std::to_string(stats_.materials) + "|" +
           std::to_string(stats_.textures);
}

void Renderer::setMode(int mode) {
    std::lock_guard<std::mutex> lock(mutex_);
    mode_ = std::max(0, std::min(2, mode));
    if (mode_ != 2) exposure_ = 1.0f;
}

void Renderer::setWireframe(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    wireframe_ = enabled;
}

void Renderer::setShowGrid(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    showGrid_ = enabled;
}

void Renderer::setAutoRotate(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    autoRotate_ = enabled;
}

void Renderer::setSolidStyle(int style) {
    std::lock_guard<std::mutex> lock(mutex_);
    solidStyle_ = std::max(0, std::min(2, style));
}

void Renderer::setMaterialOverride(int index) {
    std::lock_guard<std::mutex> lock(mutex_);
    materialOverride_ = std::max(0, std::min(5, index));
}

void Renderer::setRenderPreset(int preset) {
    std::lock_guard<std::mutex> lock(mutex_);
    renderPreset_ = std::max(0, std::min(2, preset));
}

void Renderer::setExposure(float exposure) {
    std::lock_guard<std::mutex> lock(mutex_);
    exposure_ = clampf(exposure, 0.45f, 2.2f);
}

void Renderer::orbit(float dxPixels, float dyPixels) {
    std::lock_guard<std::mutex> lock(mutex_);
    yaw_ -= dxPixels * 0.0085f;
    pitch_ = clampf(pitch_ + dyPixels * 0.0075f, -1.15f, 1.42f);
}

void Renderer::zoom(float scale) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (scale > 0.0f) {
        autoFit_ = false;
        distance_ = clampf(distance_ / scale, 1.25f, 11.0f);
    }
}

void Renderer::pan(float dxNorm, float dyNorm) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Screen-space pan relative to the current camera basis.
    const float cp = std::cos(pitch_);
    const float sp = std::sin(pitch_);
    const float cy = std::cos(yaw_);
    const float sy = std::sin(yaw_);
    const Vec3 eyeDir{cp * sy, sp, cp * cy};
    const Vec3 forward = eyeDir * -1.0f;
    const Vec3 right = normalize(cross(forward, Vec3{0.0f, 1.0f, 0.0f}));
    const Vec3 up = cross(right, forward);
    const float speed = distance_ * 0.85f;
    const Vec3 delta = right * (-dxNorm * speed) + up * (dyNorm * speed);
    targetX_ = clampf(targetX_ + delta.x, -2.5f, 2.5f);
    targetY_ = clampf(targetY_ + delta.y, -0.5f, 2.8f);
    targetZ_ = clampf(targetZ_ + delta.z, -2.5f, 2.5f);
}

void Renderer::resetCamera() {
    std::lock_guard<std::mutex> lock(mutex_);
    yaw_ = kDefaultYaw;
    pitch_ = kDefaultPitch;
    distance_ = kDefaultDistance;
    autoFit_ = true;
    targetX_ = 0.0f;
    targetY_ = 0.72f;
    targetZ_ = 0.0f;
}

void Renderer::resetCameraForNewModel() {
    resetCamera();
}

bool Renderer::requestScreenshot(const std::string& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || !swapchainReady_ || !captureSupported_ || path.empty()) return false;
    screenshotPath_ = path;
    screenshotPending_ = true;
    return true;
}

std::string Renderer::rendererInfo() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) return "ERR|Renderer is not initialized";
    return "OK|" + gpuName_ + " \xE2\x80\xA2 " + apiVersion_;
}

std::string Renderer::statusString() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) {
        return "ERR|" + (lastError_.empty() ? std::string("Renderer is not initialized") : lastError_);
    }
    const int fps = static_cast<int>(std::lround(fps_.load()));
    return "OK|" + std::to_string(fps) + "|" + gpuName_ + "|" + apiVersion_;
}

void Renderer::renderFrame() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_ || device_ == VK_NULL_HANDLE) return;

    const auto now = std::chrono::steady_clock::now();

    if (!swapchainReady_ || resizeRequested_.load()) {
        const bool firstTry = !swapchainReady_;
        if (window_ == nullptr) return;
        if (!firstTry || now - lastRecreateAttempt_ > std::chrono::milliseconds(900)) {
            resizeRequested_.store(false);
            if (!recreateSwapchainLocked()) return;
        } else {
            return;
        }
    }
    if (window_ == nullptr) return;

    const int frame = currentFrame_;
    VkFence fence = frameFences_[frame];
    if (fence == VK_NULL_HANDLE) return;

    VkResult waitRes = vkWaitForFences(device_, 1, &fence, VK_TRUE, 1000000000ull);
    if (waitRes != VK_SUCCESS) {
        LD_LOGW("Frame fence wait failed (code %d)", static_cast<int>(waitRes));
        return;
    }

    uint32_t imageIndex = 0;
    // Bounded wait: keeps surface teardown / app exit from ever hanging on acquire.
    VkResult acquireRes = vkAcquireNextImageKHR(device_, swapchain_, 250000000ull,
                                                imageAvailable_[frame], VK_NULL_HANDLE, &imageIndex);
    if (acquireRes == VK_ERROR_OUT_OF_DATE_KHR) {
        resizeRequested_.store(true);
        return;
    }
    if (acquireRes == VK_TIMEOUT || acquireRes == VK_NOT_READY) {
        return;
    }
    if (acquireRes != VK_SUCCESS && acquireRes != VK_SUBOPTIMAL_KHR) {
        LD_LOGW("vkAcquireNextImageKHR failed (code %d)", static_cast<int>(acquireRes));
        return;
    }
    if (acquireRes == VK_SUBOPTIMAL_KHR) resizeRequested_.store(true);
    if (imageIndex >= swapImages_.size() || imageIndex >= framebuffers_.size() ||
        imageIndex >= renderFinishedSemaphores_.size()) {
        return;
    }

    if (imagesInFlight_[imageIndex] != VK_NULL_HANDLE) {
        vkWaitForFences(device_, 1, &imagesInFlight_[imageIndex], VK_TRUE, UINT64_MAX);
    }
    imagesInFlight_[imageIndex] = fence;

    float dt = std::chrono::duration<float>(now - lastFrameTime_).count();
    lastFrameTime_ = now;
    dt = clampf(dt, 0.0f, 0.1f);
    if (autoRotate_) {
        yaw_ += dt * 0.42f;
        if (yaw_ > 6.2831853f) yaw_ -= 6.2831853f;
    }

    // Prepare the optional screenshot readback target.
    VkBuffer shotBuffer = VK_NULL_HANDLE;
    VkDeviceMemory shotMemory = VK_NULL_HANDLE;
    bool doCapture = screenshotPending_ && captureSupported_;
    if (doCapture) {
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(swapExtent_.width) *
                                   static_cast<VkDeviceSize>(swapExtent_.height) * 4ull;
        if (!createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          shotBuffer, shotMemory)) {
            LD_LOGW("Screenshot staging buffer allocation failed");
            doCapture = false;
        }
    }

    updateFrameUbo(frame, dt);

    if (!recordCommandBuffer(frame, imageIndex, shotBuffer, doCapture)) {
        if (shotBuffer != VK_NULL_HANDLE) vkDestroyBuffer(device_, shotBuffer, nullptr);
        if (shotMemory != VK_NULL_HANDLE) vkFreeMemory(device_, shotMemory, nullptr);
        if (screenshotPending_) screenshotPending_ = false;
        return;
    }

    if (vkResetFences(device_, 1, &fence) != VK_SUCCESS) {
        if (shotBuffer != VK_NULL_HANDLE) vkDestroyBuffer(device_, shotBuffer, nullptr);
        if (shotMemory != VK_NULL_HANDLE) vkFreeMemory(device_, shotMemory, nullptr);
        return;
    }

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &imageAvailable_[frame];
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffers_[frame];
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &renderFinishedSemaphores_[imageIndex];

    VkResult submitRes = vkQueueSubmit(queue_, 1, &submitInfo, fence);
    if (submitRes != VK_SUCCESS) {
        LD_LOGW("vkQueueSubmit failed (code %d)", static_cast<int>(submitRes));
        if (shotBuffer != VK_NULL_HANDLE) vkDestroyBuffer(device_, shotBuffer, nullptr);
        if (shotMemory != VK_NULL_HANDLE) vkFreeMemory(device_, shotMemory, nullptr);
        if (screenshotPending_) screenshotPending_ = false;
        return;
    }

    if (doCapture) {
        const VkResult shotWait = vkWaitForFences(device_, 1, &fence, VK_TRUE, 1500000000ull);
        if (shotWait == VK_SUCCESS) {
            captureScreenshot(screenshotPath_, shotBuffer, shotMemory);
        } else {
            LD_LOGW("Screenshot frame did not finish in time");
        }
    }
    if (shotBuffer != VK_NULL_HANDLE) vkDestroyBuffer(device_, shotBuffer, nullptr);
    if (shotMemory != VK_NULL_HANDLE) vkFreeMemory(device_, shotMemory, nullptr);
    if (screenshotPending_) screenshotPending_ = false;

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &renderFinishedSemaphores_[imageIndex];
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &swapchain_;
    presentInfo.pImageIndices = &imageIndex;
    VkResult presentRes = vkQueuePresentKHR(queue_, &presentInfo);
    if (presentRes == VK_ERROR_OUT_OF_DATE_KHR || presentRes == VK_SUBOPTIMAL_KHR) {
        resizeRequested_.store(true);
    } else if (presentRes != VK_SUCCESS) {
        LD_LOGW("vkQueuePresentKHR failed (code %d)", static_cast<int>(presentRes));
    }

    // FPS accounting over a rolling window.
    fpsFrameCount_ += 1;
    const float windowSec = std::chrono::duration<float>(now - fpsWindowStart_).count();
    if (windowSec >= 0.5f) {
        fps_.store(static_cast<float>(fpsFrameCount_) / windowSec);
        fpsFrameCount_ = 0;
        fpsWindowStart_ = now;
    }

    currentFrame_ = (currentFrame_ + 1) % kMaxFrames;
}

void Renderer::updateCamera() {
    // Camera state is turned into matrices inside updateFrameUbo().
}

} // namespace ld
