#include "VulkanSwapchain.h"
#include <array>
#include "../Vulkan.h"
#include "../command/VulkanCommand.h"
#include "../resources/VulkanImage.h"
#include "../utils/VulkanError.h"
#include "../utils/VulkanUtils.h"
#include "Utils.h"
#include "ecs/system/window/WindowSystem.h"
#include "events/Events.h"
#include "logger/Logger.h"
#include "renderer/Renderer.h"
#include "renderer/vulkan/resources/VulkanResourceManager.h"
#include "settings/Settings.h"

namespace engine {
struct FlightItem {
    VkCommandPool pool;
    struct VulkanCommand cmd;
    VkSemaphore acquired;
};

static std::array<struct FlightItem, FRAMES_IN_FLIGHT> flightItems;

static void createSwapchain(void);
static void serviceRecreateRequest(void);

static void createPerFlightItems(void);

struct VulkanSwapchain vulkanSwapchain;
static VkSwapchainKHR swapchain;
static std::vector<struct VulkanImage> swapchainImages;
static std::vector<VkSemaphore> submitSemaphores;
static u32 swapchainImageIndex = 0;
static double swapchainElapsed;

/* ---------------------------------------------------------------------------
 * Swapchain rebuild request
 *
 * A window resize, a graphics-settings change or VK_ERROR_OUT_OF_DATE_KHR does
 * not rebuild anything by itself: it raises a request, and the rebuild happens
 * at the next vulkanSwapchainBegin(), before an image is acquired. That is the
 * one point in a frame where nothing of the current frame has been recorded
 * yet, so the only outstanding GPU work belongs to the previous
 * FRAMES_IN_FLIGHT frames — a device drain covers it in a few milliseconds.
 *
 * The previous design blocked rendering for a fixed 400 ms instead (a debounce
 * meant for dragging a window edge), which froze alt+enter and every settings
 * change for that whole time and kept simulating ~800 frames while nothing
 * rendered. Coalescing a drag now happens by dropping requests for an extent we
 * already have, which costs no frames at all.
 * ------------------------------------------------------------------------- */
static bool recreatePending;
static double recreateRequestedAt;
/* Rebuild even when the extent did not move: present-mode changes and
 * "the driver says this swapchain is dead" both need it. */
static bool recreateForced;
/* What the last createSwapchain() actually ended up using, so a duplicate
 * resize event for a size we already render at is not a rebuild. */
static int lastCreatedWidth, lastCreatedHeight;
static int lastCreatedRenderWidth, lastCreatedRenderHeight;

static void requestRecreate(bool forced) {
    if (!recreatePending) {
        recreateRequestedAt = utils::millies();
    }
    recreatePending = true;
    recreateForced  = recreateForced || forced;
}

static void resized(void*) {
    requestRecreate(false);
}

void vulkanSwapchainInit(void) {
    createSwapchain();
    createPerFlightItems();
    utils::signalSubscribe("windowResized", resized);
}

void vulkanSwapchainDestroy(void) {
    vulkan.currentCmd = nullptr;
    for (i32 i = 0, si = FRAMES_IN_FLIGHT; i < si; i++) {
        struct FlightItem* item = &flightItems[i];
        vkDestroyCommandPool(vulkan.device, item->pool, nullptr);
        vkDestroyFence(vulkan.device, item->cmd.fence, nullptr);
        vkDestroySemaphore(vulkan.device, item->acquired, nullptr);

        item->cmd.cmd = nullptr;
    }

    for (VkSemaphore semaphore : submitSemaphores) {
        vkDestroySemaphore(vulkan.device, semaphore, nullptr);
    }

    for (struct VulkanImage& img : swapchainImages) {
        vkDestroyImageView(vulkan.device, img.view, nullptr);
    }

    vkDestroySwapchainKHR(vulkan.device, swapchain, nullptr);
}

void vulkanSwapchainBegin(void) {
    serviceRecreateRequest();

    if (vulkan.skipFrame) {
        return;
    }

    double elapsed = utils::elapsedBegin();

    struct FlightItem* item = &flightItems[renderer.flightIndex];
    vulkan.currentCmd       = &item->cmd;

    {
        static int hitchOn = -1;
        if (hitchOn < 0) hitchOn = getenv("ENGINE_HITCH_DEBUG") != nullptr;
        double tw0 = utils::nanos();
        vulkanFenceWait(&item->cmd);
        double twms = (utils::nanos() - tw0) / 1e6;
        if (hitchOn && twms > 8.0) utils::info("HITCH: flight fence wait %.1f ms", twms);
    }
    vulkanReset(&item->cmd);

    VkResult result = vkAcquireNextImageKHR(vulkan.device,
                                            swapchain,
                                            UINT64_MAX,
item->acquired,
                                             nullptr,
                                             &swapchainImageIndex);

    /* A suboptimal image is still valid for this frame, but the old extent must
     * not remain cached after a fullscreen transition. Queue the rebuild for
     * the next safe point; anything else means there is no image for this frame,
     * so abort it here before the command buffer is begun. */
    if (result == VK_SUBOPTIMAL_KHR) {
        vulkanSwapchainRecreate();
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        (void)vulkanCheckQueueError(result, "vkAcquireNextImageKHR");
        vulkan.skipFrame = true;
        return;
    }

    vulkanSwapchain.currentSwapchainImage = &swapchainImages[swapchainImageIndex];

    VK_CHECK(vkResetCommandPool(vulkan.device, item->pool, 0),
             "vkResetCommandPool");
    vulkanBegin(&item->cmd);
    vulkanTransition(vulkan.currentCmd,
                     vulkanSwapchain.currentSwapchainImage,
                     VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     0,
                     1);
    swapchainElapsed = utils::elapsedEnd(elapsed);
}


void vulkanSwapchainEnd(void) {
    if (vulkan.skipFrame) {
        /* Nothing was recorded into this frame, so there is nothing to present.
         * The abort covers this frame only; the rebuild it asked for runs at
         * the next vulkanSwapchainBegin(). */
        vulkan.skipFrame = false;
        return;
    }

    double elapsed = utils::elapsedBegin();

    struct FlightItem* item = &flightItems[renderer.flightIndex];
    vulkanTransition(&item->cmd,
                     vulkanSwapchain.currentSwapchainImage,
                     VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                     0,
                     1);
    vulkanEnd(&item->cmd);

    vulkanSubmit(.wait   = item->acquired,
                 .signal = submitSemaphores[swapchainImageIndex],
                 .cmd    = &item->cmd);

    /* A failed submit set skipFrame: the semaphore it would have waited on is
     * never signalled, so presenting would hang the queue on it. */
    if (!vulkan.skipFrame) {
        vulkanPresent(&swapchain, &swapchainImageIndex, &submitSemaphores[swapchainImageIndex]);
    }

    swapchainElapsed += utils::elapsedEnd(elapsed);
    vulkanSwapchain.cpuElapsed = swapchainElapsed;

    /* A queue error aborts the frame it happened in, never the next one. */
    vulkan.skipFrame = false;
}

void vulkanSwapchainWaitCurrentFlight(void) {
    struct FlightItem* item = &flightItems[renderer.flightIndex];
    VK_CHECK(vkWaitForFences(vulkan.device, 1, &item->cmd.fence, VK_TRUE, UINT64_MAX),
             "vkWaitForFences (screenshot flight)");
}

void createSwapchain(void) {
    VkSurfaceCapabilitiesKHR capabilities = {};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vulkan.physicalDevice, vulkan.surface, &capabilities);

