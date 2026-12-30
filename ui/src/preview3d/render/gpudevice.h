/*
  Q Light Controller Plus
  gpudevice.h

  Small helpers around a Vulkan device for the 3D Preview renderer: buffers,
  images, shaders and one-time commands. The renderer waits for each frame, so
  nothing here has to care about objects that are still in use.
*/

#ifndef GPUDEVICE_H
#define GPUDEVICE_H

#include <QtGlobal>
#include <cstring>

#include <vulkan/vulkan.h>

struct GpuBuffer
{
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
    void *mapped = nullptr;
};

struct GpuImage
{
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkExtent3D extent = { 0, 0, 0 };
};

struct GpuDevice
{
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkPipelineCache pipelineCache = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memory{};
    bool rayTracing = false;

    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags props) const
    {
        for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (memory.memoryTypes[i].propertyFlags & props) == props)
                return i;
        return UINT32_MAX;
    }

    void destroy(GpuBuffer &b) const
    {
        if (b.mapped) vkUnmapMemory(device, b.memory);
        if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr);
        if (b.memory) vkFreeMemory(device, b.memory, nullptr);
        b = GpuBuffer();
    }

    void destroy(GpuImage &i) const
    {
        if (i.view) vkDestroyImageView(device, i.view, nullptr);
        if (i.image) vkDestroyImage(device, i.image, nullptr);
        if (i.memory) vkFreeMemory(device, i.memory, nullptr);
        i = GpuImage();
    }

    /** hostVisible buffers stay mapped. */
    bool create(GpuBuffer &b, VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible) const
    {
        destroy(b);
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = qMax<VkDeviceSize>(size, 256);
        info.usage = usage;
        if (vkCreateBuffer(device, &info, nullptr, &b.buffer) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements(device, b.buffer, &req);
        uint32_t type = UINT32_MAX;
        if (hostVisible)
        {
            const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            // written by the CPU and read by the GPU: video memory if it can be mapped
            type = memoryType(req.memoryTypeBits, host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (type == UINT32_MAX)
                type = memoryType(req.memoryTypeBits, host);
        }
        else
            type = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (type == UINT32_MAX)
            return false;
        VkMemoryAllocateFlagsInfo flags{};
        flags.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO;
        flags.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT)
            alloc.pNext = &flags;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = type;
        if (vkAllocateMemory(device, &alloc, nullptr, &b.memory) != VK_SUCCESS ||
            vkBindBufferMemory(device, b.buffer, b.memory, 0) != VK_SUCCESS)
            return false;
        b.size = info.size;
        return !hostVisible ||
               vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &b.mapped) == VK_SUCCESS;
    }

    /** At least size bytes; the content is lost when it has to grow. */
    bool reserve(GpuBuffer &b, VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible) const
    {
        if (b.buffer != VK_NULL_HANDLE && b.size >= size)
            return true;
        return create(b, size + size / 4, usage, hostVisible);
    }

    VkDeviceAddress address(const GpuBuffer &b) const
    {
        VkBufferDeviceAddressInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        info.buffer = b.buffer;
        return vkGetBufferDeviceAddress(device, &info);
    }

    /** depth > 1 makes a 3D image, layers > 0 an array. */
    bool create(GpuImage &i, uint32_t width, uint32_t height, VkFormat format,
                VkImageUsageFlags usage, uint32_t depth = 1, uint32_t layers = 0,
                VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT,
                VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) const
    {
        destroy(i);
        VkImageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = { qMax(1u, width), qMax(1u, height), qMax(1u, depth) };
        info.mipLevels = 1;
        info.arrayLayers = qMax(1u, layers);
        info.samples = samples;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        if (vkCreateImage(device, &info, nullptr, &i.image) != VK_SUCCESS)
            return false;
        VkMemoryRequirements req{};
        vkGetImageMemoryRequirements(device, i.image, &req);
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (alloc.memoryTypeIndex == UINT32_MAX ||
            vkAllocateMemory(device, &alloc, nullptr, &i.memory) != VK_SUCCESS ||
            vkBindImageMemory(device, i.image, i.memory, 0) != VK_SUCCESS)
            return false;
        VkImageViewCreateInfo view{};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = i.image;
        view.viewType = depth > 1 ? VK_IMAGE_VIEW_TYPE_3D
                      : (layers > 0 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D);
        view.format = format;
        view.subresourceRange = { aspect, 0, 1, 0, qMax(1u, layers) };
        i.format = format;
        i.extent = info.extent;
        return vkCreateImageView(device, &view, nullptr, &i.view) == VK_SUCCESS;
    }

    VkShaderModule shader(const uint32_t *code, size_t bytes) const
    {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = bytes;
        info.pCode = code;
        VkShaderModule module = VK_NULL_HANDLE;
        vkCreateShaderModule(device, &info, nullptr, &module);
        return module;
    }

    /** Runs commands at once and waits for them. */
    template <typename F> bool submit(F record) const
    {
        VkCommandBufferAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        alloc.commandPool = commandPool;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        alloc.commandBufferCount = 1;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers(device, &alloc, &cmd) != VK_SUCCESS)
            return false;
        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &begin);
        record(cmd);
        vkEndCommandBuffer(cmd);
        VkSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &cmd;
        const bool ok = vkQueueSubmit(queue, 1, &info, VK_NULL_HANDLE) == VK_SUCCESS &&
                        vkQueueWaitIdle(queue) == VK_SUCCESS;
        vkFreeCommandBuffers(device, commandPool, 1, &cmd);
        return ok;
    }

    static void imageLayout(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to,
                            VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT)
    {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &b);
    }

    /** Everything written before can be read after it. */
    static void barrier(VkCommandBuffer cmd)
    {
        VkMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                             0, 1, &b, 0, nullptr, 0, nullptr);
    }
};

#endif // GPUDEVICE_H