    u32 requestedImageCount = capabilities.minImageCount + 1;
    if (requestedImageCount < capabilities.minImageCount) {
        requestedImageCount = capabilities.minImageCount;
    }
    if (capabilities.maxImageCount && requestedImageCount > capabilities.maxImageCount) {
        requestedImageCount = capabilities.maxImageCount;
    }

    windowSystemUpdateDimensions();

    /* Use the Vulkan surface's currentExtent when the compositor dictates the
     * size (i.e. not the special 0xFFFFFFFF value).  This avoids creating a
     * swapchain at a size that doesn't match the surface, which would cause
     * immediate VK_ERROR_OUT_OF_DATE / VK_SUBOPTIMAL and flickering. */
    if (capabilities.currentExtent.width != 0xFFFFFFFF) {
        window.width  = (int)capabilities.currentExtent.width;
        window.height = (int)capabilities.currentExtent.height;
        window.ratio  = (float)window.width / (float)window.height;
    } else {
        /* Clamp to surface min/max when the compositor lets us choose. */
        if ((u32)window.width < capabilities.minImageExtent.width)
            window.width = (int)capabilities.minImageExtent.width;
        if ((u32)window.width > capabilities.maxImageExtent.width)
            window.width = (int)capabilities.maxImageExtent.width;
        if ((u32)window.height < capabilities.minImageExtent.height)
            window.height = (int)capabilities.minImageExtent.height;
        if ((u32)window.height > capabilities.maxImageExtent.height)
            window.height = (int)capabilities.maxImageExtent.height;
        window.ratio = (float)window.width / (float)window.height;
    }

    rendererUpdateRenderDimensions();

    vulkanSwapchain.swapchainImageFormat = VK_FORMAT_B8G8R8A8_SRGB;
    vulkanSwapchain.vsync                = utils::settingsGetBool("vsync");

    VkPresentModeKHR presentMode = {};
    if (vulkanSwapchain.vsync) {
        presentMode = VK_PRESENT_MODE_FIFO_KHR;
    } else {
        presentMode = VK_PRESENT_MODE_IMMEDIATE_KHR;
    }

    static const char* presentModes[4] = {"IMMEDIATE", "MAILBOX", "FIFO", "FIFO_RELAXED"};

    VkFormat requesteFormat = (VkFormat)vulkanSwapchain.swapchainImageFormat;

    u32 count = {};
    vkGetPhysicalDeviceSurfaceFormatsKHR(vulkan.physicalDevice, vulkan.surface, &count, 0);
    std::vector<VkSurfaceFormatKHR> vkSurfaceFormats = {};
    vkSurfaceFormats.resize(count);
    vkGetPhysicalDeviceSurfaceFormatsKHR(vulkan.physicalDevice,
                                         vulkan.surface,
                                         &count,
                                         vkSurfaceFormats.data());

    vkGetPhysicalDeviceSurfacePresentModesKHR(vulkan.physicalDevice, vulkan.surface, &count, 0);
    std::vector<VkPresentModeKHR> pPresentModes = {};
    pPresentModes.resize(count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(vulkan.physicalDevice,
                                              vulkan.surface,
                                              &count,
                                              pPresentModes.data());

    VkSwapchainKHR old = swapchain;

    VkSwapchainCreateInfoKHR createInfo = {};
    createInfo.sType                    = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface                  = vulkan.surface;
    createInfo.minImageCount            = requestedImageCount;
    createInfo.imageFormat              = static_cast<VkFormat>(vulkanSwapchain.swapchainImageFormat);
    createInfo.imageColorSpace          = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    createInfo.imageExtent      = VkExtent2D{static_cast<uint32_t>(window.width), static_cast<uint32_t>(window.height)};
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    createInfo.imageSharingMode      = VK_SHARING_MODE_EXCLUSIVE;
    createInfo.queueFamilyIndexCount = 0;
    createInfo.pQueueFamilyIndices   = 0;
    createInfo.preTransform          = capabilities.currentTransform;
    createInfo.compositeAlpha        = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode           = presentMode;
    createInfo.clipped               = VK_TRUE;
    createInfo.oldSwapchain          = old;

    VkResult scResult =
        vkCreateSwapchainKHR(vulkan.device, &createInfo, nullptr, &swapchain);
    if (scResult != VK_SUCCESS) {
        utils::terminate("vulkanSwapchain: failed to create swapchain!");
    }

    if (old) {
        vkDestroySwapchainKHR(vulkan.device, old, nullptr);
    }

    static VkImage imagesKHR[10] = {};
    vkGetSwapchainImagesKHR(vulkan.device, swapchain, &vulkanSwapchain.imageCount, nullptr);
    vkGetSwapchainImagesKHR(vulkan.device, swapchain, &vulkanSwapchain.imageCount, imagesKHR);

    for (struct VulkanImage& img : swapchainImages) {
        vkDestroyImageView(vulkan.device, img.view, nullptr);
    }

    for (VkSemaphore& semaphore : submitSemaphores) {
        vkDestroySemaphore(vulkan.device, semaphore, nullptr);
    }

    swapchainImages.resize(vulkanSwapchain.imageCount);
    submitSemaphores.resize(vulkanSwapchain.imageCount);

    for (VkSemaphore& semaphore : submitSemaphores) {
        VkSemaphoreCreateInfo info = {};
        info.sType                 = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VK_CHECK(vkCreateSemaphore(vulkan.device, &info, nullptr, &semaphore),
                 "vkCreateSemaphore(submit)");
    }

    for (i32 i = 0, si = vulkanSwapchain.imageCount; i < si; i++) {
        struct VulkanImage* swapchainImage = &swapchainImages[i];
        *swapchainImage                    = VulkanImage{};
        swapchainImage->mipLevels          = 1;
        swapchainImage->layers             = 1;
        swapchainImage->img                = imagesKHR[i];
        swapchainImage->aspect             = VK_IMAGE_ASPECT_COLOR_BIT;
        swapchainImage->format             = vulkanSwapchain.swapchainImageFormat;
        swapchainImage->usage              = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        swapchainImage->extent =
            VkExtent3D{static_cast<uint32_t>(window.width), static_cast<uint32_t>(window.height), 1};
        swapchainImage->layout = VK_IMAGE_LAYOUT_UNDEFINED;

        VkImageViewCreateInfo createInfo           = {};
        createInfo.sType                           = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        createInfo.image                           = imagesKHR[i];
        createInfo.viewType                        = VK_IMAGE_VIEW_TYPE_2D;
        createInfo.format                          = (VkFormat)vulkanSwapchain.swapchainImageFormat;
        createInfo.components.r                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.g                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.b                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.components.a                    = VK_COMPONENT_SWIZZLE_IDENTITY;
        createInfo.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        createInfo.subresourceRange.baseMipLevel   = 0;
        createInfo.subresourceRange.levelCount     = 1;
        createInfo.subresourceRange.baseArrayLayer = 0;
        createInfo.subresourceRange.layerCount     = 1;
        vkCreateImageView(vulkan.device, &createInfo, nullptr, &swapchainImage->view);

        if (utils::isDebug()) {
            vulkanUtilsSetName((uint64_t)swapchainImage->img,
                               VK_OBJECT_TYPE_IMAGE,
                               utils::strtmp("%s: %d", "swapchain image ", i));
            vulkanUtilsSetName((uint64_t)swapchainImage->view,
                               VK_OBJECT_TYPE_IMAGE_VIEW,
                               utils::strtmp("%s: %d", "swapchain view ", i));
        }

    }

    VkFormat swapchainFormat = (VkFormat)vulkanSwapchain.swapchainImageFormat;
    if (requesteFormat != swapchainFormat) {
        utils::warn("-----------------------");
        utils::warn("vulkanSwapchain: Swapchain format is different from requested");
        utils::warn("vulkanSwapchain: requestedFormat: %d", requesteFormat);
        utils::warn("vulkanSwapchain: swapchainFormat: %d", swapchainFormat);
        utils::warn("-----------------------");
    }

    utils::debug("vulkanSwapchain: image requested/given: %d/%d size: %dx%d mode: %s",
          requestedImageCount,
          vulkanSwapchain.imageCount,
          window.width,
          window.height,
          presentModes[presentMode]);


    /* Remember what this swapchain really is, so a resize event that ends up at
     * the same extent (the window manager often sends duplicates, and
     * currentExtent wins over the requested size) is not a rebuild. */
    lastCreatedWidth       = window.width;
    lastCreatedHeight      = window.height;
    lastCreatedRenderWidth = window.renderWidth;
    lastCreatedRenderHeight = window.renderHeight;

    utils::signalEmit("swapchainCreated", nullptr);
}

void createPerFlightItems(void) {
    /* The pools, fences and acquire semaphores below are what vulkan.currentCmd
     * and the per-frame acquire point at, so drop the pointer while they are
     * gone; vulkanSwapchainBegin() assigns a fresh one right after. */
    vulkan.currentCmd = nullptr;

    for (i32 i = 0; i < FRAMES_IN_FLIGHT; i++) {
        struct FlightItem* item = &flightItems[i];
        vkDestroyFence(vulkan.device, item->cmd.fence, nullptr);
        vkDestroyCommandPool(vulkan.device, item->pool, nullptr);
        vkDestroySemaphore(vulkan.device, item->acquired, nullptr);
    }

    // Zero the fields the fill loop below does not overwrite (FlightItem is
// non-copyable because of std::atomic, so no bulk reset is possible).
    for (auto& item : flightItems) {
        item.pool         = VK_NULL_HANDLE;
        item.acquired     = VK_NULL_HANDLE;
        item.cmd.pool     = VK_NULL_HANDLE;
        item.cmd.submitted = false;
    }

    for (i32 i = 0, si = FRAMES_IN_FLIGHT; i < si; i++) {
        struct FlightItem* item = &flightItems[i];
        item->cmd.transient     = 0;

        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType                   = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags                   = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex        = vulkan.graphicsFamilyIndex;
        VK_CHECK(vkCreateCommandPool(vulkan.device, &poolInfo, nullptr, &item->pool),
                 "vkCreateCommandPool");

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType                       = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool                 = flightItems[i].pool;
        allocInfo.level                       = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount          = 1;
        VK_CHECK(vkAllocateCommandBuffers(vulkan.device, &allocInfo, &item->cmd.cmd),
                 "vkAllocateCommandBuffers");

        if (utils::isDebug()) {
            vulkanUtilsSetName((u64)item->cmd.cmd,
                               VK_OBJECT_TYPE_COMMAND_BUFFER,
                               utils::strtmp("%s %d", "flight cmd:", i));
        }

        VkFenceCreateInfo fenceCreateInfo = {};
        fenceCreateInfo.sType             = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceCreateInfo.flags             = VK_FENCE_CREATE_SIGNALED_BIT;
        VK_CHECK(vkCreateFence(vulkan.device, &fenceCreateInfo, nullptr, &item->cmd.fence),
                 "vkCreateFence");

        VkSemaphoreCreateInfo info = {};
        info.sType                 = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VK_CHECK(vkCreateSemaphore(vulkan.device, &info, nullptr, &item->acquired),
                 "vkCreateSemaphore(acquired)");
    }
}

void vulkanSwapchainRecreate(void) {
    /* Called by settings changes (upscaler mode, render scale, vsync) and by
     * VK_ERROR_OUT_OF_DATE_KHR. Nothing is destroyed here: the work already
     * queued still runs against the resources it was recorded with, and the
     * rebuild happens at the next vulkanSwapchainBegin(), which drains the
     * device first. Settings changes may have moved window.renderWidth /
     * renderHeight already — that is why the drain has to be there and not
     * here. */
    requestRecreate(true);
}

/* A minimized window reports a 0x0 currentExtent. Creating a swapchain at
 * that extent fails, and the old code never noticed because its 400 ms window
 * usually let the window manager settle first. */
static bool surfaceHasExtent(void) {
    VkSurfaceCapabilitiesKHR capabilities = {};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vulkan.physicalDevice, vulkan.surface, &capabilities);
    return capabilities.currentExtent.width > 0 && capabilities.currentExtent.height > 0;
}

/* Rebuild the swapchain and everything sized from it, at the one point in the
 * frame where that is safe: after the previous frame was submitted and before
 * this frame's image is acquired or its command buffer begun. */
static void serviceRecreateRequest(void) {
    if (!recreatePending) {
        return;
    }

    /* A minimized window has no usable extent. Keep the request pending and let
     * the window manager's next resize/restore event carry a real size. */
    if (window.width <= 0 || window.height <= 0 || !surfaceHasExtent()) {
        return;
    }

    if (!recreateForced &&
        window.width  == lastCreatedWidth &&
        window.height == lastCreatedHeight &&
        window.renderWidth  == lastCreatedRenderWidth &&
        window.renderHeight == lastCreatedRenderHeight) {
        recreatePending = false;
        return;
    }

    /* Everything still in flight reads the swapchain images and the render
     * targets that createSwapchain() replaces, and the old swapchain cannot be
     * destroyed while one of its images is acquired. */
    vulkanWaitIdle("swapchain recreate");

    createSwapchain();

    /* Garbage entries registered from the per-frame command buffer (e.g. the
     * debug navmesh/physics vertex uploads) reference its flight fence. The
     * device is idle here, so drain them while the old flight fences still
     * exist — createPerFlightItems() destroys those fences unconditionally,
     * which would leave stale handles for vulkanCleanupGarbage() to poll. */
    vulkanCleanupGarbage();

    createPerFlightItems();

    utils::debug("vulkanSwapchain: rebuilt %.1f ms after the request (forced: %d)",
                 utils::millies() - recreateRequestedAt,
                 recreateForced);

    recreatePending = false;
    recreateForced  = false;
}
}  // namespace engine
