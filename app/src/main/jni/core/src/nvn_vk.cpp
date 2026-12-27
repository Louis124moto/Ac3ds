#include <chrono>
#include <unistd.h>
#include <sys/syscall.h>
#include <android/native_window.h>
#include "nvn_vk.h"
#include "maxwell_spv.h"
#include "log.h"
#include "ac2_paths.h"
#include <algorithm>
#include <dlfcn.h>
#include <cstring>
#include <mutex>
#include <vector>
#include <unordered_map>

namespace nvn_vk {

typedef int32_t VkResult;
typedef uint32_t VkFlags;
typedef uint64_t VkDeviceSize;
typedef void* VkInstance;
typedef void* VkPhysicalDevice;
typedef void* VkDevice;
typedef void* VkQueue;
typedef void* VkCommandBuffer;
typedef uint64_t VkCommandPool;
typedef uint64_t VkFence;
typedef uint64_t VkImage;
typedef uint64_t VkImageView;
typedef uint64_t VkBuffer;
typedef uint64_t VkDeviceMemory;

struct VkApplicationInfo {
    uint32_t sType;
    const void* pNext;
    const char* pApplicationName;
    uint32_t applicationVersion;
    const char* pEngineName;
    uint32_t engineVersion;
    uint32_t apiVersion;
};

struct VkInstanceCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    const VkApplicationInfo* pApplicationInfo;
    uint32_t enabledLayerCount;
    const char* const* ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char* const* ppEnabledExtensionNames;
};

struct VkDeviceQueueCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    uint32_t queueFamilyIndex;
    uint32_t queueCount;
    const float* pQueuePriorities;
};

struct VkDeviceCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    uint32_t queueCreateInfoCount;
    const VkDeviceQueueCreateInfo* pQueueCreateInfos;
    uint32_t enabledLayerCount;
    const char* const* ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char* const* ppEnabledExtensionNames;
    const void* pEnabledFeatures;
};

struct VkCommandPoolCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    uint32_t queueFamilyIndex;
};

struct VkCommandBufferAllocateInfo {
    uint32_t sType;
    const void* pNext;
    VkCommandPool commandPool;
    uint32_t level;
    uint32_t commandBufferCount;
};

struct VkFenceCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
};

struct VkExtent3D {
    uint32_t width;
    uint32_t height;
    uint32_t depth;
};

struct VkImageCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    uint32_t imageType;
    uint32_t format;
    VkExtent3D extent;
    uint32_t mipLevels;
    uint32_t arrayLayers;
    uint32_t samples;
    uint32_t tiling;
    VkFlags usage;
    uint32_t sharingMode;
    uint32_t queueFamilyIndexCount;
    const uint32_t* pQueueFamilyIndices;
    uint32_t initialLayout;
};

struct VkComponentMapping {
    uint32_t r, g, b, a;
};

struct VkImageSubresourceRange {
    VkFlags aspectMask;
    uint32_t baseMipLevel;
    uint32_t levelCount;
    uint32_t baseArrayLayer;
    uint32_t layerCount;
};

struct VkImageViewCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    VkImage image;
    uint32_t viewType;
    uint32_t format;
    VkComponentMapping components;
    VkImageSubresourceRange subresourceRange;
};

struct VkBufferCreateInfo {
    uint32_t sType;
    const void* pNext;
    VkFlags flags;
    VkDeviceSize size;
    VkFlags usage;
    uint32_t sharingMode;
    uint32_t queueFamilyIndexCount;
    const uint32_t* pQueueFamilyIndices;
};

struct VkMemoryRequirements {
    VkDeviceSize size;
    VkDeviceSize alignment;
    uint32_t memoryTypeBits;
};

struct VkMemoryAllocateInfo {
    uint32_t sType;
    const void* pNext;
    VkDeviceSize allocationSize;
    uint32_t memoryTypeIndex;
};

struct VkPhysicalDevicePropertiesRaw {
    uint32_t apiVersion;
    uint32_t driverVersion;
    uint32_t vendorID;
    uint32_t deviceID;
    uint32_t deviceType;
    char deviceName[256];
    uint8_t rest[768];
};

struct VkQueueFamilyPropertiesRaw {
    VkFlags queueFlags;
    uint32_t queueCount;
    uint32_t timestampValidBits;
    VkExtent3D minImageTransferGranularity;
};

struct VkMemoryTypeRaw {
    VkFlags propertyFlags;
    uint32_t heapIndex;
};

struct VkMemoryHeapRaw {
    VkDeviceSize size;
    VkFlags flags;
};

struct VkPhysicalDeviceMemoryPropertiesRaw {
    uint32_t memoryTypeCount;
    VkMemoryTypeRaw memoryTypes[32];
    uint32_t memoryHeapCount;
    VkMemoryHeapRaw memoryHeaps[16];
};

static std::mutex s_vk_mtx;
static bool s_vk_init_tried = false;
static bool s_vk_ready = false;

static void* s_vk_lib = nullptr;
static VkInstance s_instance = nullptr;
static VkPhysicalDevice s_phys_dev = nullptr;
static VkDevice s_device = nullptr;
static VkQueue s_queue = nullptr;
static uint32_t s_queue_family = 0;
static uint32_t s_ts_valid_bits = 0;
static VkCommandPool s_cmd_pool = 0;
static VkCommandBuffer s_cmd_buf = nullptr;
static VkFence s_fence = 0;
static VkCommandBuffer s_cmd_bufs[2]{};
static VkFence s_fences[2]{};
static bool s_fence_submitted[2]{};
static uint64_t s_frame_seq = 0;

static VkImage s_rt_image = 0;
static VkDeviceMemory s_rt_mem = 0;
static VkImageView s_rt_view = 0;
static VkBuffer s_readback_buf = 0;
static VkDeviceMemory s_readback_mem = 0;
static void* s_readback_mapped = nullptr;
static VkImage s_rt_images[2]{};
static VkDeviceMemory s_rt_mems[2]{};
static VkImageView s_rt_views[2]{};
static VkBuffer s_readback_bufs[2]{};
static VkDeviceMemory s_readback_mems[2]{};
static void* s_readback_mappeds[2]{};
static bool s_rt_init_layouts[2]{};
static bool s_rb_need_inval = false;
static VkResult (*pInvalMapped)(VkDevice, uint32_t, const void*) = nullptr;

typedef uint64_t VkSurfaceKHR;
typedef uint64_t VkSwapchainKHR;
typedef uint64_t VkSemaphore;
struct VkExtent2D { uint32_t width, height; };
struct VkAndroidSurfaceCreateInfoKHR { uint32_t sType; const void* pNext; uint32_t flags; ANativeWindow* window; };
struct VkSurfaceCapabilitiesKHR {
    uint32_t minImageCount, maxImageCount;
    VkExtent2D currentExtent, minImageExtent, maxImageExtent;
    uint32_t maxImageArrayLayers, supportedTransforms, currentTransform;
    uint32_t supportedCompositeAlpha, supportedUsageFlags;
};
struct VkSurfaceFormatKHR { uint32_t format, colorSpace; };
struct VkSwapchainCreateInfoKHR {
    uint32_t sType; const void* pNext; uint32_t flags;
    VkSurfaceKHR surface;
    uint32_t minImageCount, imageFormat, imageColorSpace;
    VkExtent2D imageExtent;
    uint32_t imageArrayLayers, imageUsage, imageSharingMode, queueFamilyIndexCount;
    const uint32_t* pQueueFamilyIndices;
    uint32_t preTransform, compositeAlpha, presentMode, clipped;
    VkSwapchainKHR oldSwapchain;
};
struct VkPresentInfoKHR {
    uint32_t sType; const void* pNext;
    uint32_t waitSemaphoreCount; const VkSemaphore* pWaitSemaphores;
    uint32_t swapchainCount; const VkSwapchainKHR* pSwapchains;
    const uint32_t* pImageIndices; VkResult* pResults;
};

static ANativeWindow* s_pending_win = nullptr;
static ANativeWindow* s_bound_win = nullptr;
static bool s_swap_dirty = false;
static VkSurfaceKHR s_vk_surface = 0;
static VkSwapchainKHR s_swapchain = 0;
static uint32_t s_swap_fmt = 37; // VK_FORMAT_R8G8B8A8_UNORM
static std::vector<VkImage> s_swap_imgs;
static std::vector<VkImageView> s_swap_views;
static std::vector<uint64_t> s_swap_fbs;
static std::vector<VkSemaphore> s_pres_sems;
static VkSemaphore s_acq_sems[2]{};

static VkResult (*pCreateAndroidSurfaceKHR)(VkInstance, const VkAndroidSurfaceCreateInfoKHR*, const void*, VkSurfaceKHR*) = nullptr;
static void (*pDestroySurfaceKHR)(VkInstance, VkSurfaceKHR, const void*) = nullptr;
static VkResult (*pGetPhysSurfCapsKHR)(VkPhysicalDevice, VkSurfaceKHR, VkSurfaceCapabilitiesKHR*) = nullptr;
static VkResult (*pGetPhysSurfFmtsKHR)(VkPhysicalDevice, VkSurfaceKHR, uint32_t*, VkSurfaceFormatKHR*) = nullptr;
static VkResult (*pCreateSwapchainKHR)(VkDevice, const VkSwapchainCreateInfoKHR*, const void*, VkSwapchainKHR*) = nullptr;
static void (*pDestroySwapchainKHR)(VkDevice, VkSwapchainKHR, const void*) = nullptr;
static VkResult (*pGetSwapchainImagesKHR)(VkDevice, VkSwapchainKHR, uint32_t*, VkImage*) = nullptr;
static VkResult (*pAcquireNextImageKHR)(VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t*) = nullptr;
static VkResult (*pQueuePresentKHR)(VkQueue, const VkPresentInfoKHR*) = nullptr;
static VkResult (*pCreateSemaphore)(VkDevice, const void*, const void*, VkSemaphore*) = nullptr;
static void (*pDestroySemaphore)(VkDevice, VkSemaphore, const void*) = nullptr;
static void (*pDestroyImageView)(VkDevice, VkImageView, const void*) = nullptr;
static void (*pDestroyFramebuffer)(VkDevice, uint64_t, const void*) = nullptr;
static VkResult (*pDeviceWaitIdle)(VkDevice) = nullptr;

static uint64_t s_swap_blend_mod = 0;
static uint64_t s_swap_blend_rp = 0;
static uint64_t s_swap_blend_pipe = 0;
static VkBuffer s_fs_quad_vb = 0;
static VkDeviceMemory s_fs_quad_mem = 0;
static std::unordered_map<VkImageView, uint64_t> s_ui_blend_dsets;


static uint32_t find_mem_type(const VkPhysicalDeviceMemoryPropertiesRaw& mp, uint32_t type_bits, VkFlags req_flags) {
    for (uint32_t i = 0; i < mp.memoryTypeCount && i < 32; i++) {
        if ((type_bits & (1u << i)) && ((mp.memoryTypes[i].propertyFlags & req_flags) == req_flags)) {
            return i;
        }
    }
    return UINT32_MAX;
}

bool init() {
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    if (s_vk_init_tried) return s_vk_ready;
    s_vk_init_tried = true;

    s_vk_lib = dlopen("/system/lib64/libvulkan.so", RTLD_NOW);
    if (!s_vk_lib) {
        LOGW("[NVN-VK] Failed to dlopen /system/lib64/libvulkan.so: %s", dlerror());
        return false;
    }

    typedef void* (*PFN_vkGetInstanceProcAddr)(VkInstance, const char*);
    typedef void* (*PFN_vkGetDeviceProcAddr)(VkDevice, const char*);
    auto pGetInstProc = (PFN_vkGetInstanceProcAddr)dlsym(s_vk_lib, "vkGetInstanceProcAddr");
    auto pGetDevProc = (PFN_vkGetDeviceProcAddr)dlsym(s_vk_lib, "vkGetDeviceProcAddr");
    if (!pGetInstProc || !pGetDevProc) {
        LOGW("[NVN-VK] Missing vkGetInstanceProcAddr/vkGetDeviceProcAddr");
        return false;
    }

    typedef VkResult (*PFN_vkCreateInstance)(const VkInstanceCreateInfo*, const void*, VkInstance*);
    typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t*, VkPhysicalDevice*);
    typedef void (*PFN_vkGetPhysicalDeviceProperties)(VkPhysicalDevice, VkPhysicalDevicePropertiesRaw*);
    typedef void (*PFN_vkGetPhysicalDeviceQueueFamilyProperties)(VkPhysicalDevice, uint32_t*, VkQueueFamilyPropertiesRaw*);
    typedef void (*PFN_vkGetPhysicalDeviceMemoryProperties)(VkPhysicalDevice, VkPhysicalDeviceMemoryPropertiesRaw*);
    typedef VkResult (*PFN_vkCreateDevice)(VkPhysicalDevice, const VkDeviceCreateInfo*, const void*, VkDevice*);

    auto pCreateInstance = (PFN_vkCreateInstance)pGetInstProc(nullptr, "vkCreateInstance");
    if (!pCreateInstance) return false;

    VkApplicationInfo app{};
    app.sType = 0;
    app.pApplicationName = "ac2port";
    app.applicationVersion = 1;
    app.pEngineName = "nvn_vk";
    app.engineVersion = 1;
    app.apiVersion = (1u << 22) | (3u << 12); // Vulkan 1.3

    const char* inst_exts[2] = { "VK_KHR_surface", "VK_KHR_android_surface" };
    VkInstanceCreateInfo ici{};
    ici.sType = 1;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = inst_exts;

    VkResult rc = pCreateInstance(&ici, nullptr, &s_instance);
    if (rc != 0 || !s_instance) {
        LOGW("[NVN-VK] vkCreateInstance failed: rc=%d", rc);
        return false;
    }

    auto pEnumPhys = (PFN_vkEnumeratePhysicalDevices)pGetInstProc(s_instance, "vkEnumeratePhysicalDevices");
    auto pGetProps = (PFN_vkGetPhysicalDeviceProperties)pGetInstProc(s_instance, "vkGetPhysicalDeviceProperties");
    auto pGetQFP = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)pGetInstProc(s_instance, "vkGetPhysicalDeviceQueueFamilyProperties");
    auto pGetMemProps = (PFN_vkGetPhysicalDeviceMemoryProperties)pGetInstProc(s_instance, "vkGetPhysicalDeviceMemoryProperties");
    auto pCreateDevice = (PFN_vkCreateDevice)pGetInstProc(s_instance, "vkCreateDevice");

    uint32_t dev_cnt = 0;
    pEnumPhys(s_instance, &dev_cnt, nullptr);
    if (dev_cnt == 0) {
        LOGW("[NVN-VK] No Vulkan physical devices found");
        return false;
    }
    std::vector<VkPhysicalDevice> devs(dev_cnt);
    pEnumPhys(s_instance, &dev_cnt, devs.data());
    s_phys_dev = devs[0];

    VkPhysicalDevicePropertiesRaw props{};
    pGetProps(s_phys_dev, &props);

    uint32_t qf_cnt = 0;
    pGetQFP(s_phys_dev, &qf_cnt, nullptr);
    std::vector<VkQueueFamilyPropertiesRaw> qfs(qf_cnt);
    pGetQFP(s_phys_dev, &qf_cnt, qfs.data());
    bool found_qf = false;
    for (uint32_t i = 0; i < qf_cnt; i++) {
        if ((qfs[i].queueFlags & 0x3u) == 0x3u) { // GRAPHICS | COMPUTE
            s_queue_family = i;
            found_qf = true;
            break;
        }
    }
    if (!found_qf) s_queue_family = 0;
    if (s_queue_family < qf_cnt) s_ts_valid_bits = qfs[s_queue_family].timestampValidBits;

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = 2;
    qci.queueFamilyIndex = s_queue_family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;

    const char* dev_exts[1] = { "VK_KHR_swapchain" };
    VkDeviceCreateInfo dci{};
    dci.sType = 3;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = dev_exts;

    rc = pCreateDevice(s_phys_dev, &dci, nullptr, &s_device);
    if (rc != 0 || !s_device) {
        LOGW("[NVN-VK] vkCreateDevice failed: rc=%d", rc);
        return false;
    }

    typedef void (*PFN_vkGetDeviceQueue)(VkDevice, uint32_t, uint32_t, VkQueue*);
    typedef VkResult (*PFN_vkCreateCommandPool)(VkDevice, const VkCommandPoolCreateInfo*, const void*, VkCommandPool*);
    typedef VkResult (*PFN_vkAllocateCommandBuffers)(VkDevice, const VkCommandBufferAllocateInfo*, VkCommandBuffer*);
    typedef VkResult (*PFN_vkCreateFence)(VkDevice, const VkFenceCreateInfo*, const void*, VkFence*);
    typedef VkResult (*PFN_vkCreateImage)(VkDevice, const VkImageCreateInfo*, const void*, VkImage*);
    typedef void (*PFN_vkGetImageMemoryRequirements)(VkDevice, VkImage, VkMemoryRequirements*);
    typedef VkResult (*PFN_vkAllocateMemory)(VkDevice, const VkMemoryAllocateInfo*, const void*, VkDeviceMemory*);
    typedef VkResult (*PFN_vkBindImageMemory)(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize);
    typedef VkResult (*PFN_vkCreateImageView)(VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*);
    typedef VkResult (*PFN_vkCreateBuffer)(VkDevice, const VkBufferCreateInfo*, const void*, VkBuffer*);
    typedef void (*PFN_vkGetBufferMemoryRequirements)(VkDevice, VkBuffer, VkMemoryRequirements*);
    typedef VkResult (*PFN_vkBindBufferMemory)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
    typedef VkResult (*PFN_vkMapMemory)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void**);

    auto pGetQueue = (PFN_vkGetDeviceQueue)pGetDevProc(s_device, "vkGetDeviceQueue");
    auto pCreateCmdPool = (PFN_vkCreateCommandPool)pGetDevProc(s_device, "vkCreateCommandPool");
    auto pAllocCmdBufs = (PFN_vkAllocateCommandBuffers)pGetDevProc(s_device, "vkAllocateCommandBuffers");
    auto pCreateFence = (PFN_vkCreateFence)pGetDevProc(s_device, "vkCreateFence");
    auto pCreateImage = (PFN_vkCreateImage)pGetDevProc(s_device, "vkCreateImage");
    auto pGetImgMemReq = (PFN_vkGetImageMemoryRequirements)pGetDevProc(s_device, "vkGetImageMemoryRequirements");
    auto pAllocMem = (PFN_vkAllocateMemory)pGetDevProc(s_device, "vkAllocateMemory");
    auto pBindImgMem = (PFN_vkBindImageMemory)pGetDevProc(s_device, "vkBindImageMemory");
    auto pCreateImageView = (PFN_vkCreateImageView)pGetDevProc(s_device, "vkCreateImageView");
    auto pCreateBuffer = (PFN_vkCreateBuffer)pGetDevProc(s_device, "vkCreateBuffer");
    auto pGetBufMemReq = (PFN_vkGetBufferMemoryRequirements)pGetDevProc(s_device, "vkGetBufferMemoryRequirements");
    auto pBindBufMem = (PFN_vkBindBufferMemory)pGetDevProc(s_device, "vkBindBufferMemory");
    auto pMapMem = (PFN_vkMapMemory)pGetDevProc(s_device, "vkMapMemory");

    pGetQueue(s_device, s_queue_family, 0, &s_queue);

    VkCommandPoolCreateInfo cpci{};
    cpci.sType = 39;
    cpci.flags = 0x2; // VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT
    cpci.queueFamilyIndex = s_queue_family;
    if (pCreateCmdPool(s_device, &cpci, nullptr, &s_cmd_pool) != 0) return false;

    VkCommandBufferAllocateInfo cbai{};
    cbai.sType = 40;
    cbai.commandPool = s_cmd_pool;
    cbai.level = 0; // PRIMARY
    cbai.commandBufferCount = 2;
    if (pAllocCmdBufs(s_device, &cbai, s_cmd_bufs) != 0) return false;
    s_cmd_buf = s_cmd_bufs[0];

    VkFenceCreateInfo fci{};
    fci.sType = 8;
    for (int si = 0; si < 2; si++) {
        if (pCreateFence(s_device, &fci, nullptr, &s_fences[si]) != 0) return false;
    }
    s_fence = s_fences[0];

    VkPhysicalDeviceMemoryPropertiesRaw mem_props{};
    pGetMemProps(s_phys_dev, &mem_props);

    // Create 1280x720 RGBA8 offscreen render target image
    VkImageCreateInfo img_ci{};
    img_ci.sType = 14;
    img_ci.imageType = 1; // 2D
    img_ci.format = 37;   // VK_FORMAT_R8G8B8A8_UNORM
    img_ci.extent = {1280, 720, 1};
    img_ci.mipLevels = 1;
    img_ci.arrayLayers = 1;
    img_ci.samples = 1;
    img_ci.tiling = 0;    // OPTIMAL
    img_ci.usage = 0x17;  // TRANSFER_SRC | TRANSFER_DST | SAMPLED | COLOR_ATTACHMENT
    img_ci.sharingMode = 0;
    img_ci.initialLayout = 0;
    uint32_t rb_flags = 0xE, host_mem_idx = UINT32_MAX;
    for (int si = 0; si < 2; si++) {
        if (pCreateImage(s_device, &img_ci, nullptr, &s_rt_images[si]) != 0) return false;
        VkMemoryRequirements img_req{};
        pGetImgMemReq(s_device, s_rt_images[si], &img_req);
        uint32_t dev_mem_idx = find_mem_type(mem_props, img_req.memoryTypeBits, 0x1);
        if (dev_mem_idx == UINT32_MAX) dev_mem_idx = find_mem_type(mem_props, img_req.memoryTypeBits, 0);
        VkMemoryAllocateInfo img_mai{5, nullptr, img_req.size, dev_mem_idx};
        if (pAllocMem(s_device, &img_mai, nullptr, &s_rt_mems[si]) != 0) return false;
        if (pBindImgMem(s_device, s_rt_images[si], s_rt_mems[si], 0) != 0) return false;

        VkImageViewCreateInfo ivci{};
        ivci.sType = 15;
        ivci.image = s_rt_images[si];
        ivci.viewType = 1;
        ivci.format = 37;
        ivci.subresourceRange = {1, 0, 1, 0, 1};
        if (pCreateImageView(s_device, &ivci, nullptr, &s_rt_views[si]) != 0) return false;

        VkBufferCreateInfo bci{};
        bci.sType = 12;
        bci.size = 1280ULL * 720ULL * 4ULL * 2ULL;
        bci.usage = 0x3;
        bci.sharingMode = 0;
        if (pCreateBuffer(s_device, &bci, nullptr, &s_readback_bufs[si]) != 0) return false;

        VkMemoryRequirements buf_req{};
        pGetBufMemReq(s_device, s_readback_bufs[si], &buf_req);
        host_mem_idx = find_mem_type(mem_props, buf_req.memoryTypeBits, 0xE);
        if (host_mem_idx == UINT32_MAX) {
            host_mem_idx = find_mem_type(mem_props, buf_req.memoryTypeBits, 0xA);
            if (host_mem_idx != UINT32_MAX) { s_rb_need_inval = true; rb_flags = 0xA; }
        }
        if (host_mem_idx == UINT32_MAX) { host_mem_idx = find_mem_type(mem_props, buf_req.memoryTypeBits, 0x6); rb_flags = 0x6; }
        if (host_mem_idx == UINT32_MAX) { host_mem_idx = find_mem_type(mem_props, buf_req.memoryTypeBits, 0x2); rb_flags = 0x2; }
        VkMemoryAllocateInfo buf_mai{5, nullptr, buf_req.size, host_mem_idx};
        if (pAllocMem(s_device, &buf_mai, nullptr, &s_readback_mems[si]) != 0) return false;
        if (pBindBufMem(s_device, s_readback_bufs[si], s_readback_mems[si], 0) != 0) return false;
        if (pMapMem(s_device, s_readback_mems[si], 0, buf_req.size, 0, &s_readback_mappeds[si]) != 0) return false;
    }
    s_rt_image = s_rt_images[0]; s_rt_mem = s_rt_mems[0]; s_rt_view = s_rt_views[0];
    s_readback_buf = s_readback_bufs[0]; s_readback_mem = s_readback_mems[0]; s_readback_mapped = s_readback_mappeds[0];

    pCreateAndroidSurfaceKHR = (decltype(pCreateAndroidSurfaceKHR))pGetInstProc(s_instance, "vkCreateAndroidSurfaceKHR");
    pDestroySurfaceKHR = (decltype(pDestroySurfaceKHR))pGetInstProc(s_instance, "vkDestroySurfaceKHR");
    pGetPhysSurfCapsKHR = (decltype(pGetPhysSurfCapsKHR))pGetInstProc(s_instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    pGetPhysSurfFmtsKHR = (decltype(pGetPhysSurfFmtsKHR))pGetInstProc(s_instance, "vkGetPhysicalDeviceSurfaceFormatsKHR");
    pCreateSwapchainKHR = (decltype(pCreateSwapchainKHR))pGetDevProc(s_device, "vkCreateSwapchainKHR");
    pDestroySwapchainKHR = (decltype(pDestroySwapchainKHR))pGetDevProc(s_device, "vkDestroySwapchainKHR");
    pGetSwapchainImagesKHR = (decltype(pGetSwapchainImagesKHR))pGetDevProc(s_device, "vkGetSwapchainImagesKHR");
    pAcquireNextImageKHR = (decltype(pAcquireNextImageKHR))pGetDevProc(s_device, "vkAcquireNextImageKHR");
    pQueuePresentKHR = (decltype(pQueuePresentKHR))pGetDevProc(s_device, "vkQueuePresentKHR");
    pCreateSemaphore = (decltype(pCreateSemaphore))pGetDevProc(s_device, "vkCreateSemaphore");
    pDestroySemaphore = (decltype(pDestroySemaphore))pGetDevProc(s_device, "vkDestroySemaphore");
    pDestroyImageView = (decltype(pDestroyImageView))pGetDevProc(s_device, "vkDestroyImageView");
    pDestroyFramebuffer = (decltype(pDestroyFramebuffer))pGetDevProc(s_device, "vkDestroyFramebuffer");
    pDeviceWaitIdle = (decltype(pDeviceWaitIdle))pGetDevProc(s_device, "vkDeviceWaitIdle");
    if (pCreateSemaphore) {
        struct { uint32_t s; const void* p; uint32_t f; } smci{9, nullptr, 0};
        pCreateSemaphore(s_device, &smci, nullptr, &s_acq_sems[0]);
        pCreateSemaphore(s_device, &smci, nullptr, &s_acq_sems[1]);
    }
    s_vk_ready = true;
    LOGI("[NVN-VK-MEM] readback mem_idx=%u flags=0x%x inval=%d", host_mem_idx, rb_flags, s_rb_need_inval ? 1 : 0);
    LOGI("[NVN-VK] >>> Vulkan 1.3 Backend READY on '%s' (api=%u.%u.%u, qf=%u, rt_img=0x%llx, readback=%p) <<<",
         props.deviceName, props.apiVersion >> 22, (props.apiVersion >> 12) & 0x3ff, props.apiVersion & 0xfff,
         s_queue_family, (unsigned long long)s_rt_image, s_readback_mapped);
    return true;
}

// Extra persistent Vulkan staging + upload image + PFN pointers for live Mali blit
static VkBuffer s_up_buf = 0;
static VkDeviceMemory s_up_mem = 0;
static void* s_up_mapped = nullptr;
static VkImage s_up_img = 0;
static VkDeviceMemory s_up_img_mem = 0;
static int s_up_w = 0, s_up_h = 0;
static bool s_rt_init_layout = false;

static void (*pBeginCB)(VkCommandBuffer, const void*) = nullptr;
static VkResult (*pEndCB)(VkCommandBuffer) = nullptr;
static VkResult (*pResetCB)(VkCommandBuffer, VkFlags) = nullptr;
static void (*pCmdBarrier)(VkCommandBuffer, uint32_t, uint32_t, uint32_t, uint32_t, const void*, uint32_t, const void*, uint32_t, const void*) = nullptr;
static void (*pCmdCopyBufToImg)(VkCommandBuffer, VkBuffer, VkImage, uint32_t, uint32_t, const void*) = nullptr;
static void (*pCmdBlitImg)(VkCommandBuffer, VkImage, uint32_t, VkImage, uint32_t, uint32_t, const void*, uint32_t) = nullptr;
static void (*pCmdCopyImgToBuf)(VkCommandBuffer, VkImage, uint32_t, VkBuffer, uint32_t, const void*) = nullptr;
static VkResult (*pQueueSubmit)(VkQueue, uint32_t, const void*, VkFence) = nullptr;
static VkResult (*pWaitFences)(VkDevice, uint32_t, const VkFence*, uint32_t, uint64_t) = nullptr;
static VkResult (*pResetFences)(VkDevice, uint32_t, const VkFence*) = nullptr;
static VkResult (*pCreateBuf2)(VkDevice, const VkBufferCreateInfo*, const void*, VkBuffer*) = nullptr;
static void (*pGetBufReq2)(VkDevice, VkBuffer, VkMemoryRequirements*) = nullptr;
static VkResult (*pCreateImg2)(VkDevice, const VkImageCreateInfo*, const void*, VkImage*) = nullptr;
static void (*pGetImgReq2)(VkDevice, VkImage, VkMemoryRequirements*) = nullptr;
static VkResult (*pAllocMem2)(VkDevice, const VkMemoryAllocateInfo*, const void*, VkDeviceMemory*) = nullptr;
static VkResult (*pBindBuf2)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize) = nullptr;
static VkResult (*pBindImg2)(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize) = nullptr;
static VkResult (*pMapMem2)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void**) = nullptr;
static VkPhysicalDeviceMemoryPropertiesRaw s_mem_props{};
static void (*pGetDevProcSaved)(VkDevice, const char*) = nullptr;

static bool ensure_upload_res(int w, int h) {
    if (s_up_img && s_up_w == w && s_up_h == h) return true;
    typedef void* (*PFN_gdpa)(VkDevice, const char*);
    auto gdpa = (PFN_gdpa)dlsym(s_vk_lib, "vkGetDeviceProcAddr");
    if (!pCreateBuf2) {
        pBeginCB = (decltype(pBeginCB))gdpa(s_device, "vkBeginCommandBuffer");
        pEndCB = (decltype(pEndCB))gdpa(s_device, "vkEndCommandBuffer");
        pResetCB = (decltype(pResetCB))gdpa(s_device, "vkResetCommandBuffer");
        pCmdBarrier = (decltype(pCmdBarrier))gdpa(s_device, "vkCmdPipelineBarrier");
        pCmdCopyBufToImg = (decltype(pCmdCopyBufToImg))gdpa(s_device, "vkCmdCopyBufferToImage");
        pCmdBlitImg = (decltype(pCmdBlitImg))gdpa(s_device, "vkCmdBlitImage");
        pCmdCopyImgToBuf = (decltype(pCmdCopyImgToBuf))gdpa(s_device, "vkCmdCopyImageToBuffer");
        pQueueSubmit = (decltype(pQueueSubmit))gdpa(s_device, "vkQueueSubmit");
        pWaitFences = (decltype(pWaitFences))gdpa(s_device, "vkWaitForFences");
        pResetFences = (decltype(pResetFences))gdpa(s_device, "vkResetFences");
        pCreateBuf2 = (decltype(pCreateBuf2))gdpa(s_device, "vkCreateBuffer");
        pGetBufReq2 = (decltype(pGetBufReq2))gdpa(s_device, "vkGetBufferMemoryRequirements");
        pCreateImg2 = (decltype(pCreateImg2))gdpa(s_device, "vkCreateImage");
        pGetImgReq2 = (decltype(pGetImgReq2))gdpa(s_device, "vkGetImageMemoryRequirements");
        pAllocMem2 = (decltype(pAllocMem2))gdpa(s_device, "vkAllocateMemory");
        pBindBuf2 = (decltype(pBindBuf2))gdpa(s_device, "vkBindBufferMemory");
        pBindImg2 = (decltype(pBindImg2))gdpa(s_device, "vkBindImageMemory");
        pMapMem2 = (decltype(pMapMem2))gdpa(s_device, "vkMapMemory");
        typedef void (*PFN_gmp)(VkPhysicalDevice, VkPhysicalDeviceMemoryPropertiesRaw*);
        auto pGetInst = (void* (*)(VkInstance, const char*))dlsym(s_vk_lib, "vkGetInstanceProcAddr");
        auto gmp = (PFN_gmp)pGetInst(s_instance, "vkGetPhysicalDeviceMemoryProperties");
        gmp(s_phys_dev, &s_mem_props);
    }
    if (!s_up_buf) {
        VkBufferCreateInfo bci{12, nullptr, 0, 4096ULL * 2048ULL * 4ULL, 0x3, 0, 0, nullptr};
        if (pCreateBuf2(s_device, &bci, nullptr, &s_up_buf) != 0) return false;
        VkMemoryRequirements req{};
        pGetBufReq2(s_device, s_up_buf, &req);
        uint32_t mti = find_mem_type(s_mem_props, req.memoryTypeBits, 0x6);
        VkMemoryAllocateInfo mai{5, nullptr, req.size, mti};
        if (pAllocMem2(s_device, &mai, nullptr, &s_up_mem) != 0) return false;
        if (pBindBuf2(s_device, s_up_buf, s_up_mem, 0) != 0) return false;
        if (pMapMem2(s_device, s_up_mem, 0, req.size, 0, &s_up_mapped) != 0) return false;
    }
    VkImageCreateInfo ici{14, nullptr, 0, 1, 37, {(uint32_t)w, (uint32_t)h, 1}, 1, 1, 1, 0, 0x3, 0, 0, nullptr, 0};
    if (pCreateImg2(s_device, &ici, nullptr, &s_up_img) != 0) return false;
    VkMemoryRequirements ireq{};
    pGetImgReq2(s_device, s_up_img, &ireq);
    uint32_t dmti = find_mem_type(s_mem_props, ireq.memoryTypeBits, 0x1);
    if (dmti == UINT32_MAX) dmti = find_mem_type(s_mem_props, ireq.memoryTypeBits, 0);
    VkMemoryAllocateInfo imai{5, nullptr, ireq.size, dmti};
    if (pAllocMem2(s_device, &imai, nullptr, &s_up_img_mem) != 0) return false;
    if (pBindImg2(s_device, s_up_img, s_up_img_mem, 0) != 0) return false;
    s_up_w = w; s_up_h = h;
    return true;
}

static bool ensure_swapchain_locked();
bool upload_and_present(const void* rgba_src, int src_w, int src_h, void* out_1280x720) {
    (void)out_1280x720;
    if (!s_vk_ready || !rgba_src || src_w <= 0 || src_h <= 0 || src_w > 4096 || src_h > 2048) return false;
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    if (!ensure_upload_res(src_w, src_h)) return false;
    if (!ensure_swapchain_locked() || !s_swapchain) return false;

    if (s_fence_submitted[0]) {
        pWaitFences(s_device, 1, &s_fences[0], 1, 5000000000ULL);
        s_fence_submitted[0] = false;
    }

    uint32_t sw_idx = 0;
    VkResult acq_rc = pAcquireNextImageKHR(s_device, s_swapchain, 1000000000ULL, s_acq_sems[0], 0, &sw_idx);
    if (acq_rc != 0 && acq_rc != 1000001003) {
        s_swap_dirty = true;
        return false;
    }
    VkImage sw_img = s_swap_imgs[sw_idx];

    memcpy(s_up_mapped, rgba_src, (size_t)src_w * (size_t)src_h * 4ULL);

    struct VkImgBarrier {
        uint32_t sType; const void* pNext;
        uint32_t srcAccess, dstAccess, oldLayout, newLayout, srcQF, dstQF;
        VkImage img; uint32_t aspect, baseMip, lvlCnt, baseLay, layCnt;
    };
    struct VkBufImgCopy {
        uint64_t bufOff; uint32_t rowLen, imgH;
        uint32_t aspect, mip, baseLay, layCnt;
        int32_t off[3]; uint32_t ext[3];
    };
    struct VkImgBlit {
        uint32_t sAsp, sMip, sBase, sLay; int32_t sOff[2][3];
        uint32_t dAsp, dMip, dBase, dLay; int32_t dOff[2][3];
    };
    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
    struct VkSubmitEx {
        uint32_t sType; const void* pNext; uint32_t wCnt; const VkSemaphore* pW; const uint32_t* pM;
        uint32_t cbCnt; const VkCommandBuffer* pCB; uint32_t sCnt; const VkSemaphore* pS;
    };

    pResetFences(s_device, 1, &s_fences[0]);
    pResetCB(s_cmd_bufs[0], 0);
    VkCBBegin bi{42, nullptr, 1, nullptr};
    pBeginCB(s_cmd_bufs[0], &bi);

    VkImgBarrier b1{45, nullptr, 0, 0x1000, 0, 7 /*TDST*/, ~0u, ~0u, s_up_img, 1, 0, 1, 0, 1};
    VkImgBarrier b2{45, nullptr, 0, 0x1000, 0, 7 /*TDST*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
    VkImgBarrier pre[2] = {b1, b2};
    pCmdBarrier(s_cmd_bufs[0], 0x1, 0x1000, 0, 0, nullptr, 0, nullptr, 2, pre);

    VkBufImgCopy bic{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {(uint32_t)src_w, (uint32_t)src_h, 1}};
    pCmdCopyBufToImg(s_cmd_bufs[0], s_up_buf, s_up_img, 7, 1, &bic);

    VkImgBarrier b3{45, nullptr, 0x1000, 0x800, 7, 6 /*TSRC*/, ~0u, ~0u, s_up_img, 1, 0, 1, 0, 1};
    pCmdBarrier(s_cmd_bufs[0], 0x1000, 0x1000, 0, 0, nullptr, 0, nullptr, 1, &b3);

    VkImgBlit blit{1,0,0,1, {{0,0,0},{src_w,src_h,1}}, 1,0,0,1, {{0,0,0},{1280,720,1}}};
    pCmdBlitImg(s_cmd_bufs[0], s_up_img, 6, sw_img, 7, 1, &blit, 1 /*LINEAR*/);

    VkImgBarrier b4{45, nullptr, 0x1000, 0, 7, 1000001002u /*PRESENT_SRC_KHR*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
    pCmdBarrier(s_cmd_bufs[0], 0x1000, 0x2000, 0, 0, nullptr, 0, nullptr, 1, &b4);
    pEndCB(s_cmd_bufs[0]);

    uint32_t wstage = 0x1000u;
    VkSubmitEx si{4, nullptr, 1, &s_acq_sems[0], &wstage, 1, &s_cmd_bufs[0], 1, &s_pres_sems[sw_idx]};
    VkResult rc = pQueueSubmit(s_queue, 1, &si, s_fences[0]);
    if (rc == 0) s_fence_submitted[0] = true;
    VkPresentInfoKHR pi{1000001001u, nullptr, 1, &s_pres_sems[sw_idx], 1, &s_swapchain, &sw_idx, nullptr};
    VkResult prc = pQueuePresentKHR(s_queue, &pi);
    if (prc != 0 && prc != 1000001003) s_swap_dirty = true;
    static int s_vk_pres_log = 0;
    if (s_vk_pres_log < 3) {
        LOGI("[NVN-VK] >>> Swapchain Video Present #%d (%dx%d -> 1280x720) rc=%d prc=%d <<<", s_vk_pres_log, src_w, src_h, rc, prc);
        s_vk_pres_log++;
    }
    return rc == 0;
}


// ============================================================
// Mali-G57 SPIR-V 1.0 Builder & Vulkan Graphics Pipeline
// ============================================================
typedef uint64_t VkShaderModule;
typedef uint64_t VkRenderPass;
typedef uint64_t VkFramebuffer;
typedef uint64_t VkDescriptorSetLayout;
typedef uint64_t VkPipelineLayout;
typedef uint64_t VkPipeline;
typedef uint64_t VkSampler;
typedef uint64_t VkDescriptorPool;
typedef uint64_t VkDescriptorSet;

static bool s_pipe_ready = false;
static VkRenderPass s_render_pass = 0;
static VkFramebuffer s_framebuffer = 0;
static VkDescriptorSetLayout s_dsl = 0;
static VkPipelineLayout s_pipe_layout = 0;
static VkPipeline s_pipe_tri = 0;
static VkPipeline s_pipe_strip = 0;
static VkImage s_depth_img = 0;
static VkDeviceMemory s_depth_mem = 0;
static VkImageView s_depth_view = 0;
static VkRenderPass s_3d_render_pass = 0;
static VkRenderPass s_ui_load_render_pass = 0;
static VkFramebuffer s_3d_framebuffer = 0;
static VkShaderModule s_3d_vs_mod = 0;
static VkPipeline s_pipe_3d_tri = 0;
static VkPipeline s_pipe_3d_variants[4][2][2] = {};
static VkBuffer s_3d_vb = 0;
static VkDeviceMemory s_3d_vb_mem = 0;
static void* s_3d_vb_mapped = nullptr;
static VkBuffer s_3d_ib = 0;
static VkDeviceMemory s_3d_ib_mem = 0;
static void* s_3d_ib_mapped = nullptr;
static const size_t DYN_3D_VB_BYTES = 16ULL * 1024ULL * 1024ULL;
static const size_t DYN_3D_IB_BYTES = 4ULL * 1024ULL * 1024ULL;
typedef void (*PFN_vkCmdBindIndexBuffer_raw)(VkCommandBuffer, VkBuffer, VkDeviceSize, uint32_t);
typedef void (*PFN_vkCmdDrawIndexed_raw)(VkCommandBuffer, uint32_t, uint32_t, uint32_t, int32_t, uint32_t);
static PFN_vkCmdBindIndexBuffer_raw pCmdBindIndexBuffer = nullptr;
static PFN_vkCmdDrawIndexed_raw pCmdDrawIndexed = nullptr;
static VkSampler s_sampler = 0;
static VkSampler s_repeat_sampler = 0;
static VkShaderModule s_vs_mod = 0;
static VkShaderModule s_fs_mod = 0;
static VkDescriptorPool s_desc_pool = 0;
static VkBuffer s_dyn_vb = 0;
static VkDeviceMemory s_dyn_vb_mem = 0;
static void* s_dyn_vb_mapped = nullptr;
static constexpr size_t DYN_VB_BYTES = 4ULL * 1024ULL * 1024ULL;
struct VkTexCacheEntry {
    uint64_t last_used_seq = 0;
    VkImage img = 0;
    VkDeviceMemory mem = 0;
    VkImageView view = 0;
    VkDescriptorSet dset = 0;
    int w = 0, h = 0;
    bool dirty = false;
};
static std::unordered_map<uint64_t, VkTexCacheEntry> s_vk_tex_cache;
static VkResult (*pCreateDescPool)(VkDevice, const void*, const void*, VkDescriptorPool*) = nullptr;
static VkResult (*pAllocDescSets)(VkDevice, const void*, VkDescriptorSet*) = nullptr;
static void (*pUpdateDescSets)(VkDevice, uint32_t, const void*, uint32_t, const void*) = nullptr;
static void (*pCmdBindDescSets)(VkCommandBuffer, uint32_t, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet*, uint32_t, const uint32_t*) = nullptr;
static void (*pCmdBindVertexBuffers)(VkCommandBuffer, uint32_t, uint32_t, const VkBuffer*, const VkDeviceSize*) = nullptr;

static VkResult (*pCreateShaderModule)(VkDevice, const void*, const void*, VkShaderModule*) = nullptr;
static void (*pDestroyShaderModule)(VkDevice, VkShaderModule, const void*) = nullptr;
static VkResult (*pCreateRenderPass)(VkDevice, const void*, const void*, VkRenderPass*) = nullptr;
static VkResult (*pCreateFramebuffer)(VkDevice, const void*, const void*, VkFramebuffer*) = nullptr;
static VkResult (*pCreateDSL)(VkDevice, const void*, const void*, VkDescriptorSetLayout*) = nullptr;
static VkResult (*pCreatePipeLayout)(VkDevice, const void*, const void*, VkPipelineLayout*) = nullptr;
static VkResult (*pCreateGraphicsPipelines)(VkDevice, uint64_t, uint32_t, const void*, const void*, VkPipeline*) = nullptr;
static VkResult (*pCreateSampler)(VkDevice, const void*, const void*, VkSampler*) = nullptr;
static void (*pCmdBeginRenderPass)(VkCommandBuffer, const void*, uint32_t) = nullptr;
static void (*pCmdEndRenderPass)(VkCommandBuffer) = nullptr;
static void (*pCmdBindPipeline)(VkCommandBuffer, uint32_t, VkPipeline) = nullptr;
static void (*pCmdSetViewport)(VkCommandBuffer, uint32_t, uint32_t, const void*) = nullptr;
static void (*pCmdSetScissor)(VkCommandBuffer, uint32_t, uint32_t, const void*) = nullptr;
static void (*pCmdDraw)(VkCommandBuffer, uint32_t, uint32_t, uint32_t, uint32_t) = nullptr;

struct SpvBuilder {
    std::vector<uint32_t> code;
    uint32_t next_id = 1;
    uint32_t alloc_id() { return next_id++; }
    void emit(uint16_t op, const std::vector<uint32_t>& args) {
        code.push_back((((uint32_t)args.size() + 1u) << 16) | (uint32_t)op);
        for (uint32_t a : args) code.push_back(a);
    }
    void emit_str(uint16_t op, const std::vector<uint32_t>& prefix, const char* s, const std::vector<uint32_t>& suffix) {
        std::vector<uint32_t> words = prefix;
        size_t len = strlen(s) + 1;
        size_t nwords = (len + 3) / 4;
        for (size_t i = 0; i < nwords; i++) {
            uint32_t w = 0;
            for (size_t b = 0; b < 4; b++) {
                size_t idx = i * 4 + b;
                if (idx < len) w |= ((uint32_t)(uint8_t)s[idx]) << (b * 8);
            }
            words.push_back(w);
        }
        for (uint32_t a : suffix) words.push_back(a);
        emit(op, words);
    }
    std::vector<uint32_t> finalize() const {
        std::vector<uint32_t> out = {0x07230203u, 0x00010000u, 0u, next_id, 0u};
        out.insert(out.end(), code.begin(), code.end());
        return out;
    }
};

static std::vector<uint32_t> build_ui_vs_spirv() {
    SpvBuilder spv;
    uint32_t id_main = spv.alloc_id();
    uint32_t id_gl_pos = spv.alloc_id();
    uint32_t id_in_pos = spv.alloc_id();
    uint32_t id_in_uv = spv.alloc_id();
    uint32_t id_in_col = spv.alloc_id();
    uint32_t id_out_uv = spv.alloc_id();
    uint32_t id_out_col = spv.alloc_id();
    uint32_t id_void = spv.alloc_id();
    uint32_t id_fn_void = spv.alloc_id();
    uint32_t id_f32 = spv.alloc_id();
    uint32_t id_v2f = spv.alloc_id();
    uint32_t id_v4f = spv.alloc_id();
    uint32_t id_ptr_out_v4f = spv.alloc_id();
    uint32_t id_ptr_in_v2f = spv.alloc_id();
    uint32_t id_ptr_in_v4f = spv.alloc_id();
    uint32_t id_ptr_out_v2f = spv.alloc_id();
    uint32_t id_c0 = spv.alloc_id();
    uint32_t id_c1 = spv.alloc_id();
    uint32_t id_lbl = spv.alloc_id();
    uint32_t id_p = spv.alloc_id();
    uint32_t id_px = spv.alloc_id();
    uint32_t id_py = spv.alloc_id();
    uint32_t id_pos4 = spv.alloc_id();
    uint32_t id_uv = spv.alloc_id();
    uint32_t id_col = spv.alloc_id();

    spv.emit(17, {1});
    spv.emit(14, {0, 1});
    spv.emit_str(15, {0, id_main}, "main", {id_gl_pos, id_in_pos, id_in_uv, id_in_col, id_out_uv, id_out_col});
    spv.emit(71, {id_gl_pos, 11, 0});
    spv.emit(71, {id_in_pos, 30, 0});
    spv.emit(71, {id_in_uv, 30, 1});
    spv.emit(71, {id_in_col, 30, 2});
    spv.emit(71, {id_out_uv, 30, 0});
    spv.emit(71, {id_out_col, 30, 1});
    spv.emit(19, {id_void});
    spv.emit(33, {id_fn_void, id_void});
    spv.emit(22, {id_f32, 32});
    spv.emit(23, {id_v2f, id_f32, 2});
    spv.emit(23, {id_v4f, id_f32, 4});
    spv.emit(32, {id_ptr_out_v4f, 3, id_v4f});
    spv.emit(32, {id_ptr_in_v2f, 1, id_v2f});
    spv.emit(32, {id_ptr_in_v4f, 1, id_v4f});
    spv.emit(32, {id_ptr_out_v2f, 3, id_v2f});
    spv.emit(43, {id_f32, id_c0, 0x00000000u});
    spv.emit(43, {id_f32, id_c1, 0x3f800000u});
    spv.emit(59, {id_ptr_out_v4f, id_gl_pos, 3});
    spv.emit(59, {id_ptr_in_v2f, id_in_pos, 1});
    spv.emit(59, {id_ptr_in_v2f, id_in_uv, 1});
    spv.emit(59, {id_ptr_in_v4f, id_in_col, 1});
    spv.emit(59, {id_ptr_out_v2f, id_out_uv, 3});
    spv.emit(59, {id_ptr_out_v4f, id_out_col, 3});
    spv.emit(54, {id_void, id_main, 0, id_fn_void});
    spv.emit(248, {id_lbl});
    spv.emit(61, {id_v2f, id_p, id_in_pos});
    spv.emit(81, {id_f32, id_px, id_p, 0});
    spv.emit(81, {id_f32, id_py, id_p, 1});
    spv.emit(80, {id_v4f, id_pos4, id_px, id_py, id_c0, id_c1});
    spv.emit(62, {id_gl_pos, id_pos4});
    spv.emit(61, {id_v2f, id_uv, id_in_uv});
    spv.emit(62, {id_out_uv, id_uv});
    spv.emit(61, {id_v4f, id_col, id_in_col});
    spv.emit(62, {id_out_col, id_col});
    spv.emit(253, {});
    spv.emit(56, {});
    return spv.finalize();
}

static std::vector<uint32_t> build_ui_fs_spirv() {
    SpvBuilder spv;
    uint32_t id_main = spv.alloc_id();
    uint32_t id_in_uv = spv.alloc_id();
    uint32_t id_in_col = spv.alloc_id();
    uint32_t id_out_col = spv.alloc_id();
    uint32_t id_utex = spv.alloc_id();
    uint32_t id_void = spv.alloc_id();
    uint32_t id_fn_void = spv.alloc_id();
    uint32_t id_f32 = spv.alloc_id();
    uint32_t id_v2f = spv.alloc_id();
    uint32_t id_v4f = spv.alloc_id();
    uint32_t id_img = spv.alloc_id();
    uint32_t id_simg = spv.alloc_id();
    uint32_t id_ptr_in_v2f = spv.alloc_id();
    uint32_t id_ptr_in_v4f = spv.alloc_id();
    uint32_t id_ptr_out_v4f = spv.alloc_id();
    uint32_t id_ptr_uc_simg = spv.alloc_id();
    uint32_t id_lbl = spv.alloc_id();
    uint32_t id_uv = spv.alloc_id();
    uint32_t id_vcol = spv.alloc_id();
    uint32_t id_tex = spv.alloc_id();
    uint32_t id_tcol = spv.alloc_id();
    uint32_t id_final = spv.alloc_id();
    uint32_t id_swiz = spv.alloc_id();

    spv.emit(17, {1});
    spv.emit(14, {0, 1});
    spv.emit_str(15, {4, id_main}, "main", {id_in_uv, id_in_col, id_out_col});
    spv.emit(16, {id_main, 7});
    spv.emit(71, {id_in_uv, 30, 0});
    spv.emit(71, {id_in_col, 30, 1});
    spv.emit(71, {id_out_col, 30, 0});
    spv.emit(71, {id_utex, 34, 0});
    spv.emit(71, {id_utex, 33, 0});
    spv.emit(19, {id_void});
    spv.emit(33, {id_fn_void, id_void});
    spv.emit(22, {id_f32, 32});
    spv.emit(23, {id_v2f, id_f32, 2});
    spv.emit(23, {id_v4f, id_f32, 4});
    spv.emit(25, {id_img, id_f32, 1, 0, 0, 0, 1, 0});
    spv.emit(27, {id_simg, id_img});
    spv.emit(32, {id_ptr_in_v2f, 1, id_v2f});
    spv.emit(32, {id_ptr_in_v4f, 1, id_v4f});
    spv.emit(32, {id_ptr_out_v4f, 3, id_v4f});
    spv.emit(32, {id_ptr_uc_simg, 0, id_simg});
    spv.emit(59, {id_ptr_in_v2f, id_in_uv, 1});
    spv.emit(59, {id_ptr_in_v4f, id_in_col, 1});
    spv.emit(59, {id_ptr_out_v4f, id_out_col, 3});
    spv.emit(59, {id_ptr_uc_simg, id_utex, 0});
    spv.emit(54, {id_void, id_main, 0, id_fn_void});
    spv.emit(248, {id_lbl});
    spv.emit(61, {id_v2f, id_uv, id_in_uv});
    spv.emit(61, {id_v4f, id_vcol, id_in_col});
    spv.emit(61, {id_simg, id_tex, id_utex});
    spv.emit(87, {id_v4f, id_tcol, id_tex, id_uv});
    spv.emit(133, {id_v4f, id_final, id_tcol, id_vcol}); // OpFMul
    spv.emit(79, {id_v4f, id_swiz, id_final, id_final, 2, 1, 0, 3}); // OpVectorShuffle BGRA
    spv.emit(62, {id_out_col, id_swiz});
    spv.emit(253, {});
    spv.emit(56, {});
    return spv.finalize();
}

static std::vector<uint32_t> build_3d_vs_spirv() {
    SpvBuilder spv;
    uint32_t id_main = spv.alloc_id();
    uint32_t id_gl_pos = spv.alloc_id();
    uint32_t id_in_pos = spv.alloc_id();
    uint32_t id_in_uv = spv.alloc_id();
    uint32_t id_in_col = spv.alloc_id();
    uint32_t id_out_uv = spv.alloc_id();
    uint32_t id_out_col = spv.alloc_id();
    uint32_t id_void = spv.alloc_id();
    uint32_t id_fn_void = spv.alloc_id();
    uint32_t id_f32 = spv.alloc_id();
    uint32_t id_v2f = spv.alloc_id();
    uint32_t id_v4f = spv.alloc_id();
    uint32_t id_ptr_out_v4f = spv.alloc_id();
    uint32_t id_ptr_in_v4f = spv.alloc_id();
    uint32_t id_ptr_in_v2f = spv.alloc_id();
    uint32_t id_ptr_out_v2f = spv.alloc_id();
    uint32_t id_lbl = spv.alloc_id();
    uint32_t id_p4 = spv.alloc_id();
    uint32_t id_uv = spv.alloc_id();
    uint32_t id_col = spv.alloc_id();

    spv.emit(17, {1});
    spv.emit(14, {0, 1});
    spv.emit_str(15, {0, id_main}, "main", {id_gl_pos, id_in_pos, id_in_uv, id_in_col, id_out_uv, id_out_col});
    spv.emit(71, {id_gl_pos, 11, 0});
    spv.emit(71, {id_in_pos, 30, 0});
    spv.emit(71, {id_in_uv, 30, 1});
    spv.emit(71, {id_in_col, 30, 2});
    spv.emit(71, {id_out_uv, 30, 0});
    spv.emit(71, {id_out_col, 30, 1});
    spv.emit(19, {id_void});
    spv.emit(33, {id_fn_void, id_void});
    spv.emit(22, {id_f32, 32});
    spv.emit(23, {id_v2f, id_f32, 2});
    spv.emit(23, {id_v4f, id_f32, 4});
    spv.emit(32, {id_ptr_out_v4f, 3, id_v4f});
    spv.emit(32, {id_ptr_in_v4f, 1, id_v4f});
    spv.emit(32, {id_ptr_in_v2f, 1, id_v2f});
    spv.emit(32, {id_ptr_out_v2f, 3, id_v2f});
    spv.emit(59, {id_ptr_out_v4f, id_gl_pos, 3});
    spv.emit(59, {id_ptr_in_v4f, id_in_pos, 1});
    spv.emit(59, {id_ptr_in_v2f, id_in_uv, 1});
    spv.emit(59, {id_ptr_in_v4f, id_in_col, 1});
    spv.emit(59, {id_ptr_out_v2f, id_out_uv, 3});
    spv.emit(59, {id_ptr_out_v4f, id_out_col, 3});
    spv.emit(54, {id_void, id_main, 0, id_fn_void});
    spv.emit(248, {id_lbl});
    spv.emit(61, {id_v4f, id_p4, id_in_pos});
    spv.emit(62, {id_gl_pos, id_p4});
    spv.emit(61, {id_v2f, id_uv, id_in_uv});
    spv.emit(62, {id_out_uv, id_uv});
    spv.emit(61, {id_v4f, id_col, id_in_col});
    spv.emit(62, {id_out_col, id_col});
    spv.emit(253, {});
    spv.emit(56, {});
    return spv.finalize();
}


static std::vector<uint32_t> build_swap_blend_fs_spirv() {
    SpvBuilder spv;
    uint32_t id_main = spv.alloc_id(), id_in_uv = spv.alloc_id(), id_in_col = spv.alloc_id(), id_out_col = spv.alloc_id();
    uint32_t id_utex = spv.alloc_id(), id_void = spv.alloc_id(), id_fn_void = spv.alloc_id();
    uint32_t id_f32 = spv.alloc_id(), id_v2f = spv.alloc_id(), id_v4f = spv.alloc_id();
    uint32_t id_img = spv.alloc_id(), id_simg = spv.alloc_id();
    uint32_t id_ptr_in_v2f = spv.alloc_id(), id_ptr_in_v4f = spv.alloc_id(), id_ptr_out_v4f = spv.alloc_id(), id_ptr_uc_simg = spv.alloc_id();
    uint32_t id_lbl = spv.alloc_id(), id_uv = spv.alloc_id(), id_vcol = spv.alloc_id(), id_tex = spv.alloc_id(), id_tcol = spv.alloc_id(), id_final = spv.alloc_id();
    spv.emit(17, {1}); spv.emit(14, {0, 1});
    spv.emit_str(15, {4, id_main}, "main", {id_in_uv, id_in_col, id_out_col});
    spv.emit(16, {id_main, 7});
    spv.emit(71, {id_in_uv, 30, 0}); spv.emit(71, {id_in_col, 30, 1}); spv.emit(71, {id_out_col, 30, 0});
    spv.emit(71, {id_utex, 34, 0}); spv.emit(71, {id_utex, 33, 0});
    spv.emit(19, {id_void}); spv.emit(33, {id_fn_void, id_void});
    spv.emit(22, {id_f32, 32}); spv.emit(23, {id_v2f, id_f32, 2}); spv.emit(23, {id_v4f, id_f32, 4});
    spv.emit(25, {id_img, id_f32, 1, 0, 0, 0, 1, 0}); spv.emit(27, {id_simg, id_img});
    spv.emit(32, {id_ptr_in_v2f, 1, id_v2f}); spv.emit(32, {id_ptr_in_v4f, 1, id_v4f});
    spv.emit(32, {id_ptr_out_v4f, 3, id_v4f}); spv.emit(32, {id_ptr_uc_simg, 0, id_simg});
    spv.emit(59, {id_ptr_in_v2f, id_in_uv, 1}); spv.emit(59, {id_ptr_in_v4f, id_in_col, 1});
    spv.emit(59, {id_ptr_out_v4f, id_out_col, 3}); spv.emit(59, {id_ptr_uc_simg, id_utex, 0});
    spv.emit(54, {id_void, id_main, 0, id_fn_void}); spv.emit(248, {id_lbl});
    spv.emit(61, {id_v2f, id_uv, id_in_uv}); spv.emit(61, {id_v4f, id_vcol, id_in_col});
    spv.emit(61, {id_simg, id_tex, id_utex}); spv.emit(87, {id_v4f, id_tcol, id_tex, id_uv});
    spv.emit(133, {id_v4f, id_final, id_tcol, id_vcol});
    spv.emit(62, {id_out_col, id_final});
    spv.emit(253, {}); spv.emit(56, {});
    return spv.finalize();
}

static void destroy_swapchain_locked() {
    if (s_device && pDeviceWaitIdle) pDeviceWaitIdle(s_device);
    if (s_device && pDestroyFramebuffer) {
        for (auto fb : s_swap_fbs) if (fb) pDestroyFramebuffer(s_device, fb, nullptr);
    }
    s_swap_fbs.clear();
    if (s_device && pDestroyImageView) {
        for (auto v : s_swap_views) if (v) pDestroyImageView(s_device, v, nullptr);
    }
    s_swap_views.clear();
    if (s_device && pDestroySemaphore) {
        for (auto s : s_pres_sems) if (s) pDestroySemaphore(s_device, s, nullptr);
    }
    s_pres_sems.clear();
    s_swap_imgs.clear();
    if (s_swapchain && s_device && pDestroySwapchainKHR) {
        pDestroySwapchainKHR(s_device, s_swapchain, nullptr);
        s_swapchain = 0;
    }
    if (s_vk_surface && s_instance && pDestroySurfaceKHR) {
        pDestroySurfaceKHR(s_instance, s_vk_surface, nullptr);
        s_vk_surface = 0;
    }
    s_bound_win = nullptr;
}

static void ensure_swap_blend_resources_locked() {
    if (!s_pipe_ready || !s_swapchain || !pCreateShaderModule || !pCreateRenderPass || !pCreateGraphicsPipelines) return;
    if (!s_swap_blend_mod) {
        auto fs = build_swap_blend_fs_spirv();
        struct { uint32_t s; const void* p; VkFlags f; size_t sz; const uint32_t* code; } fsci{16, nullptr, 0, fs.size()*4, fs.data()};
        pCreateShaderModule(s_device, &fsci, nullptr, &s_swap_blend_mod);
    }
    if (!s_fs_quad_vb && pCreateBuf2 && pGetBufReq2 && pAllocMem2 && pBindBuf2 && pMapMem2) {
        const UiVertex quad[6] = {
            {-1.f, -1.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f},
            { 1.f, -1.f, 1.f, 0.f, 1.f, 1.f, 1.f, 1.f},
            { 1.f,  1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f},
            {-1.f, -1.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f},
            { 1.f,  1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f},
            {-1.f,  1.f, 0.f, 1.f, 1.f, 1.f, 1.f, 1.f},
        };
        VkBufferCreateInfo bci{12, nullptr, 0, sizeof(quad), 0x80, 0, 0, nullptr};
        if (pCreateBuf2(s_device, &bci, nullptr, &s_fs_quad_vb) == 0) {
            VkMemoryRequirements req{}; pGetBufReq2(s_device, s_fs_quad_vb, &req);
            uint32_t mti = find_mem_type(s_mem_props, req.memoryTypeBits, 0x6);
            VkMemoryAllocateInfo mai{5, nullptr, req.size, mti};
            void* mapped = nullptr;
            if (pAllocMem2(s_device, &mai, nullptr, &s_fs_quad_mem) == 0 &&
                pBindBuf2(s_device, s_fs_quad_vb, s_fs_quad_mem, 0) == 0 &&
                pMapMem2(s_device, s_fs_quad_mem, 0, sizeof(quad), 0, &mapped) == 0 && mapped) {
                memcpy(mapped, quad, sizeof(quad));
            }
        }
    }
    if (!s_swap_blend_rp) {
        struct { VkFlags f; uint32_t fmt, samp, load, store, sl, ss, il, fl; } att{0, s_swap_fmt, 1, 0 /*LOAD*/, 0 /*STORE*/, 2, 2, 2 /*COLOR_ATT*/, 2 /*COLOR_ATT*/};
        struct { uint32_t att, lay; } cref{0, 2};
        struct { VkFlags f; uint32_t bp, ic; const void* pi; uint32_t cc; const void* pc; const void* pr; const void* pd; uint32_t pc2; const void* pp; } sub{0, 0, 0, nullptr, 1, &cref, nullptr, nullptr, 0, nullptr};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t ac; const void* pa; uint32_t sc; const void* ps; uint32_t dc; const void* pd; } rpci{38, nullptr, 0, 1, &att, 1, &sub, 0, nullptr};
        pCreateRenderPass(s_device, &rpci, nullptr, &s_swap_blend_rp);
    }
    if (s_swap_blend_rp && !s_swap_blend_pipe && s_vs_mod && s_swap_blend_mod && s_pipe_layout) {
        struct { uint32_t s; const void* p; VkFlags f; uint32_t st; uint64_t mod; const char* nm; const void* sp; } stg[2] = {
            {18, nullptr, 0, 0x01, s_vs_mod, "main", nullptr},
            {18, nullptr, 0, 0x10, s_swap_blend_mod, "main", nullptr},
        };
        struct { uint32_t b, st, r; } vb{0, 32, 0};
        struct { uint32_t l, b, f, o; } va[3] = {{0,0,103,0},{1,0,103,8},{2,0,109,16}};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t bc; const void* pb; uint32_t ac; const void* pa; } vin{19, nullptr, 0, 1, &vb, 3, va};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t t, pr; } ia{20, nullptr, 0, 3, 0};
        struct { float x,y,w,h,md,xd; } vp{0,0,1280,720,0,1};
        struct { int32_t x,y; uint32_t w,h; } sc{0,0,1280,720};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t vc; const void* pv; uint32_t sc; const void* ps; } vps{22, nullptr, 0, 1, &vp, 1, &sc};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t dc, di, po, cu, fr, db; float cf, cc, cs, lw; } rast{23, nullptr, 0, 0,0,0,0,0,0, 0,0,0,1.0f};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t sa, se; float ms; const void* pm; uint32_t a2c, a2o; } ms{24, nullptr, 0, 1, 0, 1.0f, nullptr, 0, 0};
        struct { uint32_t en, sc, dc, co, sa, da, ao, m; } cbatt{1, 6, 7, 0, 1, 7, 0, 0xF};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t le, lo, ac; const void* pa; float bc[4]; } cb{26, nullptr, 0, 0, 0, 1, &cbatt, {0,0,0,0}};
        uint32_t dynS[2] = {0, 1};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t c; const uint32_t* pd; } dyn{27, nullptr, 0, 2, dynS};
        struct { uint32_t s; const void* p; VkFlags f; uint32_t sc; const void* ps; const void* pv; const void* pi; const void* pt; const void* pvp; const void* pr; const void* pm; const void* pds; const void* pcb; const void* pd; uint64_t pl, rp; uint32_t sp; uint64_t bp; int32_t bi; } gp{28, nullptr, 0, 2, stg, &vin, &ia, nullptr, &vps, &rast, &ms, nullptr, &cb, &dyn, s_pipe_layout, s_swap_blend_rp, 0, 0, -1};
        pCreateGraphicsPipelines(s_device, 0, 1, &gp, nullptr, &s_swap_blend_pipe);
    }
    if (s_swap_blend_rp && s_swap_fbs.empty() && !s_swap_views.empty() && pCreateFramebuffer) {
        s_swap_fbs.resize(s_swap_views.size(), 0);
        for (size_t i = 0; i < s_swap_views.size(); i++) {
            struct { uint32_t s; const void* p; VkFlags f; uint64_t rp; uint32_t ac; const VkImageView* pa; uint32_t w, h, l; } fci{37, nullptr, 0, s_swap_blend_rp, 1, &s_swap_views[i], 1280, 720, 1};
            pCreateFramebuffer(s_device, &fci, nullptr, &s_swap_fbs[i]);
        }
    }
}

static bool ensure_swapchain_locked() {
    if (!s_vk_ready || !s_device) return false;
    if (!s_swap_dirty && s_swapchain && s_bound_win == s_pending_win) {
        ensure_swap_blend_resources_locked();
        return true;
    }
    destroy_swapchain_locked();
    if (!s_pending_win || !pCreateAndroidSurfaceKHR || !pCreateSwapchainKHR) return false;

    VkAndroidSurfaceCreateInfoKHR asci{1000008000u, nullptr, 0, s_pending_win};
    if (pCreateAndroidSurfaceKHR(s_instance, &asci, nullptr, &s_vk_surface) != 0 || !s_vk_surface) {
        LOGW("[NVN-VK] vkCreateAndroidSurfaceKHR failed!");
        return false;
    }
    VkSurfaceCapabilitiesKHR caps{};
    if (pGetPhysSurfCapsKHR) pGetPhysSurfCapsKHR(s_phys_dev, s_vk_surface, &caps);
    uint32_t fc = 0;
    if (pGetPhysSurfFmtsKHR) pGetPhysSurfFmtsKHR(s_phys_dev, s_vk_surface, &fc, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fc);
    if (fc && pGetPhysSurfFmtsKHR) pGetPhysSurfFmtsKHR(s_phys_dev, s_vk_surface, &fc, fmts.data());
    uint32_t chosen_fmt = 37, chosen_cs = 0;
    bool found_rgba = false;
    for (auto& f : fmts) {
        if (f.format == 37) { chosen_fmt = f.format; chosen_cs = f.colorSpace; found_rgba = true; break; }
    }
    if (!found_rgba && fc > 0) { chosen_fmt = fmts[0].format; chosen_cs = fmts[0].colorSpace; }
    s_swap_fmt = chosen_fmt;

    uint32_t min_img = caps.minImageCount < 2 ? 2 : caps.minImageCount;
    if (caps.maxImageCount > 0 && min_img > caps.maxImageCount) min_img = caps.maxImageCount;
    uint32_t comp_alpha = (caps.supportedCompositeAlpha & 0x8u) ? 0x8u : 0x1u;

    VkSwapchainCreateInfoKHR swci{
        1000001000u, nullptr, 0, s_vk_surface, min_img, chosen_fmt, chosen_cs,
        {1280u, 720u}, 1, 0x12u /*COLOR_ATTACHMENT|TRANSFER_DST*/, 0, 0, nullptr,
        ((caps.supportedTransforms & 1u) ? 1u : (caps.currentTransform ? caps.currentTransform : 1u)), comp_alpha, 2 /*FIFO*/, 1, 0
    };
    VkResult rc = pCreateSwapchainKHR(s_device, &swci, nullptr, &s_swapchain);
    if (rc != 0 || !s_swapchain) {
        LOGW("[NVN-VK] vkCreateSwapchainKHR failed rc=%d", rc);
        destroy_swapchain_locked();
        return false;
    }

    uint32_t ic = 0;
    pGetSwapchainImagesKHR(s_device, s_swapchain, &ic, nullptr);
    s_swap_imgs.resize(ic);
    pGetSwapchainImagesKHR(s_device, s_swapchain, &ic, s_swap_imgs.data());
    s_swap_views.resize(ic, 0);
    s_pres_sems.resize(ic, 0);

    typedef VkResult (*PFN_civ)(VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*);
    auto pCIV = (PFN_civ)((void*(*)(VkDevice, const char*))dlsym(s_vk_lib, "vkGetDeviceProcAddr"))(s_device, "vkCreateImageView");
    for (uint32_t i = 0; i < ic; i++) {
        if (pCIV) {
            VkImageViewCreateInfo ivci{15, nullptr, 0, s_swap_imgs[i], 1, s_swap_fmt, {0,0,0,0}, {1, 0, 1, 0, 1}};
            pCIV(s_device, &ivci, nullptr, &s_swap_views[i]);
        }
        if (pCreateSemaphore) {
            struct { uint32_t s; const void* p; uint32_t f; } smci{9, nullptr, 0};
            pCreateSemaphore(s_device, &smci, nullptr, &s_pres_sems[i]);
        }
    }
    s_bound_win = s_pending_win;
    s_swap_dirty = false;
    ensure_swap_blend_resources_locked();
        LOGI("[NVN-VK-SWAP] Caps: curTrans=0x%x supTrans=0x%x curExt=(%u,%u) preTrans=%u",
         caps.currentTransform, caps.supportedTransforms,
         caps.currentExtent.width, caps.currentExtent.height,
         ((caps.supportedTransforms & 1u) ? 1u : (caps.currentTransform ? caps.currentTransform : 1u)));
    LOGI("[NVN-VK-SWAP] >>> Android VkSwapchainKHR READY (1280x720, fmt=%u, imgs=%u, win=%p) <<<",
         s_swap_fmt, ic, (void*)s_bound_win);
    return true;
}

void set_native_window(ANativeWindow* win) {
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    if (s_pending_win == win) return;
    if (s_pending_win) ANativeWindow_release(s_pending_win);
    s_pending_win = win;
    if (s_pending_win) ANativeWindow_acquire(s_pending_win);
    s_swap_dirty = true;
    if (!win && s_vk_ready) {
        destroy_swapchain_locked();
    }
}

bool init_graphics_pipeline() {
    if (!s_vk_ready) return false;
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    if (s_pipe_ready) return true;

    typedef void* (*PFN_gdpa)(VkDevice, const char*);
    auto gdpa = (PFN_gdpa)dlsym(s_vk_lib, "vkGetDeviceProcAddr");
    if (!gdpa) return false;

    pCreateShaderModule = (decltype(pCreateShaderModule))gdpa(s_device, "vkCreateShaderModule");
    pDestroyShaderModule = (decltype(pDestroyShaderModule))gdpa(s_device, "vkDestroyShaderModule");
    pCreateRenderPass = (decltype(pCreateRenderPass))gdpa(s_device, "vkCreateRenderPass");
    pCreateFramebuffer = (decltype(pCreateFramebuffer))gdpa(s_device, "vkCreateFramebuffer");
    pCreateDSL = (decltype(pCreateDSL))gdpa(s_device, "vkCreateDescriptorSetLayout");
    pCreatePipeLayout = (decltype(pCreatePipeLayout))gdpa(s_device, "vkCreatePipelineLayout");
    pCreateGraphicsPipelines = (decltype(pCreateGraphicsPipelines))gdpa(s_device, "vkCreateGraphicsPipelines");
    pCreateSampler = (decltype(pCreateSampler))gdpa(s_device, "vkCreateSampler");
    pCmdBeginRenderPass = (decltype(pCmdBeginRenderPass))gdpa(s_device, "vkCmdBeginRenderPass");
    pCmdEndRenderPass = (decltype(pCmdEndRenderPass))gdpa(s_device, "vkCmdEndRenderPass");
    pCmdBindPipeline = (decltype(pCmdBindPipeline))gdpa(s_device, "vkCmdBindPipeline");
    pCmdSetViewport = (decltype(pCmdSetViewport))gdpa(s_device, "vkCmdSetViewport");
    pCmdSetScissor = (decltype(pCmdSetScissor))gdpa(s_device, "vkCmdSetScissor");
    pCmdDraw = (decltype(pCmdDraw))gdpa(s_device, "vkCmdDraw");
    pCmdBindIndexBuffer = (decltype(pCmdBindIndexBuffer))gdpa(s_device, "vkCmdBindIndexBuffer");
    pCmdDrawIndexed = (decltype(pCmdDrawIndexed))gdpa(s_device, "vkCmdDrawIndexed");
    pCreateDescPool = (decltype(pCreateDescPool))gdpa(s_device, "vkCreateDescriptorPool");
    pAllocDescSets = (decltype(pAllocDescSets))gdpa(s_device, "vkAllocateDescriptorSets");
    pUpdateDescSets = (decltype(pUpdateDescSets))gdpa(s_device, "vkUpdateDescriptorSets");
    pCmdBindDescSets = (decltype(pCmdBindDescSets))gdpa(s_device, "vkCmdBindDescriptorSets");
    pCmdBindVertexBuffers = (decltype(pCmdBindVertexBuffers))gdpa(s_device, "vkCmdBindVertexBuffers");
    if (!pCreateBuf2) {
        pBeginCB = (decltype(pBeginCB))gdpa(s_device, "vkBeginCommandBuffer");
        pEndCB = (decltype(pEndCB))gdpa(s_device, "vkEndCommandBuffer");
        pResetCB = (decltype(pResetCB))gdpa(s_device, "vkResetCommandBuffer");
        pCmdBarrier = (decltype(pCmdBarrier))gdpa(s_device, "vkCmdPipelineBarrier");
        pCmdCopyBufToImg = (decltype(pCmdCopyBufToImg))gdpa(s_device, "vkCmdCopyBufferToImage");
        pCmdBlitImg = (decltype(pCmdBlitImg))gdpa(s_device, "vkCmdBlitImage");
        pCmdCopyImgToBuf = (decltype(pCmdCopyImgToBuf))gdpa(s_device, "vkCmdCopyImageToBuffer");
        pQueueSubmit = (decltype(pQueueSubmit))gdpa(s_device, "vkQueueSubmit");
        pWaitFences = (decltype(pWaitFences))gdpa(s_device, "vkWaitForFences");
        pResetFences = (decltype(pResetFences))gdpa(s_device, "vkResetFences");
        pCreateBuf2 = (decltype(pCreateBuf2))gdpa(s_device, "vkCreateBuffer");
        pGetBufReq2 = (decltype(pGetBufReq2))gdpa(s_device, "vkGetBufferMemoryRequirements");
        pCreateImg2 = (decltype(pCreateImg2))gdpa(s_device, "vkCreateImage");
        pGetImgReq2 = (decltype(pGetImgReq2))gdpa(s_device, "vkGetImageMemoryRequirements");
        pAllocMem2 = (decltype(pAllocMem2))gdpa(s_device, "vkAllocateMemory");
        pBindBuf2 = (decltype(pBindBuf2))gdpa(s_device, "vkBindBufferMemory");
        pBindImg2 = (decltype(pBindImg2))gdpa(s_device, "vkBindImageMemory");
        pMapMem2 = (decltype(pMapMem2))gdpa(s_device, "vkMapMemory");
        typedef void (*PFN_gmp)(VkPhysicalDevice, VkPhysicalDeviceMemoryPropertiesRaw*);
        auto pGetInst = (void* (*)(VkInstance, const char*))dlsym(s_vk_lib, "vkGetInstanceProcAddr");
        auto gmp = (PFN_gmp)pGetInst(s_instance, "vkGetPhysicalDeviceMemoryProperties");
        gmp(s_phys_dev, &s_mem_props);
    }
    if (!pBeginCB) {
        pBeginCB = (decltype(pBeginCB))gdpa(s_device, "vkBeginCommandBuffer");
        pEndCB = (decltype(pEndCB))gdpa(s_device, "vkEndCommandBuffer");
        pResetCB = (decltype(pResetCB))gdpa(s_device, "vkResetCommandBuffer");
        pCmdCopyImgToBuf = (decltype(pCmdCopyImgToBuf))gdpa(s_device, "vkCmdCopyImageToBuffer");
        pQueueSubmit = (decltype(pQueueSubmit))gdpa(s_device, "vkQueueSubmit");
        pWaitFences = (decltype(pWaitFences))gdpa(s_device, "vkWaitForFences");
        pResetFences = (decltype(pResetFences))gdpa(s_device, "vkResetFences");
    }

    if (!pCreateShaderModule || !pCreateRenderPass || !pCreateFramebuffer || !pCreateGraphicsPipelines) {
        LOGW("[NVN-VK-PIPE] Missing Vulkan graphics pipeline procs!");
        return false;
    }

    // 1. Shader Modules (SPIR-V)
    auto vs_spv = build_ui_vs_spirv();
    auto fs_spv = build_ui_fs_spirv();
    struct VkShaderModuleCI { uint32_t sType; const void* pNext; VkFlags flags; size_t codeSize; const uint32_t* pCode; };
    VkShaderModuleCI vsci{16, nullptr, 0, vs_spv.size() * 4, vs_spv.data()};
    VkShaderModuleCI fsci{16, nullptr, 0, fs_spv.size() * 4, fs_spv.data()};
    VkResult rc_vs = pCreateShaderModule(s_device, &vsci, nullptr, &s_vs_mod);
    VkResult rc_fs = pCreateShaderModule(s_device, &fsci, nullptr, &s_fs_mod);
    if (rc_vs != 0 || rc_fs != 0) {
        LOGW("[NVN-VK-PIPE] vkCreateShaderModule failed: vs=%d fs=%d", rc_vs, rc_fs);
        return false;
    }

    // 2. RenderPass (RGBA8 UNORM, clear->store, finalLayout=TRANSFER_SRC_OPTIMAL=6)
    struct VkAttachDesc {
        VkFlags flags; uint32_t fmt, samples, loadOp, storeOp, stLoadOp, stStoreOp, initLayout, finalLayout;
    } att{0, 37, 1, 1 /*CLEAR*/, 0 /*STORE*/, 2 /*DONT_CARE*/, 2, 0 /*UNDEFINED*/, 6 /*TRANSFER_SRC*/};
    struct VkAttachRef { uint32_t attachment, layout; } col_ref{0, 2 /*COLOR_ATTACHMENT_OPTIMAL*/};
    struct VkSubpassDesc {
        VkFlags flags; uint32_t bindPt; uint32_t inCnt; const void* pIn;
        uint32_t colCnt; const VkAttachRef* pCol; const void* pRes; const void* pDepth;
        uint32_t presCnt; const void* pPres;
    } sub{0, 0, 0, nullptr, 1, &col_ref, nullptr, nullptr, 0, nullptr};
    struct VkRenderPassCI {
        uint32_t sType; const void* pNext; VkFlags flags;
        uint32_t attCnt; const VkAttachDesc* pAtt;
        uint32_t subCnt; const VkSubpassDesc* pSub;
        uint32_t depCnt; const void* pDep;
    } rpci{38, nullptr, 0, 1, &att, 1, &sub, 0, nullptr};
    VkResult rc_rp = pCreateRenderPass(s_device, &rpci, nullptr, &s_render_pass);
    if (rc_rp != 0) { LOGW("[NVN-VK-PIPE] vkCreateRenderPass failed: %d", rc_rp); return false; }

    // 3. Framebuffer for s_rt_view (1280x720)
    struct VkFramebufferCI {
        uint32_t sType; const void* pNext; VkFlags flags;
        VkRenderPass rp; uint32_t attCnt; const VkImageView* pAtt; uint32_t w, h, layers;
    } fbci{37, nullptr, 0, s_render_pass, 1, &s_rt_view, 1280, 720, 1};
    VkResult rc_fb = pCreateFramebuffer(s_device, &fbci, nullptr, &s_framebuffer);
    if (rc_fb != 0) { LOGW("[NVN-VK-PIPE] vkCreateFramebuffer failed: %d", rc_fb); return false; }

    // 4. Sampler, DescriptorSetLayout (binding 0 = COMBINED_IMAGE_SAMPLER), PipelineLayout
    struct VkSamplerCI {
        uint32_t sType; const void* pNext; VkFlags flags;
        uint32_t magF, minF, mipM, addrU, addrV, addrW; float bias; uint32_t aniso; float maxAniso;
        uint32_t cmpEn, cmpOp; float minLod, maxLod; uint32_t border, unnorm;
    } sci{31, nullptr, 0, 1, 1, 0, 2, 2, 2, 0.0f, 0, 1.0f, 0, 0, 0.0f, 0.0f, 0, 0};
    pCreateSampler(s_device, &sci, nullptr, &s_sampler);
    VkSamplerCI sci_rep{31, nullptr, 0, 1, 1, 0, 0, 0, 0, 0.0f, 0, 1.0f, 0, 0, 0.0f, 0.0f, 0, 0};
    pCreateSampler(s_device, &sci_rep, nullptr, &s_repeat_sampler);

    struct VkDSLBinding { uint32_t binding, descType, descCnt, stageFlags; const void* pImmSamplers; };
    VkDSLBinding dslb{0, 1 /*COMBINED_IMAGE_SAMPLER*/, 1, 0x10 /*FRAGMENT*/, nullptr};
    struct VkDSLCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t cnt; const VkDSLBinding* pB; };
    VkDSLCI dslci{32, nullptr, 0, 1, &dslb};
    if (pCreateDSL(s_device, &dslci, nullptr, &s_dsl) != 0) return false;

    struct VkPipeLayoutCI {
        uint32_t sType; const void* pNext; VkFlags flags;
        uint32_t setCnt; const VkDescriptorSetLayout* pSets;
        uint32_t pcCnt; const void* pPC;
    } plci{30, nullptr, 0, 1, &s_dsl, 0, nullptr};
    if (pCreatePipeLayout(s_device, &plci, nullptr, &s_pipe_layout) != 0) return false;

    // 5. Graphics Pipelines (TRIANGLES=3 and TRIANGLE_STRIP=4)
    struct VkShaderStageCI {
        uint32_t sType; const void* pNext; VkFlags flags; uint32_t stage;
        VkShaderModule mod; const char* pName; const void* pSpec;
    } stages[2] = {
        {18, nullptr, 0, 0x01 /*VERTEX*/, s_vs_mod, "main", nullptr},
        {18, nullptr, 0, 0x10 /*FRAGMENT*/, s_fs_mod, "main", nullptr},
    };
    struct VkVtxBind { uint32_t binding, stride, inputRate; } vbind{0, 32, 0};
    struct VkVtxAttr { uint32_t loc, binding, fmt, offset; } vattrs[3] = {
        {0, 0, 103 /*R32G32_SFLOAT*/, 0},
        {1, 0, 103 /*R32G32_SFLOAT*/, 8},
        {2, 0, 109 /*R32G32B32A32_SFLOAT*/, 16},
    };
    struct VkVtxInCI {
        uint32_t sType; const void* pNext; VkFlags flags;
        uint32_t bindCnt; const VkVtxBind* pBinds;
        uint32_t attrCnt; const VkVtxAttr* pAttrs;
    } vin{19, nullptr, 0, 1, &vbind, 3, vattrs};
    struct VkInputAsmCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t topo, primRestart; } ia{20, nullptr, 0, 3, 0};
    struct VkVP { float x, y, w, h, minD, maxD; } vp{0, 0, 1280, 720, 0, 1};
    struct VkSc { int32_t x, y; uint32_t w, h; } sc{0, 0, 1280, 720};
    struct VkVpsCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t vpCnt; const VkVP* pVP; uint32_t scCnt; const VkSc* pSC; } vps{22, nullptr, 0, 1, &vp, 1, &sc};
    struct VkRastCI {
        uint32_t sType; const void* pNext; VkFlags flags; uint32_t dClamp, discard, poly, cull, front, dBias;
        float cF, cClamp, cSlope, lineW;
    } rast{23, nullptr, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0f, 0.0f, 1.0f};
    struct VkMSCI {
        uint32_t sType; const void* pNext; VkFlags flags; uint32_t samples, shEn; float minSh;
        const void* pMask; uint32_t a2c, a2o;
    } ms{24, nullptr, 0, 1, 0, 1.0f, nullptr, 0, 0};
    struct VkCBAtt {
        uint32_t blendEn, srcCol, dstCol, colOp, srcAlpha, dstAlpha, alphaOp, mask;
    } cbatt{1, 6 /*SRC_ALPHA*/, 7 /*ONE_MINUS_SRC_ALPHA*/, 0, 1, 7, 0, 0xF};
    struct VkCBCI {
        uint32_t sType; const void* pNext; VkFlags flags; uint32_t logicEn, logicOp, attCnt;
        const VkCBAtt* pAtt; float bc[4];
    } cb{26, nullptr, 0, 0, 0, 1, &cbatt, {0,0,0,0}};
    uint32_t dynStates[2] = {0 /*VIEWPORT*/, 1 /*SCISSOR*/};
    struct VkDynCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t cnt; const uint32_t* pDyn; } dyn{27, nullptr, 0, 2, dynStates};

    struct VkGfxPipeCI {
        uint32_t sType; const void* pNext; VkFlags flags; uint32_t stageCnt; const VkShaderStageCI* pStages;
        const VkVtxInCI* pVin; const VkInputAsmCI* pIA; const void* pTess; const VkVpsCI* pVP;
        const VkRastCI* pRast; const VkMSCI* pMS; const void* pDS; const VkCBCI* pCB; const VkDynCI* pDyn;
        VkPipelineLayout layout; VkRenderPass rp; uint32_t subpass; VkPipeline basePipe; int32_t baseIdx;
    } gpci{28, nullptr, 0, 2, stages, &vin, &ia, nullptr, &vps, &rast, &ms, nullptr, &cb, &dyn, s_pipe_layout, s_render_pass, 0, 0, -1};

    VkResult rc_p1 = pCreateGraphicsPipelines(s_device, 0, 1, &gpci, nullptr, &s_pipe_tri);
    ia.topo = 4; // TRIANGLE_STRIP
    VkResult rc_p2 = pCreateGraphicsPipelines(s_device, 0, 1, &gpci, nullptr, &s_pipe_strip);
    if (rc_p1 != 0 || rc_p2 != 0) {
        LOGW("[NVN-VK-PIPE] vkCreateGraphicsPipelines failed: tri=%d strip=%d", rc_p1, rc_p2);
        return false;
    }

    // 6. DescriptorPool + Dynamic Vertex Buffer (4MB)
    struct VkDescPoolSize { uint32_t type, cnt; } dps{1 /*COMBINED_IMAGE_SAMPLER*/, 2048};
    struct VkDescPoolCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t maxSets, poolSzCnt; const VkDescPoolSize* pPoolSizes; } dpci{33, nullptr, 0, 2048, 1, &dps};
    if (!pCreateDescPool || pCreateDescPool(s_device, &dpci, nullptr, &s_desc_pool) != 0) return false;

    VkBufferCreateInfo vbci{12, nullptr, 0, DYN_VB_BYTES, 0x80 /*VERTEX_BUFFER*/, 0, 0, nullptr};
    if (pCreateBuf2(s_device, &vbci, nullptr, &s_dyn_vb) != 0) return false;
    VkMemoryRequirements vreq{};
    pGetBufReq2(s_device, s_dyn_vb, &vreq);
    uint32_t vmti = find_mem_type(s_mem_props, vreq.memoryTypeBits, 0x6);
    VkMemoryAllocateInfo vmai{5, nullptr, vreq.size, vmti};
    if (pAllocMem2(s_device, &vmai, nullptr, &s_dyn_vb_mem) != 0) return false;
    if (pBindBuf2(s_device, s_dyn_vb, s_dyn_vb_mem, 0) != 0) return false;
    if (pMapMem2(s_device, s_dyn_vb_mem, 0, vreq.size, 0, &s_dyn_vb_mapped) != 0) return false;

    // 7. 3D Depth Buffer (D32_SFLOAT = 126), 3D RenderPass, UI Load RenderPass, 3D Pipeline, 3D VB/IB
    if (pCmdBindIndexBuffer && pCmdDrawIndexed) {
        typedef VkResult (*PFN_civ)(VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*);
        auto pCIV = (PFN_civ)gdpa(s_device, "vkCreateImageView");
        VkImageCreateInfo dici{14, nullptr, 0, 1, 126 /*D32_SFLOAT*/, {1280, 720, 1}, 1, 1, 1, 0, 0x20 /*DEPTH_STENCIL*/, 0, 0, nullptr, 0};
        if (pCreateImg2(s_device, &dici, nullptr, &s_depth_img) == 0 && pCIV) {
            VkMemoryRequirements dreq{};
            pGetImgReq2(s_device, s_depth_img, &dreq);
            uint32_t dmt = find_mem_type(s_mem_props, dreq.memoryTypeBits, 0x1);
            if (dmt == UINT32_MAX) dmt = find_mem_type(s_mem_props, dreq.memoryTypeBits, 0);
            VkMemoryAllocateInfo dmai{5, nullptr, dreq.size, dmt};
            if (pAllocMem2(s_device, &dmai, nullptr, &s_depth_mem) == 0 &&
                pBindImg2(s_device, s_depth_img, s_depth_mem, 0) == 0) {
                VkImageViewCreateInfo divci{15, nullptr, 0, s_depth_img, 1, 126, {0,0,0,0}, {2 /*DEPTH*/, 0, 1, 0, 1}};
                pCIV(s_device, &divci, nullptr, &s_depth_view);
            }
        }
        VkAttachDesc att3d[2] = {
            {0, 37, 1, 1 /*CLEAR*/, 0 /*STORE*/, 2, 2, 0 /*UNDEF*/, 6 /*TRANSFER_SRC*/},
            {0, 126, 1, 1 /*CLEAR*/, 2 /*DONT_CARE*/, 2, 2, 0 /*UNDEF*/, 3 /*DEPTH_ATT*/}
        };
        VkAttachRef col3d{0, 2}, dep3d{1, 3};
        VkSubpassDesc sub3d{0, 0, 0, nullptr, 1, &col3d, nullptr, &dep3d, 0, nullptr};
        VkRenderPassCI rp3ci{38, nullptr, 0, 2, att3d, 1, &sub3d, 0, nullptr};
        pCreateRenderPass(s_device, &rp3ci, nullptr, &s_3d_render_pass);

        VkImageView fb3_views[2] = {s_rt_view, s_depth_view};
        VkFramebufferCI fb3ci{37, nullptr, 0, s_3d_render_pass, 2, fb3_views, 1280, 720, 1};
        if (s_3d_render_pass && s_depth_view) pCreateFramebuffer(s_device, &fb3ci, nullptr, &s_3d_framebuffer);

        VkAttachDesc att_load{0, 37, 1, 0 /*LOAD*/, 0 /*STORE*/, 2, 2, 6 /*TRANSFER_SRC*/, 6 /*TRANSFER_SRC*/};
        VkRenderPassCI rplci{38, nullptr, 0, 1, &att_load, 1, &sub, 0, nullptr};
        pCreateRenderPass(s_device, &rplci, nullptr, &s_ui_load_render_pass);

        auto vs3d_spv = build_3d_vs_spirv();
        VkShaderModuleCI vs3ci{16, nullptr, 0, vs3d_spv.size() * 4, vs3d_spv.data()};
        if (pCreateShaderModule(s_device, &vs3ci, nullptr, &s_3d_vs_mod) == 0 && s_3d_render_pass) {
            VkShaderStageCI st3[2] = {
                {18, nullptr, 0, 0x01, s_3d_vs_mod, "main", nullptr},
                {18, nullptr, 0, 0x10, s_fs_mod, "main", nullptr},
            };
            VkVtxBind vb3{0, 40, 0};
            VkVtxAttr va3[3] = {
                {0, 0, 109 /*RGBA32F*/, 0},
                {1, 0, 103 /*RG32F*/, 16},
                {2, 0, 109 /*RGBA32F*/, 24},
            };
            VkVtxInCI vin3{19, nullptr, 0, 1, &vb3, 3, va3};
            VkInputAsmCI ia3{20, nullptr, 0, 3 /*TRI_LIST*/, 0};
            struct VkStencilOpRaw { uint32_t f, p, df, cmp, cm, wm, ref; };
            struct VkDepthStencilCI {
                uint32_t sType; const void* pNext; VkFlags flags;
                uint32_t depthTest, depthWrite, depthCmp, boundsTest, stencilTest;
                VkStencilOpRaw front, back; float minB, maxB;
            };
            for (int bm = 0; bm < 4; bm++) {
                for (int dw = 0; dw < 2; dw++) {
                    for (int dt = 0; dt < 2; dt++) {
                        VkDepthStencilCI ds_v{25, nullptr, 0, (uint32_t)dt, (uint32_t)dw, dt ? 6u : 7u, 0, 0, {}, {}, 0.0f, 1.0f};
                        VkCBAtt cb_v{0, 1, 0, 0, 1, 0, 0, 0xF};
                        if (bm == 1)      cb_v = {1, 6, 7, 0, 1, 7, 0, 0xF}; // alpha
                        else if (bm == 2) cb_v = {1, 6, 1, 0, 1, 1, 0, 0xF}; // additive
                        else if (bm == 3) cb_v = {1, 1, 7, 0, 1, 7, 0, 0xF}; // premul
                        VkCBCI cb3_v{26, nullptr, 0, 0, 0, 1, &cb_v, {0,0,0,0}};
                        VkGfxPipeCI gp3_v{28, nullptr, 0, 2, st3, &vin3, &ia3, nullptr, &vps, &rast, &ms, &ds_v, &cb3_v, &dyn, s_pipe_layout, s_3d_render_pass, 0, 0, -1};
                        pCreateGraphicsPipelines(s_device, 0, 1, &gp3_v, nullptr, &s_pipe_3d_variants[bm][dw][dt]);
                    }
                }
            }
            s_pipe_3d_tri = s_pipe_3d_variants[0][1][1];
        }

        VkBufferCreateInfo vb3ci{12, nullptr, 0, DYN_3D_VB_BYTES, 0x80, 0, 0, nullptr};
        if (pCreateBuf2(s_device, &vb3ci, nullptr, &s_3d_vb) == 0) {
            VkMemoryRequirements r{}; pGetBufReq2(s_device, s_3d_vb, &r);
            uint32_t mi = find_mem_type(s_mem_props, r.memoryTypeBits, 0xE);
            if (mi == UINT32_MAX) mi = find_mem_type(s_mem_props, r.memoryTypeBits, 0x6);
            VkMemoryAllocateInfo ai{5, nullptr, r.size, mi};
            if (pAllocMem2(s_device, &ai, nullptr, &s_3d_vb_mem) == 0 && pBindBuf2(s_device, s_3d_vb, s_3d_vb_mem, 0) == 0)
                pMapMem2(s_device, s_3d_vb_mem, 0, r.size, 0, &s_3d_vb_mapped);
        }
        VkBufferCreateInfo ib3ci{12, nullptr, 0, DYN_3D_IB_BYTES, 0x40 /*INDEX_BUFFER*/, 0, 0, nullptr};
        if (pCreateBuf2(s_device, &ib3ci, nullptr, &s_3d_ib) == 0) {
            VkMemoryRequirements r{}; pGetBufReq2(s_device, s_3d_ib, &r);
            uint32_t mi = find_mem_type(s_mem_props, r.memoryTypeBits, 0xE);
            if (mi == UINT32_MAX) mi = find_mem_type(s_mem_props, r.memoryTypeBits, 0x6);
            VkMemoryAllocateInfo ai{5, nullptr, r.size, mi};
            if (pAllocMem2(s_device, &ai, nullptr, &s_3d_ib_mem) == 0 && pBindBuf2(s_device, s_3d_ib, s_3d_ib_mem, 0) == 0)
                pMapMem2(s_device, s_3d_ib_mem, 0, r.size, 0, &s_3d_ib_mapped);
        }
        LOGI("[NVN-VK-3D-INIT] depthView=0x%llx rp3d=0x%llx pipe3d=0x%llx vb=%p ib=%p",
             (unsigned long long)s_depth_view, (unsigned long long)s_3d_render_pass,
             (unsigned long long)s_pipe_3d_tri, s_3d_vb_mapped, s_3d_ib_mapped);
    }

    s_pipe_ready = true;
    LOGI("[NVN-VK-PIPE] >>> Mali-G57 SPIR-V Graphics Pipeline READY (vs_spv=%zuB fs_spv=%zuB rp=0x%llx tri=0x%llx strip=0x%llx)! <<<",
         vs_spv.size() * 4, fs_spv.size() * 4, (unsigned long long)s_render_pass,
         (unsigned long long)s_pipe_tri, (unsigned long long)s_pipe_strip);
    return true;
}

bool is_pipeline_ready() { return s_pipe_ready; }

bool render_clear_and_readback(float r, float g, float b, float a, void* out_1280x720) {
    if (!s_vk_ready || !s_pipe_ready) return false;
    std::lock_guard<std::mutex> lk(s_vk_mtx);

    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
    struct VkRPBegin {
        uint32_t sType; const void* pNext; VkRenderPass rp; VkFramebuffer fb;
        int32_t x, y; uint32_t w, h; uint32_t clrCnt; const float* pClr;
    };
    struct VkBufImgCopy {
        uint64_t bufOff; uint32_t rowLen, imgH, aspect, mip, baseLay, layCnt;
        int32_t off[3]; uint32_t ext[3];
    };
    struct VkSubmit {
        uint32_t sType; const void* pNext; uint32_t wCnt; const void* pW; const void* pM;
        uint32_t cbCnt; const VkCommandBuffer* pCB; uint32_t sCnt; const void* pS;
    };

    pResetFences(s_device, 1, &s_fence);
    pResetCB(s_cmd_buf, 0);
    VkCBBegin bi{42, nullptr, 1, nullptr};
    pBeginCB(s_cmd_buf, &bi);

    float clr[4] = {r, g, b, a};
    VkRPBegin rbi{43, nullptr, s_render_pass, s_framebuffer, 0, 0, 1280, 720, 1, clr};
    pCmdBeginRenderPass(s_cmd_buf, &rbi, 0 /*INLINE*/);
    pCmdEndRenderPass(s_cmd_buf);

    VkBufImgCopy out_bic{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {1280, 720, 1}};
    pCmdCopyImgToBuf(s_cmd_buf, s_rt_image, 6 /*TRANSFER_SRC*/, s_readback_buf, 1, &out_bic);
    pEndCB(s_cmd_buf);

    VkSubmit si{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
    VkResult rc = pQueueSubmit(s_queue, 1, &si, s_fence);
    pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
    s_rt_init_layout = true;

    if (rc == 0 && out_1280x720 && s_readback_mapped) {
        memcpy(out_1280x720, s_readback_mapped, 1280ULL * 720ULL * 4ULL);
    }
    return rc == 0;
}

static void upload_pixels_to_vk_img(VkImage img, int w, int h, const uint8_t* rgba, bool was_init) {
    memcpy(s_up_mapped, rgba, (size_t)w * (size_t)h * 4ULL);
    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
    struct VkImgBarrier {
        uint32_t sType; const void* pNext; uint32_t srcAcc, dstAcc, oldL, newL, srcQF, dstQF;
        VkImage img; uint32_t asp, baseM, lvlC, baseL, layC;
    };
    struct VkBufImgCopy { uint64_t off; uint32_t rowL, imgH, asp, mip, baseL, layC; int32_t o[3]; uint32_t e[3]; };
    struct VkSubmit { uint32_t sType; const void* pNext; uint32_t wC; const void* pW, *pM; uint32_t cbC; const VkCommandBuffer* pCB; uint32_t sC; const void* pS; };
    pResetFences(s_device, 1, &s_fence);
    pResetCB(s_cmd_buf, 0);
    VkCBBegin bi{42, nullptr, 1, nullptr};
    pBeginCB(s_cmd_buf, &bi);
    VkImgBarrier b1{45, nullptr, was_init ? 0x20u : 0u, 0x1000, was_init ? 5u : 0u, 7 /*TRANSFER_DST*/, ~0u, ~0u, img, 1, 0, 1, 0, 1};
    pCmdBarrier(s_cmd_buf, was_init ? 0x80u : 0x1u, 0x1000, 0, 0, nullptr, 0, nullptr, 1, &b1);
    VkBufImgCopy bic{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {(uint32_t)w, (uint32_t)h, 1}};
    pCmdCopyBufToImg(s_cmd_buf, s_up_buf, img, 7, 1, &bic);
    VkImgBarrier b2{45, nullptr, 0x1000, 0x20 /*SHADER_READ*/, 7, 5 /*SHADER_READ_ONLY*/, ~0u, ~0u, img, 1, 0, 1, 0, 1};
    pCmdBarrier(s_cmd_buf, 0x1000, 0x80 /*FRAGMENT_SHADER*/, 0, 0, nullptr, 0, nullptr, 1, &b2);
    pEndCB(s_cmd_buf);
    VkSubmit si{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
    pQueueSubmit(s_queue, 1, &si, s_fence);
    pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
}


struct DsCacheSlot { uint64_t k1, k2; VkDescriptorSet s0, s1; uint32_t gen; };
static DsCacheSlot s_ds_cache[2][8192]{};
static uint32_t s_ds_gen[2] = {1, 1};
static uint32_t s_ds_pool_used[2] = {0, 0};
static std::vector<uint64_t> s_pending_retire_keys;
struct RetiredVkTex {
    VkImage img = 0;
    VkImageView view = 0;
    VkDeviceMemory mem = 0;
    VkDescriptorSet dset = 0;
    uint64_t retire_seq = 0;
};
struct RetiredVkRt {
    VkImage img = 0;
    VkImageView view = 0;
    VkDeviceMemory mem = 0;
    uint64_t retire_seq = 0;
};
struct RetiredVkFb {
    VkFramebuffer fb = 0;
    uint64_t retire_seq = 0;
};
struct GpuFbMeta {
    VkFramebuffer fb = 0;
    int num_v = 0;
    VkImageView views[5]{};
};
static std::vector<VkDescriptorSet> s_free_tex_dsets;
static std::vector<RetiredVkTex> s_retired_tex_queue;
static std::vector<RetiredVkRt> s_retired_rt_queue;
static std::vector<RetiredVkFb> s_retired_fb_queue;
static std::unordered_map<uint64_t, GpuFbMeta> s_gpu_fb_meta;
static std::atomic<size_t> s_retired_freed_cnt{0};

static void destroy_vk_image_mem_view(VkImage img, VkImageView view, VkDeviceMemory mem) {
    if (!s_device || !s_vk_lib) return;
    typedef void* (*PFN_gdpa)(VkDevice, const char*);
    static PFN_gdpa gdpa_fn = nullptr;
    static void (*pDestroyImg)(VkDevice, VkImage, const void*) = nullptr;
    static void (*pFreeMem)(VkDevice, VkDeviceMemory, const void*) = nullptr;
    if (!gdpa_fn) {
        gdpa_fn = (PFN_gdpa)dlsym(s_vk_lib, "vkGetDeviceProcAddr");
        if (gdpa_fn) {
            pDestroyImg = (decltype(pDestroyImg))gdpa_fn(s_device, "vkDestroyImage");
            pFreeMem = (decltype(pFreeMem))gdpa_fn(s_device, "vkFreeMemory");
        }
    }
    if (view && pDestroyImageView) pDestroyImageView(s_device, view, nullptr);
    if (img && pDestroyImg) pDestroyImg(s_device, img, nullptr);
    if (mem && pFreeMem) pFreeMem(s_device, mem, nullptr);
}

static void drain_retired_vk_locked(uint64_t safe_seq_limit) {
    if (!s_device) return;
    bool any_view_destroyed = false;
    size_t keep_fb = 0;
    for (size_t i = 0; i < s_retired_fb_queue.size(); i++) {
        if (s_retired_fb_queue[i].retire_seq <= safe_seq_limit) {
            if (s_retired_fb_queue[i].fb && pDestroyFramebuffer) {
                pDestroyFramebuffer(s_device, s_retired_fb_queue[i].fb, nullptr);
            }
        } else {
            s_retired_fb_queue[keep_fb++] = s_retired_fb_queue[i];
        }
    }
    s_retired_fb_queue.resize(keep_fb);

    size_t keep_rt = 0;
    for (size_t i = 0; i < s_retired_rt_queue.size(); i++) {
        auto& r = s_retired_rt_queue[i];
        if (r.retire_seq <= safe_seq_limit) {
            if (r.view) any_view_destroyed = true;
            destroy_vk_image_mem_view(r.img, r.view, r.mem);
            s_retired_freed_cnt.fetch_add(1, std::memory_order_relaxed);
        } else {
            s_retired_rt_queue[keep_rt++] = r;
        }
    }
    s_retired_rt_queue.resize(keep_rt);

    size_t keep_tx = 0;
    for (size_t i = 0; i < s_retired_tex_queue.size(); i++) {
        auto& t = s_retired_tex_queue[i];
        if (t.retire_seq <= safe_seq_limit) {
            if (t.view) any_view_destroyed = true;
            destroy_vk_image_mem_view(t.img, t.view, t.mem);
            if (t.dset) s_free_tex_dsets.push_back(t.dset);
            s_retired_freed_cnt.fetch_add(1, std::memory_order_relaxed);
        } else {
            s_retired_tex_queue[keep_tx++] = t;
        }
    }
    s_retired_tex_queue.resize(keep_tx);
    if (any_view_destroyed) {
        for (int b = 0; b < 2; b++) {
            s_ds_gen[b]++;
            if (s_ds_gen[b] == 0) {
                memset(s_ds_cache[b], 0, sizeof(s_ds_cache[b]));
                s_ds_gen[b] = 1;
            }
        }
    }
}

static void retire_key_now_locked(uint64_t key, uint64_t seq);
static VkTexCacheEntry* get_or_upload_vk_tex(uint64_t key, int w, int h, const uint8_t* rgba, uint32_t vk_fmt = 37) {
    if (!s_pending_retire_keys.empty() && key != 0xFFFFFFFFULL) {
        for (size_t pi = 0; pi < s_pending_retire_keys.size(); ) {
            if (s_pending_retire_keys[pi] == key) {
                retire_key_now_locked(key, s_frame_seq);
                s_pending_retire_keys[pi] = s_pending_retire_keys.back();
                s_pending_retire_keys.pop_back();
            } else {
                pi++;
            }
        }
    }
    auto it = s_vk_tex_cache.find(key);
    if (it != s_vk_tex_cache.end() && it->second.w == w && it->second.h == h) {
        it->second.last_used_seq = s_frame_seq;
        if (it->second.dirty && rgba && s_up_mapped) {
            upload_pixels_to_vk_img(it->second.img, w, h, rgba, true);
            it->second.dirty = false;
        }
        return &it->second;
    }
    if (it != s_vk_tex_cache.end()) {
        s_retired_tex_queue.push_back({it->second.img, it->second.view, it->second.mem, it->second.dset, s_frame_seq});
        s_vk_tex_cache.erase(it);
    }
    if (!rgba || w <= 0 || h <= 0 || w > 4096 || h > 2048) return nullptr;
    if (s_vk_tex_cache.size() >= 1800) {
        std::vector<uint64_t> evict_keys;
        for (const auto& kv : s_vk_tex_cache) {
            if (kv.first != 0xFFFFFFFFULL && kv.second.last_used_seq + 120ULL < s_frame_seq) {
                evict_keys.push_back(kv.first);
                if (s_vk_tex_cache.size() - evict_keys.size() <= 1500) break;
            }
        }
        for (uint64_t ek : evict_keys) {
            auto eit = s_vk_tex_cache.find(ek);
            if (eit != s_vk_tex_cache.end()) {
                s_retired_tex_queue.push_back({eit->second.img, eit->second.view, eit->second.mem, eit->second.dset, s_frame_seq});
                s_vk_tex_cache.erase(eit);
            }
        }
        if (s_frame_seq >= 2) drain_retired_vk_locked(s_frame_seq - 2);
    }
    if (s_vk_tex_cache.size() >= 2048) {
        static int s_full_log = 0;
        if (s_full_log++ < 8) LOGW("[NVN-VK-TEX-FULL] cache=2048 key=0x%llx (%dx%d)", (unsigned long long)key, w, h);
        return nullptr;
    }

    typedef VkResult (*PFN_civ)(VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*);
    auto pCIV = (PFN_civ)((void* (*)(VkDevice, const char*))dlsym(s_vk_lib, "vkGetDeviceProcAddr"))(s_device, "vkCreateImageView");
    if (!pCIV) return nullptr;

    if (!s_up_buf) {
        VkBufferCreateInfo bci{12, nullptr, 0, 4096ULL * 2048ULL * 4ULL, 0x3, 0, 0, nullptr};
        if (pCreateBuf2(s_device, &bci, nullptr, &s_up_buf) != 0) return nullptr;
        VkMemoryRequirements req{};
        pGetBufReq2(s_device, s_up_buf, &req);
        uint32_t mti = find_mem_type(s_mem_props, req.memoryTypeBits, 0x6);
        VkMemoryAllocateInfo mai{5, nullptr, req.size, mti};
        if (pAllocMem2(s_device, &mai, nullptr, &s_up_mem) != 0) return nullptr;
        if (pBindBuf2(s_device, s_up_buf, s_up_mem, 0) != 0) return nullptr;
        if (pMapMem2(s_device, s_up_mem, 0, req.size, 0, &s_up_mapped) != 0) return nullptr;
    }

    VkTexCacheEntry ent{};
    ent.w = w; ent.h = h;
    VkImageCreateInfo ici{14, nullptr, 0, 1, vk_fmt, {(uint32_t)w, (uint32_t)h, 1}, 1, 1, 1, 0, 0x6 /*TRANSFER_DST|SAMPLED*/, 0, 0, nullptr, 0};
    if (pCreateImg2(s_device, &ici, nullptr, &ent.img) != 0) return nullptr;
    VkMemoryRequirements ireq{};
    pGetImgReq2(s_device, ent.img, &ireq);
    uint32_t dmti = find_mem_type(s_mem_props, ireq.memoryTypeBits, 0x1);
    if (dmti == UINT32_MAX) dmti = find_mem_type(s_mem_props, ireq.memoryTypeBits, 0);
    VkMemoryAllocateInfo imai{5, nullptr, ireq.size, dmti};
    if (pAllocMem2(s_device, &imai, nullptr, &ent.mem) != 0) return nullptr;
    if (pBindImg2(s_device, ent.img, ent.mem, 0) != 0) return nullptr;

    VkImageViewCreateInfo ivci{15, nullptr, 0, ent.img, 1, vk_fmt, {0,0,0,0}, {1, 0, 1, 0, 1}};
    if (pCIV(s_device, &ivci, nullptr, &ent.view) != 0) return nullptr;

    if (!s_free_tex_dsets.empty()) {
        ent.dset = s_free_tex_dsets.back();
        s_free_tex_dsets.pop_back();
    } else {
        struct VkDescSetAlloc { uint32_t sType; const void* pNext; VkDescriptorPool pool; uint32_t cnt; const VkDescriptorSetLayout* pL; } dsai{34, nullptr, s_desc_pool, 1, &s_dsl};
        if (pAllocDescSets(s_device, &dsai, &ent.dset) != 0) {
            destroy_vk_image_mem_view(ent.img, ent.view, ent.mem);
            return nullptr;
        }
    }
    ent.last_used_seq = s_frame_seq;

    struct VkDescImgInfo { VkSampler sampler; VkImageView view; uint32_t layout; } dii{s_sampler, ent.view, 5 /*SHADER_READ_ONLY_OPTIMAL*/};
    struct VkWriteDS {
        uint32_t sType; const void* pNext; VkDescriptorSet dstSet; uint32_t dstBind, dstArr, cnt, type;
        const VkDescImgInfo* pImg; const void* pBuf; const void* pTexel;
    } wds{35, nullptr, ent.dset, 0, 0, 1, 1 /*COMBINED_IMAGE_SAMPLER*/, &dii, nullptr, nullptr};
    pUpdateDescSets(s_device, 1, &wds, 0, nullptr);

    upload_pixels_to_vk_img(ent.img, w, h, rgba, false);

    s_vk_tex_cache[key] = ent;
    LOGI("[NVN-VK-TEX] Uploaded key=0x%llx (%dx%d) dset=0x%llx", (unsigned long long)key, w, h, (unsigned long long)ent.dset);
    return &s_vk_tex_cache[key];
}

bool render_ui_frame(float clr_r, float clr_g, float clr_b, float clr_a,
                     const UiVertex* verts, size_t vert_count,
                     const UiDrawBatch* batches, size_t batch_count,
                     void* out_1280x720) {
    if (!s_vk_ready || !s_pipe_ready || !s_dyn_vb_mapped) return false;
    std::lock_guard<std::mutex> lk(s_vk_mtx);

    static const uint8_t k_white[4] = {255, 255, 255, 255};
    VkTexCacheEntry* fallback_tex = get_or_upload_vk_tex(0xFFFFFFFFULL, 1, 1, k_white);
    if (!fallback_tex) return false;

    std::vector<VkDescriptorSet> batch_sets(batch_count, fallback_tex->dset);
    for (size_t i = 0; i < batch_count; i++) {
        if (batches[i].tex_key != 0 && batches[i].rgba_pixels && batches[i].tex_w > 0 && batches[i].tex_h > 0) {
            VkTexCacheEntry* e = get_or_upload_vk_tex(batches[i].tex_key, batches[i].tex_w, batches[i].tex_h, batches[i].rgba_pixels);
            if (e) batch_sets[i] = e->dset;
        }
    }

    size_t max_verts = DYN_VB_BYTES / sizeof(UiVertex);
    size_t copy_v = (vert_count < max_verts) ? vert_count : max_verts;
    if (copy_v > 0 && verts) memcpy(s_dyn_vb_mapped, verts, copy_v * sizeof(UiVertex));

    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
    struct VkRPBegin {
        uint32_t sType; const void* pNext; VkRenderPass rp; VkFramebuffer fb;
        int32_t x, y; uint32_t w, h; uint32_t clrCnt; const float* pClr;
    };
    struct VkVP { float x, y, w, h, minD, maxD; } vp{0, 0, 1280, 720, 0, 1};
    struct VkSc { int32_t x, y; uint32_t w, h; } sc{0, 0, 1280, 720};
    struct VkBufImgCopy { uint64_t off; uint32_t rowL, imgH, asp, mip, baseL, layC; int32_t o[3]; uint32_t e[3]; };
    struct VkSubmit { uint32_t sType; const void* pNext; uint32_t wC; const void* pW, *pM; uint32_t cbC; const VkCommandBuffer* pCB; uint32_t sC; const void* pS; };

    pResetFences(s_device, 1, &s_fence);
    pResetCB(s_cmd_buf, 0);
    VkCBBegin bi{42, nullptr, 1, nullptr};
    pBeginCB(s_cmd_buf, &bi);

    float clr[4] = {clr_r, clr_g, clr_b, clr_a};
    VkRPBegin rbi{43, nullptr, s_render_pass, s_framebuffer, 0, 0, 1280, 720, 1, clr};
    pCmdBeginRenderPass(s_cmd_buf, &rbi, 0);
    pCmdSetViewport(s_cmd_buf, 0, 1, &vp);
    pCmdSetScissor(s_cmd_buf, 0, 1, &sc);

    VkDeviceSize vb_off = 0;
    pCmdBindVertexBuffers(s_cmd_buf, 0, 1, &s_dyn_vb, &vb_off);

    uint32_t drawn_batches = 0;
    VkPipeline last_pipe = 0;
    VkDescriptorSet last_dset = 0;
    for (size_t i = 0; i < batch_count; ) {
        const auto& b = batches[i];
        if (b.first_vert + b.vert_count > copy_v || b.vert_count == 0) { i++; continue; }
        VkPipeline pipe = (b.mode == 5) ? s_pipe_strip : s_pipe_tri;
        VkDescriptorSet dset = batch_sets[i];
        uint32_t first_v = b.first_vert;
        uint32_t total_v = b.vert_count;
        size_t j = i + 1;
        if (b.mode != 5) {
            while (j < batch_count && batches[j].mode != 5 &&
                   batch_sets[j] == dset &&
                   batches[j].first_vert == first_v + total_v &&
                   first_v + total_v + batches[j].vert_count <= copy_v &&
                   batches[j].vert_count > 0) {
                total_v += batches[j].vert_count;
                j++;
            }
        }
        if (pipe != last_pipe) { pCmdBindPipeline(s_cmd_buf, 0, pipe); last_pipe = pipe; }
        if (dset != last_dset) { pCmdBindDescSets(s_cmd_buf, 0, s_pipe_layout, 0, 1, &dset, 0, nullptr); last_dset = dset; }
        pCmdDraw(s_cmd_buf, total_v, 1, first_v, 0);
        drawn_batches++;
        i = j;
    }
    pCmdEndRenderPass(s_cmd_buf);

    VkBufImgCopy out_bic{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {1280, 720, 1}};
    pCmdCopyImgToBuf(s_cmd_buf, s_rt_image, 6, s_readback_buf, 1, &out_bic);
    pEndCB(s_cmd_buf);

    VkSubmit si{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
    VkResult rc = pQueueSubmit(s_queue, 1, &si, s_fence);
    pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
    s_rt_init_layout = true;

    if (rc == 0 && out_1280x720 && s_readback_mapped) {
        memcpy(out_1280x720, s_readback_mapped, 1280ULL * 720ULL * 4ULL);
    }
    static int s_ui_log = 0;
    if (s_ui_log < 10 || s_ui_log % 120 == 0) {
        LOGI("[NVN-VK-UI #%d] >>> Rendered %u/%zu batches (%zu verts) on Mali-G57 rc=%d <<<",
             s_ui_log, drawn_batches, batch_count, copy_v, rc);
    }
    s_ui_log++;
    return rc == 0;
}

bool render_scene_3d_and_ui(float clr_r, float clr_g, float clr_b, float clr_a,
                              const Scene3DVertex* v3d, size_t v3d_count,
                              const uint16_t* i3d, size_t i3d_count,
                              const Scene3DBatch* b3d, size_t b3d_count,
                              const UiVertex* vui, size_t vui_count,
                              const UiDrawBatch* bui, size_t bui_count,
                              void* out_1280x720) {
    if (!s_vk_ready || !s_pipe_ready || !s_3d_vb_mapped || !s_3d_ib_mapped || !s_pipe_3d_tri || !s_3d_framebuffer) {
        return render_ui_frame(clr_r, clr_g, clr_b, clr_a, vui, vui_count, bui, bui_count, out_1280x720);
    }
    std::lock_guard<std::mutex> lk(s_vk_mtx);

    static const uint8_t k_white[4] = {255, 255, 255, 255};
    VkTexCacheEntry* fallback_tex = get_or_upload_vk_tex(0xFFFFFFFFULL, 1, 1, k_white);
    if (!fallback_tex) return false;

    std::vector<VkDescriptorSet> sets_3d(b3d_count, fallback_tex->dset);
    for (size_t i = 0; i < b3d_count; i++) {
        if (b3d[i].tex_key != 0 && b3d[i].rgba_pixels && b3d[i].tex_w > 0 && b3d[i].tex_h > 0) {
            VkTexCacheEntry* e = get_or_upload_vk_tex(b3d[i].tex_key, b3d[i].tex_w, b3d[i].tex_h, b3d[i].rgba_pixels);
            if (e) sets_3d[i] = e->dset;
        }
    }
    std::vector<VkDescriptorSet> sets_ui(bui_count, fallback_tex->dset);
    for (size_t i = 0; i < bui_count; i++) {
        if (bui[i].tex_key != 0 && bui[i].rgba_pixels && bui[i].tex_w > 0 && bui[i].tex_h > 0) {
            VkTexCacheEntry* e = get_or_upload_vk_tex(bui[i].tex_key, bui[i].tex_w, bui[i].tex_h, bui[i].rgba_pixels);
            if (e) sets_ui[i] = e->dset;
        }
    }

    size_t max_v3d = DYN_3D_VB_BYTES / sizeof(Scene3DVertex);
    size_t copy_v3d = (v3d_count < max_v3d) ? v3d_count : max_v3d;
    if (copy_v3d > 0 && v3d) memcpy(s_3d_vb_mapped, v3d, copy_v3d * sizeof(Scene3DVertex));

    size_t max_i3d = DYN_3D_IB_BYTES / sizeof(uint16_t);
    size_t copy_i3d = (i3d_count < max_i3d) ? i3d_count : max_i3d;
    if (copy_i3d > 0 && i3d) memcpy(s_3d_ib_mapped, i3d, copy_i3d * sizeof(uint16_t));

    size_t max_vui = DYN_VB_BYTES / sizeof(UiVertex);
    size_t copy_vui = (vui_count < max_vui) ? vui_count : max_vui;
    if (copy_vui > 0 && vui) memcpy(s_dyn_vb_mapped, vui, copy_vui * sizeof(UiVertex));

    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
    struct VkRPBegin {
        uint32_t sType; const void* pNext; VkRenderPass rp; VkFramebuffer fb;
        int32_t x, y; uint32_t w, h; uint32_t clrCnt; const float* pClr;
    };
    struct VkVP { float x, y, w, h, minD, maxD; } vp{0, 0, 1280, 720, 0, 1};
    struct VkSc { int32_t x, y; uint32_t w, h; } sc{0, 0, 1280, 720};
    struct VkBufImgCopy { uint64_t off; uint32_t rowL, imgH, asp, mip, baseL, layC; int32_t o[3]; uint32_t e[3]; };
    struct VkSubmit { uint32_t sType; const void* pNext; uint32_t wC; const void* pW, *pM; uint32_t cbC; const VkCommandBuffer* pCB; uint32_t sC; const void* pS; };
    struct VkImgBarrier {
        uint32_t sType; const void* pNext; uint32_t srcAcc, dstAcc, oldL, newL, srcQF, dstQF;
        VkImage img; uint32_t asp, baseM, lvlC, baseL, layC;
    };

    pResetFences(s_device, 1, &s_fence);
    pResetCB(s_cmd_buf, 0);
    VkCBBegin bi{42, nullptr, 1, nullptr};
    pBeginCB(s_cmd_buf, &bi);

    uint32_t drawn_3d = 0;
    if (b3d_count > 0 && copy_i3d > 0) {
        float clr3d[8] = {clr_r, clr_g, clr_b, clr_a, 0.0f, 0.0f, 0.0f, 0.0f};
        VkRPBegin rbi{43, nullptr, s_3d_render_pass, s_3d_framebuffer, 0, 0, 1280, 720, 2, clr3d};
        pCmdBeginRenderPass(s_cmd_buf, &rbi, 0);
        pCmdSetViewport(s_cmd_buf, 0, 1, &vp);
        pCmdSetScissor(s_cmd_buf, 0, 1, &sc);
        VkDeviceSize vb_off = 0;
        pCmdBindVertexBuffers(s_cmd_buf, 0, 1, &s_3d_vb, &vb_off);
        pCmdBindIndexBuffer(s_cmd_buf, s_3d_ib, 0, 0 /*UINT16*/);

        VkPipeline last_pipe3 = 0;
        VkDescriptorSet last_dset = 0;
        for (size_t i = 0; i < b3d_count; i++) {
            const auto& b = b3d[i];
            if (b.idx_count == 0 || b.first_idx + b.idx_count > copy_i3d) continue;
            int bm = (b.blend_mode < 4) ? b.blend_mode : 0;
            int dw = b.depth_write ? 1 : 0;
            int dt = b.depth_test ? 1 : 0;
            VkPipeline p3 = s_pipe_3d_variants[bm][dw][dt];
            if (!p3) p3 = s_pipe_3d_tri;
            if (p3 != last_pipe3) {
                pCmdBindPipeline(s_cmd_buf, 0, p3);
                last_pipe3 = p3;
            }
            if (sets_3d[i] != last_dset) {
                pCmdBindDescSets(s_cmd_buf, 0, s_pipe_layout, 0, 1, &sets_3d[i], 0, nullptr);
                last_dset = sets_3d[i];
            }
            pCmdDrawIndexed(s_cmd_buf, b.idx_count, 1, b.first_idx, b.vtx_offset, 0);
            drawn_3d++;
        }
        pCmdEndRenderPass(s_cmd_buf);
    }

    uint32_t drawn_ui = 0;
    if (bui_count > 0 && s_ui_load_render_pass) {
        if (b3d_count > 0) {
            VkImgBarrier bar{45, nullptr, 0x400 /*COLOR_ATT_W*/, 0x600 /*COLOR_ATT_RW*/, 6, 6, ~0u, ~0u, s_rt_image, 1, 0, 1, 0, 1};
            pCmdBarrier(s_cmd_buf, 0x400, 0x400, 0, 0, nullptr, 0, nullptr, 1, &bar);
        }
        float clr[4] = {clr_r, clr_g, clr_b, clr_a};
        VkRPBegin rbi{43, nullptr, (b3d_count > 0) ? s_ui_load_render_pass : s_render_pass, s_framebuffer, 0, 0, 1280, 720, 1, clr};
        pCmdBeginRenderPass(s_cmd_buf, &rbi, 0);
        pCmdSetViewport(s_cmd_buf, 0, 1, &vp);
        pCmdSetScissor(s_cmd_buf, 0, 1, &sc);
        VkDeviceSize vb_off = 0;
        pCmdBindVertexBuffers(s_cmd_buf, 0, 1, &s_dyn_vb, &vb_off);
        VkPipeline last_pipe = 0;
        VkDescriptorSet last_dset = 0;
        for (size_t i = 0; i < bui_count; i++) {
            const auto& b = bui[i];
            if (b.first_vert + b.vert_count > copy_vui || b.vert_count == 0) continue;
            VkPipeline pipe = (b.mode == 5) ? s_pipe_strip : s_pipe_tri;
            if (pipe != last_pipe) { pCmdBindPipeline(s_cmd_buf, 0, pipe); last_pipe = pipe; }
            if (sets_ui[i] != last_dset) { pCmdBindDescSets(s_cmd_buf, 0, s_pipe_layout, 0, 1, &sets_ui[i], 0, nullptr); last_dset = sets_ui[i]; }
            pCmdDraw(s_cmd_buf, b.vert_count, 1, b.first_vert, 0);
            drawn_ui++;
        }
        pCmdEndRenderPass(s_cmd_buf);
    }

    VkBufImgCopy out_bic{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {1280, 720, 1}};
    pCmdCopyImgToBuf(s_cmd_buf, s_rt_image, 6, s_readback_buf, 1, &out_bic);
    pEndCB(s_cmd_buf);

    VkSubmit si{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
    VkResult rc = pQueueSubmit(s_queue, 1, &si, s_fence);
    pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
    s_rt_init_layout = true;

    if (rc == 0 && out_1280x720 && s_readback_mapped) {
        memcpy(out_1280x720, s_readback_mapped, 1280ULL * 720ULL * 4ULL);
    }
    static int s_3d_log = 0;
    if (s_3d_log < 10 || (s_3d_log % 60) == 0) {
        LOGI("[NVN-VK-3D #%d] >>> Rendered %u/%zu 3D batches (%zu verts, %zu idxs) + %u UI batches on Mali-G57 rc=%d <<<",
             s_3d_log, drawn_3d, b3d_count, copy_v3d, copy_i3d, drawn_ui, rc);
    }
    s_3d_log++;
    return rc == 0;
}


// ============================================================
// Real GPU Pipeline Backend + Maxwell->SPIR-V Cache (Run 630)
// ============================================================
struct GpuShaderEntry {
    VkShaderModule mod = 0;
    maxwell_spv::CompileResult info;
};
struct GpuRtEntry {
    VkImage img = 0;
    VkDeviceMemory mem = 0;
    VkImageView view = 0;
    int w = 0, h = 0, fmt = 0;
    uint32_t vk_fmt = 37;
    bool is_depth = false;
    bool layout_init = false;
    bool cleared_this_frame = false;
};

static std::unordered_map<uint64_t, GpuShaderEntry> s_gpu_sh_cache;
static std::unordered_map<uint64_t, GpuRtEntry> s_gpu_rt_cache;
static std::unordered_map<uint64_t, VkRenderPass> s_gpu_rp_cache;
static std::unordered_map<uint64_t, VkFramebuffer> s_gpu_fb_cache;
static std::unordered_map<uint64_t, VkPipeline> s_gpu_pipe_cache;

static bool s_gpu_res_ready = false;
static VkDescriptorSetLayout s_gpu_dsl = 0;
static VkPipelineLayout s_gpu_pipe_layout = 0;
static VkDescriptorPool s_gpu_desc_pool = 0;
static VkDescriptorPool s_gpu_desc_pools[2]{};
static VkBuffer s_gpu_vb = 0; static VkDeviceMemory s_gpu_vb_mem = 0; static uint8_t* s_gpu_vb_mapped = nullptr;
static VkBuffer s_gpu_ib = 0; static VkDeviceMemory s_gpu_ib_mem = 0; static uint8_t* s_gpu_ib_mapped = nullptr;
static VkBuffer s_gpu_ub = 0; static VkDeviceMemory s_gpu_ub_mem = 0; static uint8_t* s_gpu_ub_mapped = nullptr;
static VkBuffer s_gpu_vbs[2]{}; static VkDeviceMemory s_gpu_vb_mems[2]{}; static uint8_t* s_gpu_vb_mappeds[2]{};
static VkBuffer s_gpu_ibs[2]{}; static VkDeviceMemory s_gpu_ib_mems[2]{}; static uint8_t* s_gpu_ib_mappeds[2]{};
static VkBuffer s_gpu_ubs[2]{}; static VkDeviceMemory s_gpu_ub_mems[2]{}; static uint8_t* s_gpu_ub_mappeds[2]{};
static std::unordered_map<uint64_t, std::pair<int,int>> s_rt_orig_dims;
static uint64_t s_last_pres_rt_key = 0;
static VkImage s_gpu_pres_img = 0; static VkDeviceMemory s_gpu_pres_mem = 0; static bool s_gpu_pres_init = false;
static VkImage s_lut3d_img = 0; static VkDeviceMemory s_lut3d_mem = 0; static VkImageView s_lut3d_view = 0; static VkSampler s_lut3d_sampler = 0;
static constexpr size_t GPU_VB_BYTES = 32ULL * 1024ULL * 1024ULL;
static constexpr size_t GPU_IB_BYTES = 8ULL * 1024ULL * 1024ULL;
static constexpr size_t GPU_UB_BYTES = 32ULL * 1024ULL * 1024ULL;

static VkResult (*pCreateImageView2)(VkDevice, const VkImageViewCreateInfo*, const void*, VkImageView*) = nullptr;
static VkResult (*pResetDescPool)(VkDevice, VkDescriptorPool, VkFlags) = nullptr;
static void (*pCmdSetBlendConstants)(VkCommandBuffer, const float[4]) = nullptr;
static void (*pCmdClearColorImage)(VkCommandBuffer, VkImage, uint32_t, const void*, uint32_t, const void*) = nullptr;
static void (*pCmdClearDepthStencilImage)(VkCommandBuffer, VkImage, uint32_t, const void*, uint32_t, const void*) = nullptr;
static void (*pCmdCopyImage)(VkCommandBuffer, VkImage, uint32_t, VkImage, uint32_t, uint32_t, const void*) = nullptr;
static VkResult (*pCreateQueryPool)(VkDevice, const void*, const void*, uint64_t*) = nullptr;
static VkResult (*pCreatePipelineCache)(VkDevice, const void*, const void*, uint64_t*) = nullptr;
static VkResult (*pGetPipelineCacheData)(VkDevice, uint64_t, size_t*, void*) = nullptr;
static uint64_t s_pipe_cache = 0;
static size_t s_pipe_cache_saved_cnt = 0;
static void (*pCmdResetQueryPool)(VkCommandBuffer, uint64_t, uint32_t, uint32_t) = nullptr;
static void (*pCmdBeginQuery)(VkCommandBuffer, uint64_t, uint32_t, VkFlags) = nullptr;
static void (*pCmdEndQuery)(VkCommandBuffer, uint64_t, uint32_t) = nullptr;
static VkResult (*pGetQueryPoolResults)(VkDevice, uint64_t, uint32_t, uint32_t, size_t, void*, VkDeviceSize, VkFlags) = nullptr;
static uint64_t s_occ_query_pool = 0;
static uint64_t s_occ_query_pools[2]{};
static constexpr uint32_t MAX_OCC_QUERIES = 4096;
struct PendingOccQuery { uint32_t qidx; uint64_t addr; };
static std::vector<PendingOccQuery> s_slot_occ_queries[2];
static uint32_t s_slot_occ_qidx[2]{};
static bool s_slot_has_ui[2]{};
static int s_slot_gpu_log[2]{};
static void (*pCmdWriteTimestamp)(VkCommandBuffer, uint32_t, uint64_t, uint32_t) = nullptr;
static uint64_t s_ts_query_pools[2]{};
struct RpProf { int w, h; uint32_t draws, t0, t1, fs_draws, nocull; uint64_t tris; uint32_t max_vs_spv, max_fs_spv; bool has_d, has_c; uint32_t occ_cnt, dt_cnt, dw_cnt; };
static std::vector<RpProf> s_slot_rp_prof[2];
static uint32_t s_slot_ts_cnt[2]{};
static uint32_t s_slot_ts_blit0[2]{}, s_slot_ts_blit1[2]{};

static uint64_t fnv64(const void* p, size_t n, uint64_t seed = 14695981039346656037ULL) {
    const uint8_t* b = (const uint8_t*)p;
    for (size_t i = 0; i < n; i++) { seed ^= b[i]; seed *= 1099511628211ULL; }
    return seed;
}

static uint32_t nvn_rt_to_vk_fmt(int nvn_fmt, bool* out_depth) {
    if (out_depth) *out_depth = false;
    switch (nvn_fmt) {
        case 0x35: if (out_depth) *out_depth = true; return 126; // D32_SFLOAT
        case 0x33: case 0x34: if (out_depth) *out_depth = true; return 129; // D24_UNORM_S8_UINT
        case 0x36: if (out_depth) *out_depth = true; return 130; // D32_SFLOAT_S8_UINT
        case 0x32: if (out_depth) *out_depth = true; return 124; // D16_UNORM
        case 0x38: return 43;  // RGBA8_SRGB
        case 0x05: return 76;  // R16_SFLOAT
        case 0x0a: return 100; // R32_SFLOAT
        case 0x29: case 0x2a: case 0x2b: case 0x2c: return 97; // RGBA16F
        default: return 37; // RGBA8_UNORM
    }
}

static uint32_t nvn_vattr_to_vk_fmt(int fmt, bool wants_int) {
    switch (fmt) {
        case 0x2d: return wants_int ? 96u : 92u; // RGBA16I  : RGBA16_SINT : RGBA16_SNORM
        case 0x2c: return wants_int ? 95u : 91u; // RGBA16UI : RGBA16_UINT : RGBA16_UNORM
        case 0x2b: return wants_int ? 96u : 92u; // RGBA16SN : RGBA16_SINT : RGBA16_SNORM
        case 0x2a: return wants_int ? 95u : 91u; // RGBA16   : RGBA16_UINT : RGBA16_UNORM
        case 0x29: return 97u;                   // RGBA16F  : RGBA16_SFLOAT
        case 0x2e: return 109u;                  // RGBA32F  : RGBA32_SFLOAT
        case 0x22: return 106u;                  // RGB32F   : RGB32_SFLOAT
        case 0x16: return 103u;                  // RG32F    : RG32_SFLOAT
        case 0x15: return wants_int ? 82u : 78u; // RG16I    : RG16_SINT : RG16_SNORM
        case 0x14: return wants_int ? 81u : 77u; // RG16UI   : RG16_UINT : RG16_UNORM
        case 0x13: return wants_int ? 82u : 78u; // RG16SN   : RG16_SINT : RG16_SNORM
        case 0x12: return wants_int ? 81u : 77u; // RG16     : RG16_UINT : RG16_UNORM
        case 0x11: return 83u;                   // RG16F    : RG16_SFLOAT
        case 0x25: return wants_int ? 41u : 37u; // RGBA8    : RGBA8_UINT : RGBA8_UNORM
        case 0x26: return wants_int ? 42u : 38u; // RGBA8SN  : RGBA8_SINT : RGBA8_SNORM
        case 0x27: return wants_int ? 41u : 37u; // RGBA8UI  : RGBA8_UINT : RGBA8_UNORM
        case 0x28: return wants_int ? 42u : 38u; // RGBA8I   : RGBA8_SINT : RGBA8_SNORM
        case 0x0f: return wants_int ? 20u : 16u; // RG8UI    : RG8_UINT : RG8_UNORM
        case 0x10: return wants_int ? 21u : 17u; // RG8I     : RG8_SINT : RG8_SNORM
        case 0x0a: return 100u;                  // R32F     : R32_SFLOAT
        case 0x05: return 76u;                   // R16F     : R16_SFLOAT
        case 0x0d: return wants_int ? 20u : 16u; // RG8      : RG8_UINT : RG8_UNORM
        case 0x01: return wants_int ? 13u : 9u;  // R8       : R8_UINT : R8_UNORM
        default:   return wants_int ? 95u : 109u;
    }
}

static uint32_t nvn_blend_factor(int f) {
    switch (f) {
        case 1: return 0;  case 2: return 1;  case 3: return 2;  case 4: return 3;
        case 5: return 6;  case 6: return 7;  case 7: return 8;  case 8: return 9;
        case 9: return 4;  case 10: return 5; case 11: return 14;
        case 97: return 10; case 98: return 11; case 99: return 12; case 100: return 13;
        default: return 1;
    }
}
static uint32_t nvn_blend_op(int op) {
    return (op >= 1 && op <= 5) ? (uint32_t)(op - 1) : 0u;
}

static bool init_gpu_pipeline_resources() {
    if (s_gpu_res_ready) return true;
    typedef void* (*PFN_gdpa)(VkDevice, const char*);
    auto gdpa = (PFN_gdpa)dlsym(s_vk_lib, "vkGetDeviceProcAddr");
    if (!gdpa) return false;
    pCreateImageView2 = (decltype(pCreateImageView2))gdpa(s_device, "vkCreateImageView");
    pResetDescPool = (decltype(pResetDescPool))gdpa(s_device, "vkResetDescriptorPool");
    pCmdSetBlendConstants = (decltype(pCmdSetBlendConstants))gdpa(s_device, "vkCmdSetBlendConstants");
    pCmdClearColorImage = (decltype(pCmdClearColorImage))gdpa(s_device, "vkCmdClearColorImage");
    pCmdClearDepthStencilImage = (decltype(pCmdClearDepthStencilImage))gdpa(s_device, "vkCmdClearDepthStencilImage");
    pCmdCopyImage = (decltype(pCmdCopyImage))gdpa(s_device, "vkCmdCopyImage");
    pInvalMapped = (decltype(pInvalMapped))gdpa(s_device, "vkInvalidateMappedMemoryRanges");
    pCreateQueryPool = (decltype(pCreateQueryPool))gdpa(s_device, "vkCreateQueryPool");
    pCreatePipelineCache = (decltype(pCreatePipelineCache))gdpa(s_device, "vkCreatePipelineCache");
    pGetPipelineCacheData = (decltype(pGetPipelineCacheData))gdpa(s_device, "vkGetPipelineCacheData");
    pCmdResetQueryPool = (decltype(pCmdResetQueryPool))gdpa(s_device, "vkCmdResetQueryPool");
    pCmdBeginQuery = (decltype(pCmdBeginQuery))gdpa(s_device, "vkCmdBeginQuery");
    pCmdEndQuery = (decltype(pCmdEndQuery))gdpa(s_device, "vkCmdEndQuery");
    pGetQueryPoolResults = (decltype(pGetQueryPoolResults))gdpa(s_device, "vkGetQueryPoolResults");
    pCmdWriteTimestamp = (decltype(pCmdWriteTimestamp))gdpa(s_device, "vkCmdWriteTimestamp");
    if (!pCreateImageView2 || !pResetDescPool || !pCmdSetBlendConstants) return false;

    struct VkDSLBinding { uint32_t binding, descType, descCnt, stageFlags; const void* pImm; };
    std::vector<VkDSLBinding> bnds;
    for (uint32_t i = 0; i < 12; i++) bnds.push_back({i, 8 /*UNIFORM_BUFFER_DYNAMIC*/, 1, 0x11, nullptr});
    for (uint32_t i = 0; i < 16; i++) bnds.push_back({16u + i, 1 /*COMBINED_IMAGE_SAMPLER*/, 1, 0x11, nullptr});
    for (uint32_t i = 0; i < 16; i++) bnds.push_back({32u + i, 1 /*COMBINED_IMAGE_SAMPLER 3D*/, 1, 0x11, nullptr});
    struct VkDSLCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t cnt; const VkDSLBinding* pB; };
    VkDSLCI dslci{32, nullptr, 0, (uint32_t)bnds.size(), bnds.data()};
    if (pCreateDSL(s_device, &dslci, nullptr, &s_gpu_dsl) != 0) return false;

    VkDescriptorSetLayout dsls[2] = {s_gpu_dsl, s_gpu_dsl};
    struct VkPipeLayoutCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t setCnt; const VkDescriptorSetLayout* pSets; uint32_t pcCnt; const void* pPC; };
    VkPipeLayoutCI plci{30, nullptr, 0, 2, dsls, 0, nullptr};
    if (pCreatePipeLayout(s_device, &plci, nullptr, &s_gpu_pipe_layout) != 0) return false;

    struct VkDescPoolSize { uint32_t type, cnt; };
    VkDescPoolSize ps[2] = {{8 /*UNIFORM_BUFFER_DYNAMIC*/, 262144}, {1, 524288}};
    struct VkDescPoolCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t maxSets, poolSzCnt; const VkDescPoolSize* pPoolSizes; };
    VkDescPoolCI dpci{33, nullptr, 0, 16384, 2, ps};
    for (int si = 0; si < 2; si++) {
        if (pCreateDescPool(s_device, &dpci, nullptr, &s_gpu_desc_pools[si]) != 0) return false;
    }
    s_gpu_desc_pool = s_gpu_desc_pools[0];

    auto mk_buf = [&](size_t sz, uint32_t usage, VkBuffer& b, VkDeviceMemory& m, uint8_t*& mapped) -> bool {
        VkBufferCreateInfo bci{12, nullptr, 0, sz, usage, 0, 0, nullptr};
        if (pCreateBuf2(s_device, &bci, nullptr, &b) != 0) return false;
        VkMemoryRequirements r{}; pGetBufReq2(s_device, b, &r);
        uint32_t mi = find_mem_type(s_mem_props, r.memoryTypeBits, 0xE);
        if (mi == UINT32_MAX) mi = find_mem_type(s_mem_props, r.memoryTypeBits, 0x6);
        VkMemoryAllocateInfo ai{5, nullptr, r.size, mi};
        if (pAllocMem2(s_device, &ai, nullptr, &m) != 0) return false;
        if (pBindBuf2(s_device, b, m, 0) != 0) return false;
        void* p = nullptr;
        if (pMapMem2(s_device, m, 0, r.size, 0, &p) != 0) return false;
        mapped = (uint8_t*)p;
        memset(mapped, 0, 4096);
        return true;
    };
    for (int si = 0; si < 2; si++) {
        if (!mk_buf(GPU_VB_BYTES, 0x80, s_gpu_vbs[si], s_gpu_vb_mems[si], s_gpu_vb_mappeds[si])) return false;
        if (!mk_buf(GPU_IB_BYTES, 0x40, s_gpu_ibs[si], s_gpu_ib_mems[si], s_gpu_ib_mappeds[si])) return false;
        if (!mk_buf(GPU_UB_BYTES, 0x10, s_gpu_ubs[si], s_gpu_ub_mems[si], s_gpu_ub_mappeds[si])) return false;
    }
    s_gpu_vb = s_gpu_vbs[0]; s_gpu_vb_mem = s_gpu_vb_mems[0]; s_gpu_vb_mapped = s_gpu_vb_mappeds[0];
    s_gpu_ib = s_gpu_ibs[0]; s_gpu_ib_mem = s_gpu_ib_mems[0]; s_gpu_ib_mapped = s_gpu_ib_mappeds[0];
    s_gpu_ub = s_gpu_ubs[0]; s_gpu_ub_mem = s_gpu_ub_mems[0]; s_gpu_ub_mapped = s_gpu_ub_mappeds[0];

    VkImageCreateInfo pici{14, nullptr, 0, 1, 44 /*B8G8R8A8_UNORM*/, {1280, 720, 1}, 1, 1, 1, 0, 0x3 /*TSRC|TDST*/, 0, 0, nullptr, 0};
    if (pCreateImg2(s_device, &pici, nullptr, &s_gpu_pres_img) == 0) {
        VkMemoryRequirements pr{}; pGetImgReq2(s_device, s_gpu_pres_img, &pr);
        uint32_t dmt = find_mem_type(s_mem_props, pr.memoryTypeBits, 0x1);
        if (dmt == UINT32_MAX) dmt = find_mem_type(s_mem_props, pr.memoryTypeBits, 0);
        VkMemoryAllocateInfo pmai{5, nullptr, pr.size, dmt};
        if (pAllocMem2(s_device, &pmai, nullptr, &s_gpu_pres_mem) == 0) pBindImg2(s_device, s_gpu_pres_img, s_gpu_pres_mem, 0);
    }
    // Create 16x16x16 Identity 3D Color-Grading LUT
    {
        VkImageCreateInfo lci{14, nullptr, 0, 2 /*3D*/, 37 /*RGBA8_UNORM*/, {16, 16, 16}, 1, 1, 1, 0, 0x6 /*TDST|SAMPLED*/, 0, 0, nullptr, 0};
        if (pCreateImg2(s_device, &lci, nullptr, &s_lut3d_img) == 0) {
            VkMemoryRequirements lr{}; pGetImgReq2(s_device, s_lut3d_img, &lr);
            uint32_t lmt = find_mem_type(s_mem_props, lr.memoryTypeBits, 0x1);
            if (lmt == UINT32_MAX) lmt = find_mem_type(s_mem_props, lr.memoryTypeBits, 0);
            VkMemoryAllocateInfo lmai{5, nullptr, lr.size, lmt};
            if (pAllocMem2(s_device, &lmai, nullptr, &s_lut3d_mem) == 0 && pBindImg2(s_device, s_lut3d_img, s_lut3d_mem, 0) == 0) {
                VkImageViewCreateInfo lvi{15, nullptr, 0, s_lut3d_img, 2 /*3D*/, 37, {0,0,0,0}, {1, 0, 1, 0, 1}};
                pCreateImageView2(s_device, &lvi, nullptr, &s_lut3d_view);
                uint8_t lut_px[16 * 16 * 16 * 4];
                for (int z = 0; z < 16; z++) for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
                    int idx = ((z * 16 + y) * 16 + x) * 4;
                    lut_px[idx + 0] = (uint8_t)((x * 255 + 7) / 15);
                    lut_px[idx + 1] = (uint8_t)((y * 255 + 7) / 15);
                    lut_px[idx + 2] = (uint8_t)((z * 255 + 7) / 15);
                    lut_px[idx + 3] = 255;
                }
                if (!s_up_mapped) ensure_upload_res(1280, 720);
                if (s_up_mapped) {
                    memcpy(s_up_mapped, lut_px, sizeof(lut_px));
                    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
                    struct VkImgBarrier { uint32_t sType; const void* pNext; uint32_t sa,da,ol,nl,sq,dq; VkImage img; uint32_t asp,bm,lc,bl,layc; };
                    struct VkBufImgCopy { uint64_t off; uint32_t rl,ih,asp,mip,bl,layc; int32_t o[3]; uint32_t e[3]; };
                    struct VkSubmit { uint32_t sType; const void* pNext; uint32_t wc; const void* pw,*pm; uint32_t cbc; const VkCommandBuffer* pcb; uint32_t sc; const void* ps; };
                    pResetFences(s_device, 1, &s_fence); pResetCB(s_cmd_buf, 0);
                    VkCBBegin bi{42, nullptr, 1, nullptr}; pBeginCB(s_cmd_buf, &bi);
                    VkImgBarrier b1{45, nullptr, 0, 0x1000, 0, 7, ~0u, ~0u, s_lut3d_img, 1, 0, 1, 0, 1};
                    pCmdBarrier(s_cmd_buf, 0x1, 0x1000, 0, 0, nullptr, 0, nullptr, 1, &b1);
                    VkBufImgCopy bic{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {16, 16, 16}};
                    pCmdCopyBufToImg(s_cmd_buf, s_up_buf, s_lut3d_img, 7, 1, &bic);
                    VkImgBarrier b2{45, nullptr, 0x1000, 0x20, 7, 5, ~0u, ~0u, s_lut3d_img, 1, 0, 1, 0, 1};
                    pCmdBarrier(s_cmd_buf, 0x1000, 0x80, 0, 0, nullptr, 0, nullptr, 1, &b2);
                    pEndCB(s_cmd_buf);
                    VkSubmit si{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
                    pQueueSubmit(s_queue, 1, &si, s_fence);
                    pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
                }
            }
        }
        typedef VkResult (*PFN_cs)(VkDevice, const void*, const void*, VkSampler*);
        auto pCS = (PFN_cs)gdpa(s_device, "vkCreateSampler");
        if (pCS) {
            struct VkSampCI { uint32_t s; const void* p; VkFlags f; uint32_t mag,min,mip,u,v,w; float lb; uint32_t ae; float ma; uint32_t ce,co; float nl,xl; uint32_t bc,unc; }
                sci{31, nullptr, 0, 1, 1, 0, 2, 2, 2, 0.f, 0, 1.f, 0, 0, 0.f, 0.f, 0, 0};
            pCS(s_device, &sci, nullptr, &s_lut3d_sampler);
        }
    }
    if (pCreateQueryPool && !s_occ_query_pools[0]) {
        struct VkQueryPoolCI { uint32_t sType; const void* pNext; VkFlags flags; uint32_t queryType, queryCount; VkFlags stats; };
        VkQueryPoolCI qpci{11, nullptr, 0, 0 /*OCCLUSION*/, MAX_OCC_QUERIES, 0};
        for (int si = 0; si < 2; si++) {
            if (pCreateQueryPool(s_device, &qpci, nullptr, &s_occ_query_pools[si]) != 0) s_occ_query_pools[si] = 0;
        }
        s_occ_query_pool = s_occ_query_pools[0];
        if (s_occ_query_pool) LOGI("[NVN-VK-OCC] Created 2x VkQueryPool (OCCLUSION, count=%u)!", MAX_OCC_QUERIES);
        if (s_ts_valid_bits > 0 && pCmdWriteTimestamp) {
            VkQueryPoolCI tspci{11, nullptr, 0, 2 /*TIMESTAMP*/, 128, 0};
            for (int si = 0; si < 2; si++) {
                if (pCreateQueryPool(s_device, &tspci, nullptr, &s_ts_query_pools[si]) != 0) s_ts_query_pools[si] = 0;
            }
            if (s_ts_query_pools[0]) LOGI("[NVN-VK-TS] Created 2x VkQueryPool (TIMESTAMP, valid_bits=%u)!", s_ts_valid_bits);
        }
    }
    if (pCreatePipelineCache && !s_pipe_cache) {
        std::vector<uint8_t> blob;
        if (FILE* pf = fopen(ac2_paths::pipe_cache(), "rb")) {
            fseek(pf, 0, SEEK_END); long sz = ftell(pf); fseek(pf, 0, SEEK_SET);
            if (sz > 0 && sz < 64 * 1024 * 1024) { blob.resize((size_t)sz); if (fread(blob.data(), 1, (size_t)sz, pf) != (size_t)sz) blob.clear(); }
            fclose(pf);
        }
        struct VkPCCI { uint32_t sType; const void* pNext; VkFlags flags; size_t initSz; const void* pInit; };
        VkPCCI pcci{17, nullptr, 0, blob.size(), blob.empty() ? nullptr : blob.data()};
        if (pCreatePipelineCache(s_device, &pcci, nullptr, &s_pipe_cache) == 0) {
            LOGI("[NVN-VK-PCACHE] Loaded VkPipelineCache (%zu bytes)!", blob.size());
        } else s_pipe_cache = 0;
    }
    s_gpu_res_ready = true;
    LOGI("[NVN-VK-GPU] >>> Real GPU Pipeline Resources READY (32MB VB, 8MB IB, 16MB UB, 2-Set DSL) <<<");
    return true;
}

static uint64_t hash_shader_content(const void* data, const void* ctrl, maxwell_spv::Stage st) {
    const uint8_t* db = (const uint8_t*)data;
    const uint32_t* uc = (const uint32_t*)data;
    uint32_t prefix = (uc[0] == 0x12345678u) ? 0x30u : 0u;
    uint32_t code_sz = 0, const_sz = 0;
    uintptr_t cp = (uintptr_t)ctrl;
    if (cp >= 0x40000000ULL && cp < 0x8000000000ULL && (cp & 3ULL) == 0 && *(const uint32_t*)ctrl == 0x98761234u) {
        const uint8_t* cb = (const uint8_t*)ctrl;
        code_sz = *(const uint32_t*)(cb + 0x6f8);
        const_sz = *(const uint32_t*)(cb + 0x6fc);
    }
    size_t total = (size_t)prefix + (size_t)code_sz + (size_t)const_sz;
    if (code_sz == 0 || total < 0x40u || total > 0x20000u) total = 0x100u;
    uint64_t h = 14695981039346656037ULL ^ ((uint64_t)st * 0x9e3779b97f4a7c15ULL);
    h = (h ^ total) * 1099511628211ULL;
    h = (h ^ code_sz) * 1099511628211ULL;
    h = (h ^ const_sz) * 1099511628211ULL;
    // Fast header + evenly spaced 8-byte word sampling across full shader body
    size_t hdr_n = (total < 128u) ? (total & ~7u) : 128u;
    for (size_t off = 0; off < hdr_n; off += 8u) {
        uint64_t w; memcpy(&w, db + off, 8);
        h = (h ^ w) * 1099511628211ULL;
    }
    if (total > 128u) {
        size_t body = total - 128u;
        size_t step = (body > 512u) ? ((body / 64u) & ~7u) : 8u;
        if (step < 8u) step = 8u;
        for (size_t off = 128u; off + 8u <= total; off += step) {
            uint64_t w; memcpy(&w, db + off, 8);
            h = (h ^ w) * 1099511628211ULL;
        }
        uint64_t tail; memcpy(&tail, db + ((total - 8u) & ~7u), 8);
        h = (h ^ tail) * 1099511628211ULL;
    }
    return h;
}

static GpuShaderEntry* get_gpu_shader(const void* data, const void* ctrl, maxwell_spv::Stage st) {
    if (!data || (uintptr_t)data < 0x40000000ULL || (uintptr_t)data >= 0x8000000000ULL) return nullptr;
    uint64_t key = hash_shader_content(data, ctrl, st);
    auto it = s_gpu_sh_cache.find(key);
    if (it != s_gpu_sh_cache.end()) return it->second.mod ? &it->second : nullptr;

    GpuShaderEntry ent{};
    ent.info = maxwell_spv::compile_nvn_shader(data, ctrl, st);
    if (ent.info.ok) {
        struct VkShaderModuleCI { uint32_t sType; const void* pNext; VkFlags flags; size_t codeSize; const uint32_t* pCode; };
        VkShaderModuleCI ci{16, nullptr, 0, ent.info.spirv.size() * 4, ent.info.spirv.data()};
        if (pCreateShaderModule(s_device, &ci, nullptr, &ent.mod) != 0) ent.mod = 0;
    }
    LOGI("[NVN-VK-SHCOMP] st=%d data=%p ok=%d mod=0x%llx spv=%zuB ubo=0x%x tex=0x%x attr=0x%x int=0x%x",
         (int)st, data, ent.info.ok ? 1 : 0, (unsigned long long)ent.mod, ent.info.spirv.size() * 4,
         ent.info.used_ubo_mask, ent.info.used_tex_mask, ent.info.input_attr_mask, ent.info.int_attr_mask);
    s_gpu_sh_cache[key] = std::move(ent);
    auto& ref = s_gpu_sh_cache[key];
    return ref.mod ? &ref : nullptr;
}

static GpuRtEntry* get_or_create_rt(uint64_t key, int w, int h, int nvn_fmt, bool force_depth) {
    if (!key || w <= 0 || h <= 0 || w > 4096 || h > 4096) return nullptr;
    s_rt_orig_dims[key] = {w, h};
    int sw = w, sh = h;
    if (w == 1280 && h == 720 && key != s_last_pres_rt_key) { sw = 960; sh = 540; }
    else if (w == 640 && h == 360) { sw = 480; sh = 270; }
    else if (w == 4096 && h == 1024) { sw = 2048; sh = 512; }
    bool is_d = false;
    uint32_t vk_fmt = nvn_rt_to_vk_fmt(nvn_fmt, &is_d);
    if (force_depth && !is_d) { is_d = true; vk_fmt = 126; }
    auto it = s_gpu_rt_cache.find(key);
    if (it != s_gpu_rt_cache.end() && it->second.w == sw && it->second.h == sh && it->second.vk_fmt == vk_fmt) {
        return &it->second;
    }
    GpuRtEntry ent{};
    ent.w = sw; ent.h = sh; ent.fmt = nvn_fmt; ent.vk_fmt = vk_fmt; ent.is_depth = is_d;
    w = sw; h = sh;
    uint32_t usage = is_d ? 0x26u /*DEPTH_STENCIL|SAMPLED|TRANSFER_DST*/ : 0x17u /*COLOR|SAMPLED|TSRC|TDST*/;
    VkImageCreateInfo ici{14, nullptr, 0, 1, vk_fmt, {(uint32_t)w, (uint32_t)h, 1}, 1, 1, 1, 0, usage, 0, 0, nullptr, 0};
    if (pCreateImg2(s_device, &ici, nullptr, &ent.img) != 0) return nullptr;
    VkMemoryRequirements req{}; pGetImgReq2(s_device, ent.img, &req);
    uint32_t mti = find_mem_type(s_mem_props, req.memoryTypeBits, 0x1);
    if (mti == UINT32_MAX) mti = find_mem_type(s_mem_props, req.memoryTypeBits, 0);
    VkMemoryAllocateInfo mai{5, nullptr, req.size, mti};
    if (pAllocMem2(s_device, &mai, nullptr, &ent.mem) != 0) return nullptr;
    if (pBindImg2(s_device, ent.img, ent.mem, 0) != 0) return nullptr;
    VkImageViewCreateInfo ivci{15, nullptr, 0, ent.img, 1, vk_fmt, {0,0,0,0}, {is_d ? 2u : 1u, 0, 1, 0, 1}};
    if (pCreateImageView2(s_device, &ivci, nullptr, &ent.view) != 0) return nullptr;
    s_gpu_rt_cache[key] = ent;
    LOGI("[NVN-VK-RT-NEW] key=0x%llx %dx%d nvn=0x%x vk=%u depth=%d",
         (unsigned long long)key, w, h, nvn_fmt, vk_fmt, is_d ? 1 : 0);
    return &s_gpu_rt_cache[key];
}

static VkRenderPass get_gpu_rp(int num_c, const uint32_t* c_fmts, bool has_d, uint32_t d_fmt, uint8_t clr_c_mask, bool clr_d, bool dont_care_d = false) {
    uint64_t k = (uint64_t)num_c | ((uint64_t)has_d << 4) | ((uint64_t)clr_c_mask << 8) | ((uint64_t)(clr_d ? 1 : 0) << 12) | ((uint64_t)(dont_care_d ? 1 : 0) << 13);
    for (int i = 0; i < num_c && i < 4; i++) k ^= ((uint64_t)c_fmts[i] << (16 + i * 8));
    k ^= ((uint64_t)d_fmt << 50);
    auto it = s_gpu_rp_cache.find(k);
    if (it != s_gpu_rp_cache.end()) return it->second;

    struct VkAttachDesc { VkFlags f; uint32_t fmt, samp, l, s, sl, ss, il, fl; } atts[5]{};
    struct VkAttachRef { uint32_t a, l; } crefs[4]{}, dref{};
    uint32_t ac = 0;
    for (int i = 0; i < num_c && i < 4; i++) {
        atts[ac] = {0, c_fmts[i], 1, (clr_c_mask & (1u << i)) ? 1u : 0u, 0u, 2u, 2u, 5u, 5u};
        crefs[i] = {ac, 2u};
        ac++;
    }
    if (has_d) {
        atts[ac] = {0, d_fmt, 1, clr_d ? 1u : 0u, dont_care_d ? 1u : 0u, 2u, 2u, 5u, 5u};
        dref = {ac, 3u};
        ac++;
    }
    struct VkSubpassDesc { VkFlags f; uint32_t bp, ic; const void* pi; uint32_t cc; const VkAttachRef* pc; const void* pr; const VkAttachRef* pd; uint32_t pc2; const void* pp; }
        sub{0, 0, 0, nullptr, (uint32_t)num_c, num_c ? crefs : nullptr, nullptr, has_d ? &dref : nullptr, 0, nullptr};
    struct VkSubDep { uint32_t ss, ds, ssm, dsm, sam, dam, df; } deps[2] = {
        {~0u, 0u, 0x1680u, 0x0500u, 0x1520u, 0x0780u, 0u},
        {0u, ~0u, 0x0600u, 0x1080u, 0x0500u, 0x1820u, 0u},
    };
    struct VkRPCI { uint32_t sType; const void* pNext; VkFlags f; uint32_t ac; const VkAttachDesc* pa; uint32_t sc; const VkSubpassDesc* ps; uint32_t dc; const VkSubDep* pd; }
        rpci{38, nullptr, 0, ac, atts, 1, &sub, 2, deps};
    VkRenderPass rp = 0;
    if (pCreateRenderPass(s_device, &rpci, nullptr, &rp) == 0) s_gpu_rp_cache[k] = rp;
    return rp;
}

static VkFramebuffer get_gpu_fb(VkRenderPass rp, int num_v, const VkImageView* views, int w, int h) {
    uint64_t k = fnv64(views, (size_t)num_v * sizeof(VkImageView), (uint64_t)rp ^ ((uint64_t)w << 32) ^ (uint64_t)h);
    auto it = s_gpu_fb_cache.find(k);
    if (it != s_gpu_fb_cache.end()) return it->second;
    struct VkFBCI { uint32_t sType; const void* pNext; VkFlags f; VkRenderPass rp; uint32_t ac; const VkImageView* pa; uint32_t w, h, l; }
        fbci{37, nullptr, 0, rp, (uint32_t)num_v, views, (uint32_t)w, (uint32_t)h, 1};
    VkFramebuffer fb = 0;
    if (pCreateFramebuffer(s_device, &fbci, nullptr, &fb) == 0) {
        s_gpu_fb_cache[k] = fb;
        GpuFbMeta meta{};
        meta.fb = fb;
        meta.num_v = num_v < 5 ? num_v : 5;
        for (int vi = 0; vi < meta.num_v; vi++) meta.views[vi] = views[vi];
        s_gpu_fb_meta[k] = meta;
    }
    return fb;
}

void invalidate_tex_cache(uint64_t key) {
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    auto it = s_vk_tex_cache.find(key);
    if (it != s_vk_tex_cache.end()) it->second.dirty = true;
}

static void retire_key_now_locked(uint64_t key, uint64_t seq) {
    if (!key || key == 0xFFFFFFFFULL) return;
    auto tit = s_vk_tex_cache.find(key);
    if (tit != s_vk_tex_cache.end()) {
        s_retired_tex_queue.push_back({tit->second.img, tit->second.view, tit->second.mem, tit->second.dset, seq});
        s_vk_tex_cache.erase(tit);
    }
    auto rit = s_gpu_rt_cache.find(key);
    if (rit != s_gpu_rt_cache.end()) {
        VkImageView dead_view = rit->second.view;
        s_retired_rt_queue.push_back({rit->second.img, rit->second.view, rit->second.mem, seq});
        s_gpu_rt_cache.erase(rit);
        s_rt_orig_dims.erase(key);
        if (s_last_pres_rt_key == key) s_last_pres_rt_key = 0;
        if (dead_view) {
            std::vector<uint64_t> dead_fb_keys;
            for (const auto& kv : s_gpu_fb_meta) {
                for (int vi = 0; vi < kv.second.num_v; vi++) {
                    if (kv.second.views[vi] == dead_view) {
                        dead_fb_keys.push_back(kv.first);
                        break;
                    }
                }
            }
            for (uint64_t fk : dead_fb_keys) {
                auto fit = s_gpu_fb_cache.find(fk);
                if (fit != s_gpu_fb_cache.end()) {
                    s_retired_fb_queue.push_back({fit->second, seq});
                    s_gpu_fb_cache.erase(fit);
                }
                s_gpu_fb_meta.erase(fk);
            }
        }
    }
}

static void flush_pending_retires_locked() {
    if (s_pending_retire_keys.empty()) return;
    for (uint64_t key : s_pending_retire_keys) {
        retire_key_now_locked(key, s_frame_seq);
    }
    s_pending_retire_keys.clear();
}

void retire_texture(uint64_t key) {
    if (!key || key == 0xFFFFFFFFULL) return;
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    s_pending_retire_keys.push_back(key);
}

void get_mem_stats(size_t* tex_cnt, size_t* rt_cnt, size_t* retired_freed) {
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    if (tex_cnt) *tex_cnt = s_vk_tex_cache.size();
    if (rt_cnt) *rt_cnt = s_gpu_rt_cache.size();
    if (retired_freed) *retired_freed = s_retired_freed_cnt.load(std::memory_order_relaxed);
}

bool execute_gpu_frame(const GpuCmd* cmds, size_t cmd_count,
                       const uint8_t* ubo_arena, size_t ubo_arena_bytes,
                       uint64_t present_rt_key, int present_w, int present_h,
                       void* out_1280x720) {
    static thread_local bool t_vk_pinned = false;
    if (!t_vk_pinned) {
        t_vk_pinned = true;
        unsigned long mask = (1UL << 6) | (1UL << 7);
        long rc = syscall(SYS_sched_setaffinity, 0, sizeof(mask), &mask);
        LOGI("[CPU-PIN] execute_gpu_frame -> A76 cores 6,7 rc=%ld", rc);
    }
    if (!s_vk_ready || !s_pipe_ready || !init_gpu_pipeline_resources()) return false;
    std::lock_guard<std::mutex> lk(s_vk_mtx);
    auto t_vk0 = std::chrono::steady_clock::now();
    if (present_rt_key) s_last_pres_rt_key = present_rt_key;
    uint32_t cur = (uint32_t)(s_frame_seq & 1u), prv = cur ^ 1u;
    s_frame_seq++;
    if (s_fence_submitted[cur]) {
        pWaitFences(s_device, 1, &s_fences[cur], 1, 5000000000ULL);
        s_fence_submitted[cur] = false;
    }
    if (s_frame_seq >= 4) {
        drain_retired_vk_locked(s_frame_seq - 4);
    }
    s_cmd_buf = s_cmd_bufs[cur];
    s_fence = s_fences[cur];
    s_rt_image = s_rt_images[cur];
    s_rt_init_layout = s_rt_init_layouts[cur];
    s_readback_buf = s_readback_bufs[cur];
    s_gpu_desc_pool = s_gpu_desc_pools[cur];
    s_gpu_vb = s_gpu_vbs[cur]; s_gpu_vb_mapped = s_gpu_vb_mappeds[cur];
    s_gpu_ib = s_gpu_ibs[cur]; s_gpu_ib_mapped = s_gpu_ib_mappeds[cur];
    s_gpu_ub = s_gpu_ubs[cur]; s_gpu_ub_mapped = s_gpu_ub_mappeds[cur];
    s_occ_query_pool = s_occ_query_pools[cur];

    static const uint8_t k_white[4] = {255, 255, 255, 255};
    VkTexCacheEntry* fallback_tex = get_or_upload_vk_tex(0xFFFFFFFFULL, 1, 1, k_white);
    if (!fallback_tex) return false;

    for (auto& kv : s_gpu_rt_cache) kv.second.cleared_this_frame = false;
    size_t ub_copy = (ubo_arena_bytes < GPU_UB_BYTES) ? ubo_arena_bytes : GPU_UB_BYTES;
    if (ub_copy > 0 && ubo_arena) memcpy(s_gpu_ub_mapped, ubo_arena, ub_copy);

    auto t_pre0 = std::chrono::steady_clock::now();
    // Pre-create all referenced RTs & upload RAM textures before beginning CB
    std::vector<GpuRtEntry*> need_init_rts;
    std::unordered_map<uint64_t, VkImageView> ram_tex_views;
    for (size_t ci = 0; ci < cmd_count; ci++) {
        const auto& c = cmds[ci];
        if (c.type == GpuCmd::SET_RT) {
            for (int i = 0; i < c.num_colors && i < 4; i++) {
                auto* rt = get_or_create_rt(c.rt_color_keys[i], c.rt_color_w[i], c.rt_color_h[i], c.rt_color_fmt[i], false);
                if (rt && !rt->layout_init) need_init_rts.push_back(rt);
            }
            if (c.rt_depth_key) {
                auto* rt = get_or_create_rt(c.rt_depth_key, c.rt_depth_w, c.rt_depth_h, c.rt_depth_fmt, true);
                if (rt && !rt->layout_init) need_init_rts.push_back(rt);
            }
        } else if (c.type == GpuCmd::CLEAR_TEX) {
            if (c.rt_color_keys[0] && c.rt_color_w[0] > 0 && c.rt_color_h[0] > 0) {
                auto* rt = get_or_create_rt(c.rt_color_keys[0], c.rt_color_w[0], c.rt_color_h[0], c.rt_color_fmt[0], false);
                if (rt && !rt->layout_init) need_init_rts.push_back(rt);
            }
        } else if (c.type == GpuCmd::COPY_TEX) {
            if (c.rt_color_keys[0] && c.rt_color_w[0] > 0 && c.rt_color_h[0] > 0) {
                auto* rt = get_or_create_rt(c.rt_color_keys[0], c.rt_color_w[0], c.rt_color_h[0], c.rt_color_fmt[0], false);
                if (rt && !rt->layout_init) need_init_rts.push_back(rt);
            }
            if (c.rt_color_keys[1] && c.rt_color_w[1] > 0 && c.rt_color_h[1] > 0) {
                auto* rt = get_or_create_rt(c.rt_color_keys[1], c.rt_color_w[1], c.rt_color_h[1], c.rt_color_fmt[1], false);
                if (rt && !rt->layout_init) need_init_rts.push_back(rt);
            }
        } else if (c.type == GpuCmd::DRAW) {
            for (int s = 0; s < 16; s++) {
                const auto& tr = c.tex[s];
                if (tr.key && !tr.is_rt && tr.rgba && tr.w > 0 && tr.h > 0) {
                    if (ram_tex_views.find(tr.key) == ram_tex_views.end()) {
                        uint32_t vfmt = (tr.fmt == 0x26) ? 38u /*RGBA8_SNORM*/ : 37u;
                        VkTexCacheEntry* e = get_or_upload_vk_tex(tr.key, tr.w, tr.h, tr.rgba, vfmt);
                        if (e) ram_tex_views[tr.key] = e->view;
                    }
                }
            }
        }
    }

    auto t_pre1 = std::chrono::steady_clock::now();
    double ms_pre = std::chrono::duration<double, std::milli>(t_pre1 - t_pre0).count();
    double ms_vbib = 0.0, ms_pipe = 0.0, ms_desc = 0.0, ms_cmd = 0.0;
    uint32_t ds_hit_cnt = 0, ds_miss_cnt = 0, rp_begin_cnt = 0;

    pResetFences(s_device, 1, &s_fence);
    pResetCB(s_cmd_buf, 0);
    if (s_ds_pool_used[cur] + 512u >= 16380u) {
        pResetDescPool(s_device, s_gpu_desc_pool, 0);
        s_ds_pool_used[cur] = 0;
        s_ds_gen[cur]++;
        if (s_ds_gen[cur] == 0) { memset(s_ds_cache[cur], 0, sizeof(s_ds_cache[cur])); s_ds_gen[cur] = 1; }
    }

    struct VkCBBegin { uint32_t sType; const void* pNext; uint32_t flags; const void* inh; };
    struct VkImgBarrier { uint32_t sType; const void* pNext; uint32_t sa, da, ol, nl, sq, dq; VkImage img; uint32_t asp, bm, lc, bl, layc; };
    struct VkClearVal { union { float f[4]; struct { float d; uint32_t s; } ds; }; };
    struct VkRPBegin { uint32_t sType; const void* pNext; VkRenderPass rp; VkFramebuffer fb; int32_t x, y; uint32_t w, h, clrCnt; const VkClearVal* pClr; };
    struct VkVP { float x, y, w, h, minD, maxD; };
    struct VkSc { int32_t x, y; uint32_t w, h; };
    struct VkDescSetAlloc { uint32_t sType; const void* pNext; VkDescriptorPool pool; uint32_t cnt; const VkDescriptorSetLayout* pL; };
    struct VkDescImgInfo { VkSampler smp; VkImageView view; uint32_t layout; };
    struct VkDescBufInfo { VkBuffer buf; VkDeviceSize off, range; };
    struct VkWriteDS { uint32_t sType; const void* pNext; VkDescriptorSet dst; uint32_t bind, arr, cnt, type; const VkDescImgInfo* pImg; const VkDescBufInfo* pBuf; const void* pTex; };
    struct VkImgBlit { uint32_t sA,sM,sB,sL; int32_t sO[2][3]; uint32_t dA,dM,dB,dL; int32_t dO[2][3]; };
    struct VkBufImgCopy { uint64_t off; uint32_t rl, ih, asp, mip, bl, lc; int32_t o[3]; uint32_t e[3]; };
    struct VkSubmit { uint32_t sType; const void* pNext; uint32_t wc; const void* pw,*pm; uint32_t cbc; const VkCommandBuffer* pcb; uint32_t sc; const void* ps; };

    VkCBBegin cbbi{42, nullptr, 1, nullptr};
    pBeginCB(s_cmd_buf, &cbbi);
    uint64_t cur_ts_pool = s_ts_query_pools[cur];
    uint32_t ts_idx = 0;
    std::vector<RpProf> frame_rp_prof;
    frame_rp_prof.reserve(40);
    uint32_t rp_draws = 0, rp_t0 = UINT32_MAX, rp_fs_draws = 0, rp_nocull = 0, rp_max_vs = 0, rp_max_fs = 0, rp_occ_cnt = 0, rp_dt_cnt = 0, rp_dw_cnt = 0, rp_df_mask = 0;
    uint64_t rp_tris = 0;
    if (cur_ts_pool && pCmdResetQueryPool && pCmdWriteTimestamp) {
        pCmdResetQueryPool(s_cmd_buf, cur_ts_pool, 0, 128);
        pCmdWriteTimestamp(s_cmd_buf, 0x1 /*TOP_OF_PIPE*/, cur_ts_pool, ts_idx++);
    }
    static constexpr bool k_enable_hw_occ = false;
    if (k_enable_hw_occ && s_occ_query_pool && pCmdResetQueryPool) {
        pCmdResetQueryPool(s_cmd_buf, s_occ_query_pool, 0, MAX_OCC_QUERIES);
    }

    for (auto* rt : need_init_rts) {
        if (rt->layout_init) continue;
        uint32_t asp = rt->is_depth ? ((rt->vk_fmt == 129 || rt->vk_fmt == 130) ? 6u : 2u) : 1u;
        VkImgBarrier bar{45, nullptr, 0, 0x20, 0, 5 /*SHADER_READ_ONLY*/, ~0u, ~0u, rt->img, asp, 0, 1, 0, 1};
        pCmdBarrier(s_cmd_buf, 0x1, 0x80, 0, 0, nullptr, 0, nullptr, 1, &bar);
        rt->layout_init = true;
    }
    static bool s_left_menu_659 = false;
    static std::unordered_map<uint64_t, bool> s_wiped_pres_659;
    if (cmd_count >= 700) s_left_menu_659 = true;
    if (s_left_menu_659 && present_rt_key && !s_wiped_pres_659[present_rt_key] && pCmdClearColorImage) {
        auto pit_clr = s_gpu_rt_cache.find(present_rt_key);
        if (pit_clr != s_gpu_rt_cache.end() && pit_clr->second.img && !pit_clr->second.is_depth && pit_clr->second.layout_init) {
            s_wiped_pres_659[present_rt_key] = true;
            float zrgba[4] = {0.f, 0.f, 0.f, 0.f};
            struct { uint32_t asp, bm, lc, bl, layc; } rng{1, 0, 1, 0, 1};
            VkImgBarrier b1{45, nullptr, 0x420u, 0x1000u, 5u, 7u, ~0u, ~0u, pit_clr->second.img, 1, 0, 1, 0, 1};
            pCmdBarrier(s_cmd_buf, 0x480u, 0x1000u, 0, 0, nullptr, 0, nullptr, 1, &b1);
            pCmdClearColorImage(s_cmd_buf, pit_clr->second.img, 7u, zrgba, 1, &rng);
            VkImgBarrier b2{45, nullptr, 0x1000u, 0x420u, 7u, 5u, ~0u, ~0u, pit_clr->second.img, 1, 0, 1, 0, 1};
            pCmdBarrier(s_cmd_buf, 0x1000u, 0x480u, 0, 0, nullptr, 0, nullptr, 1, &b2);
        }
    }

    size_t vb_head = 0, ib_head = 0;
    struct FlatBufSlot { uintptr_t ptr; size_t sz1, sz2; VkDeviceSize off; uint32_t gen; };
    static FlatBufSlot s_ib_flat[4096]{}, s_vb_flat[8192]{};
    static uint32_t s_flat_gen = 1;
    s_flat_gen++;
    if (s_flat_gen == 0) {
        memset(s_ib_flat, 0, sizeof(s_ib_flat));
        memset(s_vb_flat, 0, sizeof(s_vb_flat));
        s_flat_gen = 1;
    }
    auto flat_hash = [](uintptr_t p, size_t s1, size_t s2) -> uint64_t {
        uint64_t h = (uint64_t)p * 11400714819323198485ULL;
        h ^= (uint64_t)s1 * 14029467366897019727ULL;
        h ^= (uint64_t)s2 * 1609587929392839161ULL;
        return h ^ (h >> 32);
    };
    VkDescriptorSet last_bind_s0 = 0, last_bind_s1 = 0;
    uint32_t last_dyn_offs[24]{};
    bool has_bound_ds = false;
    bool has_dyn_vp = false, has_dyn_sc = false, has_dyn_bc = false;
    float last_vp[6]{}; int32_t last_sc_v[4]{}; float last_bc[4]{};
    uint32_t last_nb = UINT32_MAX; VkDeviceSize last_bind_offs[8]{};
    VkDeviceSize last_ib_off = ~(VkDeviceSize)0; uint32_t last_ib_type = UINT32_MAX;
    int cur_nc = 0; GpuRtEntry* cur_c[4]{}; GpuRtEntry* cur_d = nullptr;
    uint64_t cur_c_keys[4]{}; uint64_t cur_d_key = 0;
    int cur_w = 1280, cur_h = 720, cur_orig_w = 1280, cur_orig_h = 720;
    uint8_t pend_clr_c = 0; float pend_c_val[4][4]{};
    bool pend_clr_d = false; float pend_d_val = 0.0f;
    bool in_rp = false;
    bool occ_pending_begin = false;
    bool occ_active = false;
    uint32_t occ_qidx = 0;
    uint32_t occ_ended_unreported = UINT32_MAX;
    std::vector<PendingOccQuery> frame_occ_queries;
    frame_occ_queries.reserve(512);
    uint64_t cur_rp_fmt_key = 0;
    VkRenderPass cur_rp_for_pipe = 0;
    bool cur_rp_has_d = false;
    VkPipeline last_pipe = 0;
    uint32_t drawn_cnt = 0, total_draw_cmds = 0;
    uint32_t sk_sh = 0, sk_rp = 0, sk_ib = 0, sk_vb = 0, sk_pipe = 0, sk_desc = 0;
    uint64_t last_color_rt_key = 0;
    uint64_t main_3d_rt_key = 0;
    bool dbg_3d_done = false, dbg_sky_done = false;
    static int s_gpu_log = 0;
    bool trace_frame = (s_gpu_log == 0 || s_gpu_log == 2);
    int trace_left = trace_frame ? 20 : 0;
    bool deep480 = false;
    static bool s_rts_dumped_654 = false;
    static bool s_char_dumped_620 = false;
    bool dump_char_now = false;
    bool dump_lab_now = false;
    bool probe480 = false;
    (void)s_char_dumped_620; (void)s_rts_dumped_654;
    bool p480_3d_logged = false;
    bool lab_det_room = false, lab_det_char = false;
    int pres_vp_w = 0, pres_vp_h = 0;

    size_t cur_ci = 0;
    int8_t skip_nc0_d_state = -1;
    auto is_depth_read_after_rp = [&](size_t start_ci, bool from_draw, uint64_t d_key) -> bool {
        if (!d_key) return false;
        size_t k = start_ci;
        if (from_draw) {
            while (k < cmd_count && (cmds[k].type == GpuCmd::DRAW || cmds[k].type == GpuCmd::QUERY_RESET || cmds[k].type == GpuCmd::QUERY_REPORT)) {
                k++;
            }
        }
        uint64_t sim_d = d_key;
        for (; k < cmd_count; k++) {
            const auto& sc = cmds[k];
            if (sc.type == GpuCmd::SET_RT) {
                sim_d = sc.rt_depth_key;
            } else if (sc.type == GpuCmd::CLEAR_DEPTH) {
                if (sim_d == d_key) return false;
            } else if (sc.type == GpuCmd::CLEAR_TEX) {
                if (sc.rt_color_keys[0] == d_key) return false;
            } else if (sc.type == GpuCmd::COPY_TEX) {
                if (sc.rt_color_keys[0] == d_key) return true;
            } else if (sc.type == GpuCmd::DRAW) {
                if (sim_d == d_key) return true;
                for (int s = 0; s < 16; s++) {
                    if (sc.tex[s].is_rt && sc.tex[s].key == d_key) return true;
                }
            }
        }
        return false;
    };
    auto rp_needs_depth_attachment = [&](size_t start_ci) -> bool {
        if (!cur_d) return false;
        if (cur_nc == 0 || pend_clr_d || !cur_d->cleared_this_frame) return true;
        for (size_t k = start_ci; k < cmd_count; k++) {
            const auto& sc = cmds[k];
            if (sc.type == GpuCmd::SET_RT || sc.type == GpuCmd::CLEAR_COLOR ||
                sc.type == GpuCmd::CLEAR_DEPTH || sc.type == GpuCmd::CLEAR_TEX ||
                sc.type == GpuCmd::COPY_TEX) break;
            if (sc.type == GpuCmd::DRAW) {
                if (sc.count == 0 || !sc.vs_data) continue;
                bool uses_dw = (sc.ds_state & 2ULL) != 0ULL;
                bool uses_dt = ((sc.ds_state & 1ULL) != 0ULL) && (((sc.ds_state >> 4) & 0xFULL) != 8ULL);
                if (uses_dw || uses_dt) return true;
            }
        }
        return false;
    };
    auto flush_rp_begin = [&](bool from_draw = false) {
        if (in_rp) return true;
        if (cur_nc == 0 && !cur_d) return false;
        bool rp_use_d = from_draw ? rp_needs_depth_attachment(cur_ci) : (cur_d != nullptr);
        if (cur_nc == 0 && !rp_use_d) return false;
        uint32_t c_fmts[4]{}; VkImageView views[5]{}; int nv = 0;
        VkClearVal clrs[5]{};
        cur_rp_fmt_key = (uint64_t)cur_nc | ((uint64_t)(rp_use_d ? 1 : 0) << 4);
        for (int i = 0; i < cur_nc && i < 4; i++) {
            c_fmts[i] = cur_c[i]->vk_fmt;
            views[nv] = cur_c[i]->view;
            memcpy(clrs[nv].f, pend_c_val[i], 16);
            cur_rp_fmt_key ^= ((uint64_t)c_fmts[i] << (16 + i * 8));
            nv++;
        }
        bool do_clr_d = pend_clr_d;
        float d_clear_val = pend_d_val;
        if (rp_use_d && !cur_d->cleared_this_frame) {
            do_clr_d = true;
            d_clear_val = 0.0f;
            cur_d->cleared_this_frame = true;
        }
        uint32_t d_fmt = rp_use_d ? cur_d->vk_fmt : 0u;
        if (rp_use_d) {
            views[nv] = cur_d->view;
            clrs[nv].ds.d = d_clear_val; clrs[nv].ds.s = 0;
            cur_rp_fmt_key ^= ((uint64_t)d_fmt << 50);
            nv++;
        }
        bool dont_care_d = rp_use_d && !is_depth_read_after_rp(cur_ci, from_draw, cur_d_key);
        if (s_gpu_log == 1200 || s_gpu_log == 2400) {
            LOGI("[RP-AUDIT f=%d rp=%u] %dx%d nc=%d d=0x%llx(use=%d,fmt=0x%x) c0=0x%llx clr_c=0x%x clr_d=%d store_d=%d from_draw=%d",
                 s_gpu_log, rp_begin_cnt, cur_w, cur_h, cur_nc,
                 (unsigned long long)cur_d_key, rp_use_d ? 1 : 0, cur_d ? cur_d->fmt : 0,
                 (unsigned long long)(cur_nc > 0 ? cur_c_keys[0] : 0),
                 pend_clr_c, do_clr_d ? 1 : 0, dont_care_d ? 0 : 1, from_draw ? 1 : 0);
        }
        VkRenderPass rp = get_gpu_rp(cur_nc, c_fmts, rp_use_d, d_fmt, pend_clr_c, do_clr_d, dont_care_d);
        VkRenderPass rp_pipe = get_gpu_rp(cur_nc, c_fmts, rp_use_d, d_fmt, 0, false, false);
        VkFramebuffer fb = get_gpu_fb(rp, nv, views, cur_w, cur_h);
        if (!rp || !fb) return false;
        VkRPBegin rbi{43, nullptr, rp, fb, 0, 0, (uint32_t)cur_w, (uint32_t)cur_h, (uint32_t)nv, clrs};
        if (cur_ts_pool && pCmdWriteTimestamp && ts_idx < 120) {
            rp_t0 = ts_idx++;
            pCmdWriteTimestamp(s_cmd_buf, 0x1 /*TOP_OF_PIPE*/, cur_ts_pool, rp_t0);
        } else rp_t0 = UINT32_MAX;
        rp_draws = 0; rp_fs_draws = 0; rp_nocull = 0; rp_tris = 0; rp_max_vs = 0; rp_max_fs = 0; rp_occ_cnt = 0; rp_dt_cnt = 0; rp_dw_cnt = 0; rp_df_mask = 0;
        pCmdBeginRenderPass(s_cmd_buf, &rbi, 0);
        rp_begin_cnt++;
        cur_rp_for_pipe = rp_pipe ? rp_pipe : rp;
        cur_rp_has_d = rp_use_d;
        pend_clr_c = 0; pend_clr_d = false;
        in_rp = true; last_pipe = 0;
        has_dyn_vp = false; has_dyn_sc = false; has_dyn_bc = false;
        return true;
    };
    auto flush_rp_end = [&]() {
        if (!in_rp && pend_clr_c == 0 && pend_clr_d) {
            if (cur_d && is_depth_read_after_rp(cur_ci, false, cur_d_key)) {
                if (pCmdClearDepthStencilImage) {
                    float d_val = (!cur_d->cleared_this_frame) ? 0.0f : pend_d_val;
                    uint32_t asp = (cur_d->vk_fmt == 129 || cur_d->vk_fmt == 130) ? 6u : 2u;
                    VkImgBarrier b_in{45, nullptr, 0x420u, 0x1000u, 5u, 7u, ~0u, ~0u, cur_d->img, asp, 0, 1, 0, 1};
                    pCmdBarrier(s_cmd_buf, 0x480u, 0x1000u, 0, 0, nullptr, 0, nullptr, 1, &b_in);
                    struct { uint32_t asp, bm, lc, bl, layc; } rng{asp, 0, 1, 0, 1};
                    struct { float d; uint32_t s; } ds{d_val, 0};
                    pCmdClearDepthStencilImage(s_cmd_buf, cur_d->img, 7u, &ds, 1, &rng);
                    VkImgBarrier b_out{45, nullptr, 0x1000u, 0x420u, 7u, 5u, ~0u, ~0u, cur_d->img, asp, 0, 1, 0, 1};
                    pCmdBarrier(s_cmd_buf, 0x1000u, 0x480u, 0, 0, nullptr, 0, nullptr, 1, &b_out);
                    cur_d->cleared_this_frame = true;
                    pend_clr_d = false;
                } else {
                    flush_rp_begin(false);
                }
            } else {
                pend_clr_d = false;
            }
        } else if (!in_rp && (pend_clr_c || pend_clr_d)) {
            flush_rp_begin(false);
        }
        if (in_rp) {
            if (occ_active && s_occ_query_pool && pCmdEndQuery) {
                pCmdEndQuery(s_cmd_buf, s_occ_query_pool, occ_qidx);
                occ_ended_unreported = occ_qidx;
                occ_qidx++;
                occ_active = false;
            }
            pCmdEndRenderPass(s_cmd_buf);
            if (cur_ts_pool && pCmdWriteTimestamp && rp_t0 != UINT32_MAX && ts_idx < 124) {
                uint32_t rp_t1 = ts_idx++;
                pCmdWriteTimestamp(s_cmd_buf, 0x2000 /*BOTTOM_OF_PIPE*/, cur_ts_pool, rp_t1);
                frame_rp_prof.push_back({cur_w, cur_h, rp_draws, rp_t0, rp_t1, rp_fs_draws, rp_nocull, rp_tris, rp_max_vs, rp_max_fs, cur_rp_has_d, cur_nc > 0, rp_occ_cnt, rp_dt_cnt, rp_dw_cnt});
                rp_t0 = UINT32_MAX;
            }
            if (s_gpu_log == 900 || s_gpu_log == 1200) {
                LOGI("[RP-DS-AUDIT f=%d rp=%u] %dx%d nc=%d d=0x%llx(has=%d) c0=0x%llx draws=%u dt=%u dw=%u df_mask=0x%x",
                     s_gpu_log, (uint32_t)(frame_rp_prof.size() ? frame_rp_prof.size() - 1u : 0u),
                     cur_w, cur_h, cur_nc, (unsigned long long)cur_d_key, cur_rp_has_d ? 1 : 0,
                     (unsigned long long)(cur_nc > 0 ? cur_c_keys[0] : 0),
                     rp_draws, rp_dt_cnt, rp_dw_cnt, rp_df_mask);
            }
            in_rp = false;
            cur_rp_has_d = false;
            last_pipe = 0;
        }
    };

    VkImageView pres_target_view = 0;
    if (present_rt_key) {
        auto pit_v = s_gpu_rt_cache.find(present_rt_key);
        if (pit_v != s_gpu_rt_cache.end()) pres_target_view = pit_v->second.view;
    }
    uint32_t desc_sets_used = 0;
    for (size_t ci = 0; ci < cmd_count; ci++) {
        cur_ci = ci;
        const auto& c = cmds[ci];
        if (c.type == GpuCmd::SET_RT) {
            if (deep480 || ((dump_lab_now || probe480) && ci >= 475)) LOGI("  [LAB-RT ci=%zu f=%d] nc=%d c0=0x%llx(%dx%d:0x%x) d=0x%llx(%dx%d:0x%x)",
                ci, s_gpu_log, c.num_colors, (unsigned long long)c.rt_color_keys[0], c.rt_color_w[0], c.rt_color_h[0], c.rt_color_fmt[0],
                (unsigned long long)c.rt_depth_key, c.rt_depth_w, c.rt_depth_h, c.rt_depth_fmt);
            flush_rp_end();
            skip_nc0_d_state = -1;
            cur_nc = 0; cur_d = nullptr; cur_w = 0; cur_h = 0; cur_orig_w = 0; cur_orig_h = 0;
            for (int i = 0; i < 4; i++) cur_c_keys[i] = 0;
            cur_d_key = 0;
            for (int i = 0; i < c.num_colors && i < 4; i++) {
                auto* rt = get_or_create_rt(c.rt_color_keys[i], c.rt_color_w[i], c.rt_color_h[i], c.rt_color_fmt[i], false);
                if (rt) {
                    cur_c_keys[cur_nc] = c.rt_color_keys[i]; cur_c[cur_nc++] = rt;
                    cur_w = (cur_w == 0) ? rt->w : std::min(cur_w, rt->w);
                    cur_h = (cur_h == 0) ? rt->h : std::min(cur_h, rt->h);
                    cur_orig_w = (cur_orig_w == 0) ? c.rt_color_w[i] : std::min(cur_orig_w, c.rt_color_w[i]);
                    cur_orig_h = (cur_orig_h == 0) ? c.rt_color_h[i] : std::min(cur_orig_h, c.rt_color_h[i]);
                    if (c.rt_color_w[i] >= 960) last_color_rt_key = c.rt_color_keys[i];
                }
            }
            if (c.rt_depth_key) {
                cur_d = get_or_create_rt(c.rt_depth_key, c.rt_depth_w, c.rt_depth_h, c.rt_depth_fmt, true);
                if (cur_d) {
                    cur_d_key = c.rt_depth_key;
                    cur_w = (cur_w == 0) ? cur_d->w : std::min(cur_w, cur_d->w);
                    cur_h = (cur_h == 0) ? cur_d->h : std::min(cur_h, cur_d->h);
                    cur_orig_w = (cur_orig_w == 0) ? c.rt_depth_w : std::min(cur_orig_w, c.rt_depth_w);
                    cur_orig_h = (cur_orig_h == 0) ? c.rt_depth_h : std::min(cur_orig_h, c.rt_depth_h);
                }
            }
        } else if (c.type == GpuCmd::CLEAR_COLOR) {
            if (dump_lab_now || probe480) LOGI("  [LAB-CLRC ci=%zu f=%d] idx=%d key=0x%llx rgba=(%.2f,%.2f,%.2f,%.2f)",
                ci, s_gpu_log, c.clear_idx, (unsigned long long)(c.clear_idx >= 0 && c.clear_idx < cur_nc ? cur_c_keys[c.clear_idx] : 0),
                c.clear_rgba[0], c.clear_rgba[1], c.clear_rgba[2], c.clear_rgba[3]);
            if (c.clear_idx >= 0 && c.clear_idx < cur_nc) {
                if (in_rp) flush_rp_end();
                pend_clr_c |= (uint8_t)(1u << c.clear_idx);
                memcpy(pend_c_val[c.clear_idx], c.clear_rgba, 16);
            }
        } else if (c.type == GpuCmd::CLEAR_DEPTH) {
            if (dump_lab_now || probe480) LOGI("  [LAB-CLRD ci=%zu f=%d] d=0x%llx depth=%.4f",
                ci, s_gpu_log, (unsigned long long)cur_d_key, c.clear_depth);
            if (in_rp) flush_rp_end();
            skip_nc0_d_state = -1;
            pend_clr_d = true; pend_d_val = c.clear_depth;
        } else if (c.type == GpuCmd::CLEAR_TEX) {
            if (deep480 || dump_lab_now || probe480) LOGI("  [LAB-CLRTEX ci=%zu f=%d] key=0x%llx rgba=(%.2f,%.2f,%.2f,%.2f)",
                ci, s_gpu_log, (unsigned long long)c.rt_color_keys[0], c.clear_rgba[0], c.clear_rgba[1], c.clear_rgba[2], c.clear_rgba[3]);
            flush_rp_end();
            auto rtit = s_gpu_rt_cache.find(c.rt_color_keys[0]);
            if (rtit != s_gpu_rt_cache.end() && rtit->second.img) {
                GpuRtEntry& rt = rtit->second;
                uint32_t asp = rt.is_depth ? ((rt.vk_fmt == 129 || rt.vk_fmt == 130) ? 6u : 2u) : 1u;
                VkImgBarrier b_in{45, nullptr, 0x420u, 0x1000u, 5u, 7u, ~0u, ~0u, rt.img, asp, 0, 1, 0, 1};
                pCmdBarrier(s_cmd_buf, 0x480u, 0x1000u, 0, 0, nullptr, 0, nullptr, 1, &b_in);
                struct { uint32_t asp, bm, lc, bl, layc; } rng{asp, 0, 1, 0, 1};
                if (rt.is_depth && pCmdClearDepthStencilImage) {
                    struct { float d; uint32_t s; } ds{c.clear_depth, 0};
                    pCmdClearDepthStencilImage(s_cmd_buf, rt.img, 7u, &ds, 1, &rng);
                } else if (!rt.is_depth && pCmdClearColorImage) {
                    pCmdClearColorImage(s_cmd_buf, rt.img, 7u, c.clear_rgba, 1, &rng);
                }
                VkImgBarrier b_out{45, nullptr, 0x1000u, 0x420u, 7u, 5u, ~0u, ~0u, rt.img, asp, 0, 1, 0, 1};
                pCmdBarrier(s_cmd_buf, 0x1000u, 0x480u, 0, 0, nullptr, 0, nullptr, 1, &b_out);
            }
        } else if (c.type == GpuCmd::COPY_TEX) {
            flush_rp_end();
            auto sit = s_gpu_rt_cache.find(c.rt_color_keys[0]);
            auto dit = s_gpu_rt_cache.find(c.rt_color_keys[1]);
            if (sit != s_gpu_rt_cache.end() && dit != s_gpu_rt_cache.end() && sit->second.img && dit->second.img && pCmdCopyImage) {
                GpuRtEntry& srt = sit->second;
                GpuRtEntry& drt = dit->second;
                uint32_t sasp = srt.is_depth ? ((srt.vk_fmt == 129 || srt.vk_fmt == 130) ? 6u : 2u) : 1u;
                uint32_t dasp = drt.is_depth ? ((drt.vk_fmt == 129 || drt.vk_fmt == 130) ? 6u : 2u) : 1u;
                VkImgBarrier pre[2] = {
                    {45, nullptr, 0x420u, 0x800u, 5u, 6u, ~0u, ~0u, srt.img, sasp, 0, 1, 0, 1},
                    {45, nullptr, 0x420u, 0x1000u, 5u, 7u, ~0u, ~0u, drt.img, dasp, 0, 1, 0, 1}
                };
                pCmdBarrier(s_cmd_buf, 0x480u, 0x1000u, 0, 0, nullptr, 0, nullptr, 2, pre);
                auto od_s = s_rt_orig_dims.count(c.rt_color_keys[0]) ? s_rt_orig_dims[c.rt_color_keys[0]] : std::pair<int,int>{srt.w, srt.h};
                auto od_d = s_rt_orig_dims.count(c.rt_color_keys[1]) ? s_rt_orig_dims[c.rt_color_keys[1]] : std::pair<int,int>{drt.w, drt.h};
                float sxs = (float)srt.w / (float)std::max(1, od_s.first), sys = (float)srt.h / (float)std::max(1, od_s.second);
                float dxs = (float)drt.w / (float)std::max(1, od_d.first), dys = (float)drt.h / (float)std::max(1, od_d.second);
                int32_t sx = std::max(0, (int32_t)(c.scissor[0] * sxs + 0.5f)), sy = std::max(0, (int32_t)(c.scissor[1] * sys + 0.5f));
                int32_t dx = std::max(0, (int32_t)(c.vp[0] * dxs + 0.5f)), dy = std::max(0, (int32_t)(c.vp[1] * dys + 0.5f));
                int32_t sw = (c.scissor[2] > 0) ? (int32_t)(c.scissor[2] * sxs + 0.5f) : (srt.w - sx);
                int32_t sh = (c.scissor[3] > 0) ? (int32_t)(c.scissor[3] * sys + 0.5f) : (srt.h - sy);
                int32_t dw = (c.scissor[2] > 0) ? (int32_t)(c.scissor[2] * dxs + 0.5f) : (drt.w - dx);
                int32_t dh = (c.scissor[3] > 0) ? (int32_t)(c.scissor[3] * dys + 0.5f) : (drt.h - dy);
                sw = std::min(sw, srt.w - sx); sh = std::min(sh, srt.h - sy);
                dw = std::min(dw, drt.w - dx); dh = std::min(dh, drt.h - dy);
                if (sw > 0 && sh > 0 && dw > 0 && dh > 0) {
                    if (sw == dw && sh == dh) {
                        struct { uint32_t asp, mip, bl, lc; } sl{sasp,0,0,1}, dl{dasp,0,0,1};
                        struct { decltype(sl) ss; int32_t so[3]; decltype(dl) ds; int32_t doff[3]; uint32_t ex[3]; } reg{
                            sl, {sx, sy, 0}, dl, {dx, dy, 0}, {(uint32_t)sw, (uint32_t)sh, 1}
                        };
                        pCmdCopyImage(s_cmd_buf, srt.img, 6u, drt.img, 7u, 1, &reg);
                    } else if (pCmdBlitImg) {
                        VkImgBlit bl{sasp,0,0,1, {{sx,sy,0},{sx+sw,sy+sh,1}}, dasp,0,0,1, {{dx,dy,0},{dx+dw,dy+dh,1}}};
                        pCmdBlitImg(s_cmd_buf, srt.img, 6u, drt.img, 7u, 1, &bl, (sasp == 1 && dasp == 1) ? 1u : 0u);
                    }
                }
                VkImgBarrier post[2] = {
                    {45, nullptr, 0x800u, 0x20u, 6u, 5u, ~0u, ~0u, srt.img, sasp, 0, 1, 0, 1},
                    {45, nullptr, 0x1000u, 0x20u, 7u, 5u, ~0u, ~0u, drt.img, dasp, 0, 1, 0, 1}
                };
                pCmdBarrier(s_cmd_buf, 0x1000u, 0x1080u, 0, 0, nullptr, 0, nullptr, 2, post);
            }
        } else if (c.type == GpuCmd::QUERY_RESET) {
            if (occ_active && s_occ_query_pool && pCmdEndQuery) {
                pCmdEndQuery(s_cmd_buf, s_occ_query_pool, occ_qidx);
                occ_qidx++;
                occ_active = false;
            }
            occ_ended_unreported = UINT32_MAX;
            occ_pending_begin = true;
        } else if (c.type == GpuCmd::QUERY_REPORT) {
            if (occ_active && s_occ_query_pool && pCmdEndQuery) {
                pCmdEndQuery(s_cmd_buf, s_occ_query_pool, occ_qidx);
                frame_occ_queries.push_back({occ_qidx, c.query_addr});
                occ_qidx++;
                occ_active = false;
            } else if (occ_ended_unreported != UINT32_MAX) {
                frame_occ_queries.push_back({occ_ended_unreported, c.query_addr});
                occ_ended_unreported = UINT32_MAX;
            } else {
                frame_occ_queries.push_back({UINT32_MAX, c.query_addr});
                occ_pending_begin = false;
            }
        } else if (c.type == GpuCmd::DRAW) {
            total_draw_cmds++;
            if (!k_enable_hw_occ && !in_rp && cur_nc == 0 && cur_d != nullptr) {
                if (skip_nc0_d_state < 0) {
                    skip_nc0_d_state = is_depth_read_after_rp(cur_ci, true, cur_d_key) ? 0 : 1;
                }
                if (skip_nc0_d_state == 1) {
                    pend_clr_d = false;
                    continue;
                }
            }
            if (cur_nc == 0 && cur_d != nullptr && cur_orig_w == 4096 && cur_orig_h == 1024 && c.vp[0] >= 2048.0f && !occ_pending_begin && !occ_active) continue;
            if (c.count == 0 || !c.vs_data || (!c.fs_data && cur_nc > 0 && !occ_pending_begin && !occ_active) || desc_sets_used + 2 > 16380) { sk_desc++; continue; }
            auto* vs = get_gpu_shader(c.vs_data, c.vs_ctrl, maxwell_spv::Stage::Vertex);
            auto* fs = c.fs_data ? get_gpu_shader(c.fs_data, c.fs_ctrl, maxwell_spv::Stage::Fragment) : nullptr;
            if (!vs || (c.fs_data && !fs)) { sk_sh++; continue; }
            if (!flush_rp_begin(true)) { sk_rp++; continue; }

            auto t_d0 = std::chrono::steady_clock::now();
            // Upload Index Buffer (deduplicated within frame)
            VkDeviceSize ib_off = 0;
            uint32_t vk_idx_type = 0; // UINT16
            if (c.indexed) {
                if (!c.idx_ptr) { sk_ib++; continue; }
                size_t ib_bytes = (c.idx_type == 2) ? (size_t)c.count * 4ULL : (size_t)c.count * 2ULL;
                vk_idx_type = (c.idx_type == 2) ? 1u : 0u;
                uint64_t ih = flat_hash((uintptr_t)c.idx_ptr, ib_bytes, (size_t)c.idx_type) & 4095u;
                bool ihit = false; uint32_t islot = (uint32_t)ih;
                for (uint32_t stp = 0; stp < 16; stp++) {
                    uint32_t idx = (uint32_t)((ih + stp) & 4095u);
                    if (s_ib_flat[idx].gen != s_flat_gen) { islot = idx; break; }
                    if (s_ib_flat[idx].ptr == (uintptr_t)c.idx_ptr && s_ib_flat[idx].sz1 == ib_bytes && s_ib_flat[idx].sz2 == (size_t)c.idx_type) {
                        ib_off = s_ib_flat[idx].off; ihit = true; break;
                    }
                }
                if (!ihit) {
                    ib_head = (ib_head + 15ULL) & ~15ULL;
                    if (ib_head + ib_bytes > GPU_IB_BYTES) { sk_ib++; continue; }
                    if (c.idx_type == 0) {
                        const uint8_t* src8 = (const uint8_t*)c.idx_ptr;
                        uint16_t* dst16 = (uint16_t*)(s_gpu_ib_mapped + ib_head);
                        for (uint32_t k = 0; k < c.count; k++) dst16[k] = src8[k];
                    } else {
                        memcpy(s_gpu_ib_mapped + ib_head, c.idx_ptr, ib_bytes);
                    }
                    ib_off = ib_head;
                    s_ib_flat[islot] = {(uintptr_t)c.idx_ptr, ib_bytes, (size_t)c.idx_type, ib_off, s_flat_gen};
                    ib_head += ib_bytes;
                }
            }

            // Upload Vertex Buffers & build VertexInput descriptions
            struct VkVtxBind { uint32_t binding, stride, inputRate; } vbinds[8]{};
            struct VkVtxAttr { uint32_t loc, binding, fmt, offset; } vattrs[16]{};
            uint32_t nb = 0, na = 0;
            int strm_to_bind[8]; for (int i = 0; i < 8; i++) strm_to_bind[i] = -1;
            VkBuffer bind_bufs[8]{}; VkDeviceSize bind_offs[8]{};
            uint32_t vtx_span = (c.max_vtx >= c.min_vtx) ? (c.max_vtx - c.min_vtx + 1u) : 1u;

            for (uint32_t loc = 0; loc < 16; loc++) {
                if ((vs->info.input_attr_mask & (1u << loc)) == 0) continue;
                uint32_t va = c.vattr[loc];
                int fmt = (int)(va & 0xFFFFu);
                uint32_t rel = (va >> 16) & 0xFFu;
                uint32_t st = (va >> 24) & 0x7u;
                bool wants_int = (vs->info.int_attr_mask & (1u << loc)) != 0;
                if (fmt == 0 || !c.vb_ptr[st]) {
                    if (strm_to_bind[0] < 0) {
                        vb_head = (vb_head + 15ULL) & ~15ULL;
                        memset(s_gpu_vb_mapped + vb_head, 0, 64);
                        strm_to_bind[0] = (int)nb;
                        vbinds[nb] = {nb, 16, 0}; bind_bufs[nb] = s_gpu_vb; bind_offs[nb] = vb_head; nb++; vb_head += 64;
                    }
                    vattrs[na++] = {loc, (uint32_t)strm_to_bind[0], wants_int ? 95u : 109u, 0};
                    continue;
                }
                if (strm_to_bind[st] < 0) {
                    uint32_t stride = c.vstrm[st] & 0xFFFFu;
                    uint32_t div = (c.vstrm[st] >> 16) & 0xFFFFu;
                    size_t alloc_stride = (stride == 0) ? 16u : (size_t)stride;
                    size_t n_upload = (stride == 0) ? 1u : ((div > 0) ? (size_t)c.inst_cnt : (size_t)vtx_span);
                    if (n_upload == 0) n_upload = 1;
                    size_t bytes = n_upload * alloc_stride;
                    int64_t start_v = (stride == 0 || div > 0) ? 0 : ((int64_t)c.base_vtx + (int64_t)c.min_vtx);
                    if (start_v < 0) start_v = 0;
                    const uint8_t* src_vb = (const uint8_t*)c.vb_ptr[st] + (size_t)start_v * (size_t)stride;
                    if (c.vb_size[st] > 0 && (size_t)start_v * (size_t)stride >= c.vb_size[st]) bytes = 0;
                    else if (c.vb_size[st] > 0 && (size_t)start_v * (size_t)stride + bytes > c.vb_size[st])
                        bytes = c.vb_size[st] - (size_t)start_v * (size_t)stride;
                    uint64_t vh = flat_hash((uintptr_t)src_vb, bytes, n_upload * alloc_stride) & 8191u;
                    bool vhit = false; uint32_t vslot = (uint32_t)vh;
                    VkDeviceSize this_vb_off = 0;
                    for (uint32_t stp = 0; stp < 16; stp++) {
                        uint32_t idx = (uint32_t)((vh + stp) & 8191u);
                        if (s_vb_flat[idx].gen != s_flat_gen) { vslot = idx; break; }
                        if (s_vb_flat[idx].ptr == (uintptr_t)src_vb && s_vb_flat[idx].sz1 == bytes && s_vb_flat[idx].sz2 == n_upload * alloc_stride) {
                            this_vb_off = s_vb_flat[idx].off; vhit = true; break;
                        }
                    }
                    if (!vhit) {
                        vb_head = (vb_head + 15ULL) & ~15ULL;
                        if (vb_head + n_upload * alloc_stride > GPU_VB_BYTES) { nb = 0; break; }
                        if (bytes > 0) memcpy(s_gpu_vb_mapped + vb_head, src_vb, bytes);
                        if (bytes < n_upload * alloc_stride) memset(s_gpu_vb_mapped + vb_head + bytes, 0, n_upload * alloc_stride - bytes);
                        this_vb_off = vb_head;
                        s_vb_flat[vslot] = {(uintptr_t)src_vb, bytes, n_upload * alloc_stride, this_vb_off, s_flat_gen};
                        vb_head += n_upload * alloc_stride;
                    }
                    strm_to_bind[st] = (int)nb;
                    vbinds[nb] = {nb, stride, (div > 0) ? 1u : 0u};
                    bind_bufs[nb] = s_gpu_vb; bind_offs[nb] = this_vb_off;
                    nb++;
                }
                vattrs[na++] = {loc, (uint32_t)strm_to_bind[st], nvn_vattr_to_vk_fmt(fmt, wants_int), rel};
            }

            auto t_d1 = std::chrono::steady_clock::now();
            ms_vbib += std::chrono::duration<double, std::milli>(t_d1 - t_d0).count();
            // Pipeline Cache Lookup
            bool is_occ_draw = (occ_pending_begin || occ_active);
            uint64_t vs_id = (uint64_t)vs->mod;
            uint64_t fs_id = fs ? (uint64_t)fs->mod : 0ULL;
            uint64_t pk = vs_id ^ (fs_id << 7) ^ (fs_id >> 57) ^ (is_occ_draw ? (1ULL << 62) : 0ULL);
            pk = fnv64(vbinds, nb * sizeof(VkVtxBind), pk);
            pk = fnv64(vattrs, na * sizeof(VkVtxAttr), pk);
            pk ^= cur_rp_fmt_key ^ ((uint64_t)c.prim_mode << 57);
            pk ^= ((uint64_t)(c.color_state & 1u) << 56) ^ (c.blend_state << 3) ^ (c.ds_state << 11) ^ ((uint64_t)c.poly_state << 21) ^ ((uint64_t)c.chan_mask << 29);

            VkPipeline pipe = 0;
            auto pit = s_gpu_pipe_cache.find(pk);
            if (pit != s_gpu_pipe_cache.end()) {
                pipe = pit->second;
            } else {
                struct VkSSCI { uint32_t s; const void* p; VkFlags f; uint32_t st; VkShaderModule m; const char* n; const void* sp; };
                VkSSCI stci[2] = {{18,nullptr,0,0x01,vs->mod,"main",nullptr},{18,nullptr,0,0x10,fs ? fs->mod : 0,"main",nullptr}};
                uint32_t stage_cnt = fs ? 2u : 1u;
                struct VkVtxIn { uint32_t s; const void* p; VkFlags f; uint32_t bc; const VkVtxBind* pb; uint32_t ac; const VkVtxAttr* pa; }
                    vin{19,nullptr,0,nb,nb?vbinds:nullptr,na,na?vattrs:nullptr};
                uint32_t topo = (c.prim_mode == 5) ? 4u : ((c.prim_mode == 1) ? 1u : 3u);
                struct VkIA { uint32_t s; const void* p; VkFlags f; uint32_t t, pr; } ia{20,nullptr,0,topo,0};
                VkVP dvp{0,0,(float)cur_w,(float)cur_h,0,1}; VkSc dsc{0,0,(uint32_t)cur_w,(uint32_t)cur_h};
                struct VkVps { uint32_t s; const void* p; VkFlags f; uint32_t vc; const VkVP* pv; uint32_t sc; const VkSc* ps; } vps{22,nullptr,0,1,&dvp,1,&dsc};
                // Split FrontFace: 3D depth-tested world/Lab uses Run 676, 2D/Menu overlays use Run 679
                uint32_t cu = is_occ_draw ? 0u : (c.poly_state & 3u);
                bool is_3d_depth = (cur_d != nullptr && (c.ds_state & 1u) != 0);
                uint32_t ff_nvn = ((c.poly_state >> 4) & 0xfu);
                uint32_t ff = is_3d_depth ? (ff_nvn == 0 ? 1u : 0u) : (ff_nvn == 0 ? 0u : 1u);
                static int s_cull_dbg = 0;
                if (cu != 0 && s_cull_dbg < 32) {
                    s_cull_dbg++;
                    LOGI("[CULL-680 f=%d ci=%zu] d=%d ds=0x%llx poly=0x%x va0=0x%x cnt=%u -> 3d=%d cu=%u ff=%u",
                         s_gpu_log, ci, cur_d ? 1 : 0, (unsigned long long)c.ds_state, c.poly_state,
                         c.vattr[0] & 0xffffu, c.count, is_3d_depth ? 1 : 0, cu, ff);
                }
                struct VkRast { uint32_t s; const void* p; VkFlags f; uint32_t dc,ds,pm,cm,ff,db; float cf,cc,cs,lw; }
                    rast{23,nullptr,0,0,0,0,cu,ff,0,0,0,0,1.0f};
                struct VkMS { uint32_t s; const void* p; VkFlags f; uint32_t s2,se; float ms; const void* pm; uint32_t a2c,a2o; }
                    ms{24,nullptr,0,1,0,1.0f,nullptr,0,0};
                struct VkDS { uint32_t s; const void* p; VkFlags f; uint32_t dt,dw,dc,bt,st; uint32_t fb[14]; float mn,mx; }
                    ds{25,nullptr,0,(uint32_t)(c.ds_state & 1u),(uint32_t)((c.ds_state>>1)&1u),
                       ((c.ds_state>>4)&0xfu)>=1 && ((c.ds_state>>4)&0xfu)<=8 ? (uint32_t)(((c.ds_state>>4)&0xfu)-1) : 6u,
                       0,0,{},0.0f,1.0f};
                uint32_t be = c.color_state & 1u;
                uint32_t sr = nvn_blend_factor((int)(c.blend_state & 0xffu)), dr = nvn_blend_factor((int)((c.blend_state>>8)&0xffu));
                uint32_t sa = nvn_blend_factor((int)((c.blend_state>>16)&0xffu)), da = nvn_blend_factor((int)((c.blend_state>>24)&0xffu));
                uint32_t er = nvn_blend_op((int)((c.blend_state>>32)&0xffu)), ea = nvn_blend_op((int)((c.blend_state>>40)&0xffu));
                struct VkCBA { uint32_t be,sc,dc,co,sa,da,ao,m; } cba[4]{};
                for (int i = 0; i < 4; i++) cba[i] = {be, sr, dr, er, sa, da, ea, (c.chan_mask >> (i * 4)) & 0xfu};
                struct VkCB { uint32_t s; const void* p; VkFlags f; uint32_t le,lo,ac; const VkCBA* pa; float bc[4]; }
                    cb{26,nullptr,0,0,0,(uint32_t)cur_nc,cur_nc > 0 ? cba : nullptr,{0,0,0,0}};
                uint32_t dyn_s[3] = {0, 1, 5 /*BLEND_CONSTANTS*/};
                struct VkDyn { uint32_t s; const void* p; VkFlags f; uint32_t c; const uint32_t* pd; } dyn{27,nullptr,0,3,dyn_s};
                struct VkGfx { uint32_t s; const void* p; VkFlags f; uint32_t sc; const VkSSCI* ps; const VkVtxIn* pv; const VkIA* pi; const void* pt; const VkVps* pvp; const VkRast* pr; const VkMS* pm; const VkDS* pds; const VkCB* pcb; const VkDyn* pdyn; VkPipelineLayout pl; VkRenderPass rp; uint32_t sp; VkPipeline bp; int32_t bi; }
                    gp{28,nullptr,0,stage_cnt,stci,&vin,&ia,nullptr,&vps,&rast,&ms,cur_rp_has_d?&ds:nullptr,&cb,&dyn,s_gpu_pipe_layout,cur_rp_for_pipe,0,0,-1};
                VkResult r_gp = pCreateGraphicsPipelines(s_device, s_pipe_cache, 1, &gp, nullptr, &pipe);
                if (r_gp == 0) s_gpu_pipe_cache[pk] = pipe;
                else { pipe = 0; LOGW("[NVN-VK-PIPEFAIL] vs=%p fs=%p nb=%u na=%u rc=%d", c.vs_data, c.fs_data, nb, na, r_gp); }
            }
            if (!pipe) { sk_pipe++; continue; }

            auto t_d2 = std::chrono::steady_clock::now();
            ms_pipe += std::chrono::duration<double, std::milli>(t_d2 - t_d1).count();
            // Resolve Dynamic UBO Offsets & Persistent Texture Descriptor Sets
            uint32_t ubo_masks[2] = { vs->info.used_ubo_mask, fs ? fs->info.used_ubo_mask : 0u };
            uint32_t dyn_offs[24]{};
            for (int st = 0; st < 2; st++) {
                uint32_t um = ubo_masks[st] & 0xFFFu;
                while (um) {
                    uint32_t sl = (uint32_t)__builtin_ctz(um);
                    um &= (um - 1u);
                    uint32_t off = c.ubo_arena_off[st][sl];
                    uint32_t sz = c.ubo_arena_sz[st][sl];
                    if (off == UINT32_MAX || sz == 0) {
                        if (c.ubo_arena_off[st ^ 1][sl] != UINT32_MAX && c.ubo_arena_sz[st ^ 1][sl] > 0) {
                            off = c.ubo_arena_off[st ^ 1][sl];
                        } else if (sl > 0 && c.ubo_arena_off[st][0] != UINT32_MAX && c.ubo_arena_sz[st][0] > 0) {
                            off = c.ubo_arena_off[st][0];
                        }
                    }
                    if (off == UINT32_MAX || off + 16384u > GPU_UB_BYTES) off = 0;
                    dyn_offs[st * 12 + (int)sl] = off;
                }
            }
            uint32_t tm = fs ? (fs->info.used_tex_mask & 0xFFFFu) : 0u;
            uint64_t k1 = ((uint64_t)(fs ? 1u : 0u) << 63) ^ ((uint64_t)tm << 32);
            uint64_t k2 = 14695981039346656037ULL;
            uint32_t va0_f = c.vattr[0] & 0xffffu;
            bool rep_ok = (s_repeat_sampler && cur_d != nullptr && (va0_f == 0x2du || va0_f == 0x2bu));
            VkImageView r_views[16]{}; VkSampler r_smps[16]{};
            uint32_t tm_iter = tm;
            while (tm_iter) {
                uint32_t sl = (uint32_t)__builtin_ctz(tm_iter);
                tm_iter &= (tm_iter - 1u);
                VkImageView v = fallback_tex->view;
                const auto& tr = c.tex[sl];
                if (tr.key) {
                    if (tr.is_rt) {
                        auto rtit = s_gpu_rt_cache.find(tr.key);
                        if (rtit != s_gpu_rt_cache.end() && rtit->second.view) {
                            v = rtit->second.view;
                            if (rtit->second.is_depth) {
                                static uint64_t s_dkeys[16]{}; static int s_dnum = 0;
                                bool seen = false;
                                for (int di = 0; di < s_dnum; di++) if (s_dkeys[di] == tr.key) { seen = true; break; }
                                if (!seen && s_dnum < 16) {
                                    s_dkeys[s_dnum++] = tr.key;
                                    LOGI("[DEPTH-SAMPLED] key=0x%llx (%dx%d fmt=0x%x)", (unsigned long long)tr.key, rtit->second.w, rtit->second.h, rtit->second.fmt);
                                }
                            }
                        }
                    } else {
                        auto vit = ram_tex_views.find(tr.key);
                        if (vit != ram_tex_views.end()) v = vit->second;
                    }
                }
                if (v == fallback_tex->view && cur_d != nullptr) {
                    static uint64_t s_fb_seen[32]{}; static int s_fb_n = 0;
                    uint64_t fbk = ((uint64_t)(uintptr_t)c.fs_data) ^ ((uint64_t)sl << 4) ^ (tr.key * 1315423911ULL);
                    bool seen = false;
                    for (int fi = 0; fi < s_fb_n; fi++) if (s_fb_seen[fi] == fbk) { seen = true; break; }
                    if (!seen && s_fb_n < 32) {
                        s_fb_seen[s_fb_n++] = fbk;
                        LOGW("[TEX-FALLBACK-3D] fs=%p slot=%u key=0x%llx is_rt=%d %dx%d fmt=0x%x rgba=%p",
                             c.fs_data, sl, (unsigned long long)tr.key, tr.is_rt ? 1 : 0, tr.w, tr.h, tr.fmt, tr.rgba);
                    }
                }
                VkSampler smp = (rep_ok && tr.key && !tr.is_rt && tr.key != 0xFFFFFFFFULL) ? s_repeat_sampler : s_sampler;
                r_views[sl] = v; r_smps[sl] = smp;
                uint64_t tv = (uint64_t)v ^ ((uint64_t)smp << 7) ^ ((uint64_t)sl << 59);
                k1 ^= tv * 14029467366897019727ULL; k1 = (k1 << 17) | (k1 >> 47);
                k2 = (k2 ^ tv) * 1099511628211ULL;
            }

            VkDescriptorSet sets[2]{};
            uint32_t dh = (uint32_t)(k1 ^ (k1 >> 32) ^ k2) & 8191u;
            bool dhit = false; uint32_t dslot = dh;
            auto* cur_ds_tab = s_ds_cache[cur];
            uint32_t cur_ds_g = s_ds_gen[cur];
            for (uint32_t stp = 0; stp < 8; stp++) {
                uint32_t idx = (dh + stp) & 8191u;
                if (cur_ds_tab[idx].gen != cur_ds_g) { dslot = idx; break; }
                if (cur_ds_tab[idx].k1 == k1 && cur_ds_tab[idx].k2 == k2) {
                    sets[0] = cur_ds_tab[idx].s0; sets[1] = cur_ds_tab[idx].s1;
                    dhit = true; break;
                }
            }
            if (dhit) ds_hit_cnt++;
            else {
                ds_miss_cnt++;
                VkDescriptorSetLayout dsls2[2] = {s_gpu_dsl, s_gpu_dsl};
                uint32_t n_alloc = fs ? 2u : 1u;
                if (s_ds_pool_used[cur] + n_alloc > 16380u) { sk_desc++; continue; }
                VkDescSetAlloc dsai{34, nullptr, s_gpu_desc_pool, n_alloc, dsls2};
                if (pAllocDescSets(s_device, &dsai, sets) != 0) { sk_desc++; continue; }
                s_ds_pool_used[cur] += n_alloc;
                if (!fs) sets[1] = sets[0];

                VkDescBufInfo ubo_info{s_gpu_ub, 0, 16384};
                VkDescImgInfo imgs[32]{}; VkWriteDS wds[56]{}; uint32_t nw = 0;
                uint32_t n_sets_write = fs ? 2u : 1u;
                for (uint32_t st = 0; st < n_sets_write; st++) {
                    for (uint32_t sl = 0; sl < 12; sl++) {
                        wds[nw++] = {35, nullptr, sets[st], sl, 0, 1, 8 /*UNIFORM_BUFFER_DYNAMIC*/, nullptr, &ubo_info, nullptr};
                    }
                }
                uint32_t tm2 = tm;
                while (tm2) {
                    uint32_t sl = (uint32_t)__builtin_ctz(tm2);
                    tm2 &= (tm2 - 1u);
                    imgs[sl] = {r_smps[sl], r_views[sl], 5};
                    wds[nw++] = {35, nullptr, sets[1], 16u + sl, 0, 1, 1, &imgs[sl], nullptr, nullptr};
                    imgs[16u + sl] = {s_lut3d_sampler ? s_lut3d_sampler : s_sampler, s_lut3d_view ? s_lut3d_view : fallback_tex->view, 5};
                    wds[nw++] = {35, nullptr, sets[1], 32u + sl, 0, 1, 1, &imgs[16u + sl], nullptr, nullptr};
                }
                if (nw > 0) pUpdateDescSets(s_device, nw, wds, 0, nullptr);
                cur_ds_tab[dslot] = {k1, k2, sets[0], sets[1], cur_ds_g};
            }

            auto t_d3 = std::chrono::steady_clock::now();
            ms_desc += std::chrono::duration<double, std::milli>(t_d3 - t_d2).count();
            if (pipe != last_pipe) { pCmdBindPipeline(s_cmd_buf, 0, pipe); last_pipe = pipe; }
            float r_sx = (cur_orig_w > 0) ? ((float)cur_w / (float)cur_orig_w) : 1.0f;
            float r_sy = (cur_orig_h > 0) ? ((float)cur_h / (float)cur_orig_h) : 1.0f;
            float vpw = ((c.vp[2] > 0.0f) ? c.vp[2] : (float)cur_orig_w) * r_sx;
            float vph = ((c.vp[3] > 0.0f) ? c.vp[3] : (float)cur_orig_h) * r_sy;
            float vpx = c.vp[0] * r_sx, vpy = c.vp[1] * r_sy;
            // AC2 projection/UI coordinates use +Y up in clip space; negative Vulkan viewport flips to +Y down preserving winding
            VkVP vp{vpx, vpy + vph, vpw, -vph, c.vp_depth[0], c.vp_depth[1]};
            if (!has_dyn_vp || memcmp(&vp, last_vp, 24) != 0) {
                pCmdSetViewport(s_cmd_buf, 0, 1, &vp);
                memcpy(last_vp, &vp, 24);
                has_dyn_vp = true;
            }
            VkSc sc{0, 0, (uint32_t)cur_w, (uint32_t)cur_h};
            if (!is_occ_draw && c.has_scissor && c.scissor[2] > 0 && c.scissor[3] > 0) {
                int32_t sx = (int32_t)(c.scissor[0] * r_sx + 0.5f), sy = (int32_t)(c.scissor[1] * r_sy + 0.5f);
                int32_t ex = (int32_t)((c.scissor[0] + c.scissor[2]) * r_sx + 0.5f);
                int32_t ey = (int32_t)((c.scissor[1] + c.scissor[3]) * r_sy + 0.5f);
                if (sx < 0) sx = 0; if (sy < 0) sy = 0;
                if (ex > cur_w) ex = cur_w; if (ey > cur_h) ey = cur_h;
                if (ex > sx && ey > sy) sc = {sx, sy, (uint32_t)(ex - sx), (uint32_t)(ey - sy)};
                else sc = {0, 0, 0, 0};
            }
            if (!has_dyn_sc || memcmp(&sc, last_sc_v, 16) != 0) {
                pCmdSetScissor(s_cmd_buf, 0, 1, &sc);
                memcpy(last_sc_v, &sc, 16);
                has_dyn_sc = true;
            }
            if (!has_dyn_bc || memcmp(c.blend_color, last_bc, 16) != 0) {
                pCmdSetBlendConstants(s_cmd_buf, c.blend_color);
                memcpy(last_bc, c.blend_color, 16);
                has_dyn_bc = true;
            }
            if (!has_bound_ds || sets[0] != last_bind_s0 || sets[1] != last_bind_s1 || memcmp(dyn_offs, last_dyn_offs, sizeof(dyn_offs)) != 0) {
                pCmdBindDescSets(s_cmd_buf, 0, s_gpu_pipe_layout, 0, 2, sets, 24, dyn_offs);
                last_bind_s0 = sets[0]; last_bind_s1 = sets[1];
                memcpy(last_dyn_offs, dyn_offs, sizeof(dyn_offs));
                has_bound_ds = true;
            }
            if (nb > 0 && (nb != last_nb || memcmp(bind_offs, last_bind_offs, nb * sizeof(VkDeviceSize)) != 0)) {
                pCmdBindVertexBuffers(s_cmd_buf, 0, nb, bind_bufs, bind_offs);
                last_nb = nb;
                memcpy(last_bind_offs, bind_offs, nb * sizeof(VkDeviceSize));
            }
            bool began_occ_here = false;
            if (k_enable_hw_occ && occ_pending_begin && !occ_active && s_occ_query_pool && pCmdBeginQuery && occ_qidx < MAX_OCC_QUERIES) {
                pCmdBeginQuery(s_cmd_buf, s_occ_query_pool, occ_qidx, 0);
                occ_active = true;
                occ_pending_begin = false;
                began_occ_here = true;
                rp_occ_cnt++;
            }
            (void)began_occ_here;
            if (c.indexed) {
                if (ib_off != last_ib_off || vk_idx_type != last_ib_type) {
                    pCmdBindIndexBuffer(s_cmd_buf, s_gpu_ib, ib_off, vk_idx_type);
                    last_ib_off = ib_off; last_ib_type = vk_idx_type;
                }
                pCmdDrawIndexed(s_cmd_buf, c.count, c.inst_cnt > 0 ? c.inst_cnt : 1u, 0, -(int32_t)c.min_vtx, 0);
            } else {
                pCmdDraw(s_cmd_buf, c.count, c.inst_cnt > 0 ? c.inst_cnt : 1u, 0, 0);
            }
            ms_cmd += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t_d3).count();
            static int s_sub_dbg_663 = 0;
            if (s_gpu_log >= 950 && ci >= 890 && s_sub_dbg_663 < 8) {
                s_sub_dbg_663++;
                LOGI("  [SUB-DBG f=%d ci=%zu] rt=0x%llx(%dx%d nc=%d d=%d) %s cnt=%u fs=%p ds=0x%llx cs=0x%x bs=0x%llx cm=0x%x vp=(%.0f,%.0f,%.0fx%.0f) tex0=0x%llx(fmt=0x%x)",
                     s_gpu_log, ci, (unsigned long long)(cur_nc > 0 ? cur_c_keys[0] : 0), cur_w, cur_h, cur_nc, cur_d ? 1 : 0,
                     c.indexed ? "IDX" : "ARR", c.count, c.fs_data, (unsigned long long)c.ds_state, c.color_state,
                     (unsigned long long)c.blend_state, c.chan_mask, vp.x, vp.y, vp.w, vp.h,
                     (unsigned long long)c.tex[0].key, c.tex[0].fmt);
            }
            static uint64_t s_last_pass_sig = 0;
            uint64_t pass_sig = (uint64_t)(uintptr_t)c.vs_data ^ ((uint64_t)(uintptr_t)c.fs_data << 3) ^ ((uint64_t)cur_nc << 60) ^ (uint64_t)(cur_c[0] ? cur_c[0]->img : 0);
            // Detect main 3D color scene in EVERY frame!
            if (cur_nc == 1 && cur_d && cur_w >= 960 && cur_h >= 540 && c.indexed && (c.ds_state & 2ULL) && cur_c_keys[0]) {
                main_3d_rt_key = cur_c_keys[0];
            }
            bool want_dbg = false;
            if (deep480) {
                if (c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 && (c.ds_state & 2ULL) && !dbg_3d_done) { dbg_3d_done = true; want_dbg = true; }
                else if (c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 && !(c.ds_state & 2ULL) && !dbg_sky_done) { dbg_sky_done = true; want_dbg = true; }
                else if (!c.indexed && c.count == 4 && cur_nc == 1 && (cur_w == 1920 || cur_c[0] != nullptr)) { want_dbg = true; }
            }
            if (want_dbg) {
                LOGI("  [P480-DBG ci=%zu] %s cnt=%u rt=%dx%d tex0=0x%llx(rt=%d) fs=%p nb=%u na=%u vpd=(%.2f,%.2f) ds=0x%llx cm=0x%x",
                     ci, c.indexed ? "IDX" : "ARR", c.count, cur_w, cur_h, (unsigned long long)c.tex[0].key, c.tex[0].is_rt?1:0,
                     c.fs_data, nb, na, c.vp_depth[0], c.vp_depth[1], (unsigned long long)c.ds_state, c.chan_mask);
                for (int st2 = 0; st2 < 2; st2++) {
                    for (int sl2 = 0; sl2 < 12; sl2++) {
                        if (c.ubo_arena_off[st2][sl2] != UINT32_MAX && c.ubo_arena_sz[st2][sl2] > 0) {
                            const float* uf = (const float*)(s_gpu_ub_mapped + c.ubo_arena_off[st2][sl2]);
                            LOGI("    [P480-UB st=%d sl=%d sz=%u] %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f",
                                 st2, sl2, c.ubo_arena_sz[st2][sl2],
                                 uf[0], uf[1], uf[2], uf[3], uf[4], uf[5], uf[6], uf[7]);
                        }
                    }
                }
            }
            if (deep480 && pass_sig != s_last_pass_sig) {
                s_last_pass_sig = pass_sig;
                float vpw2 = (c.vp[2] > 0.0f) ? c.vp[2] : (float)cur_w;
                float vph2 = (c.vp[3] > 0.0f) ? c.vp[3] : (float)cur_h;
                LOGI("  [P480-PASS ci=%zu] rt=%dx%d(nc=%d,d=%d) %s cnt=%u vs=%p fs=%p vp=(%.0f,%.0f,%.0fx%.0f) cu=%u ff=%u be=%u dt=%u dw=%u df=%u cm=0x%x tex0=%llx(rt=%d) tex1=%llx(rt=%d)",
                     ci, cur_w, cur_h, cur_nc, cur_d?1:0, c.indexed?"IDX":"ARR", c.count, c.vs_data, c.fs_data,
                     c.vp[0], c.vp[1], vpw2, vph2, c.poly_state&3u, (c.poly_state>>4)&0xfu, c.color_state&1u,
                     (uint32_t)(c.ds_state&1u), (uint32_t)((c.ds_state>>1)&1u), (uint32_t)((c.ds_state>>4)&0xfu), c.chan_mask,
                     (unsigned long long)c.tex[0].key, c.tex[0].is_rt?1:0, (unsigned long long)c.tex[1].key, c.tex[1].is_rt?1:0);
            }
            if (trace_left > 0 || (trace_frame && ci + 8 >= cmd_count)) {
                if (trace_left > 0) trace_left--;
                LOGI("  [GPU-TRACE #%d] rt=%dx%d(nc=%d,d=%d) %s cnt=%u vp=(%.0f,%.0f,%.0fx%.0f) cu=%u ff=%u be=%u dt=%u dw=%u tex0=%llx(rt=%d,px=%p)",
                     s_gpu_log, cur_w, cur_h, cur_nc, cur_d ? 1 : 0, c.indexed ? "IDX" : "ARR", c.count,
                     vp.x, vp.y, vp.w, vp.h, c.poly_state & 3u, ((c.poly_state>>4)&0xfu), c.color_state & 1u,
                     (uint32_t)(c.ds_state & 1u), (uint32_t)((c.ds_state>>1)&1u),
                     (unsigned long long)c.tex[0].key, c.tex[0].is_rt ? 1 : 0, c.tex[0].rgba);
            }
            if (pres_target_view && (int)vpw > 0 && (int)vph > 0) {
                for (int ci2 = 0; ci2 < cur_nc; ci2++) {
                    if (cur_c_keys[ci2] == present_rt_key || (cur_c[ci2] && cur_c[ci2]->view == pres_target_view)) {
                        pres_vp_w = (int)vpw; pres_vp_h = (int)vph;
                        break;
                    }
                }
            }
            if ((dump_lab_now || dump_char_now) && ci >= 480) {
                static uint64_t s_lab_sig = 0;
                uint64_t sig_f = pass_sig ^ (dump_char_now ? 0xCAFEULL : 0ULL);
                if (sig_f != s_lab_sig) {
                    s_lab_sig = sig_f;
                    LOGI("  [%s ci=%zu f=%d] rt=0x%llx(%dx%d nc=%d d=%d) %s cnt=%u vs=%p fs=%p va0=0x%x bv=%d mn=%u mx=%u vbsz=%u poly=0x%x ds=0x%llx bs=0x%llx cs=0x%x cm=0x%x vp=(%.0f,%.0f,%.0fx%.0f) tex0=0x%llx(rt=%d)",
                         dump_char_now ? "CHAR-PASS" : "LAB-PASS", ci, s_gpu_log,
                         (unsigned long long)(cur_nc > 0 ? cur_c_keys[0] : 0), cur_w, cur_h, cur_nc, cur_d ? 1 : 0,
                         c.indexed ? "IDX" : "ARR", c.count, c.vs_data, c.fs_data, c.vattr[0] & 0xffffu,
                         c.base_vtx, c.min_vtx, c.max_vtx, c.vb_size[0], c.poly_state,
                         (unsigned long long)c.ds_state, (unsigned long long)c.blend_state, c.color_state, c.chan_mask,
                         vp.x, vp.y, vp.w, vp.h, (unsigned long long)c.tex[0].key, c.tex[0].is_rt ? 1 : 0);
                }
            }
            bool is_pp_quad = (dump_lab_now && !c.indexed && c.count == 4 && cur_nc == 1 && cur_w >= 960);
            bool is_first_room = (dump_lab_now && !lab_det_room && c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 && (c.vattr[0] & 0xffffu) == 0x2d);
            if (s_gpu_log >= 229 && c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 &&
                (c.count == 5088 || c.count == 2676 || c.count == 2052)) {
                static bool f_5088 = false, f_2676 = false, f_2052 = false;
                bool* fptr = (c.count == 5088) ? &f_5088 : ((c.count == 2676) ? &f_2676 : &f_2052);
                if (!*fptr) {
                    *fptr = true;
                    const uint32_t* vsw = (const uint32_t*)((const uint8_t*)c.vs_data + 0x88);
                    const uint32_t* fsw = c.fs_data ? (const uint32_t*)((const uint8_t*)c.fs_data + 0x88) : nullptr;
                    LOGI("[FACE-DBG cnt=%u f=%d ci=%zu] bv=%d mn=%u mx=%u nb=%u na=%u poly=0x%x ds=0x%llx cs=0x%x bs=0x%llx | vs=%p(%08x %08x %08x %08x attr=0x%x int=0x%x ubo=0x%x) fs=%p(%08x %08x ubo=0x%x tex=0x%x)",
                         c.count, s_gpu_log, ci, c.base_vtx, c.min_vtx, c.max_vtx, nb, na, c.poly_state,
                         (unsigned long long)c.ds_state, c.color_state, (unsigned long long)c.blend_state,
                         c.vs_data, vsw[0], vsw[1], vsw[2], vsw[3], vs->info.input_attr_mask, vs->info.int_attr_mask, vs->info.used_ubo_mask,
                         c.fs_data, fsw ? fsw[0] : 0u, fsw ? fsw[1] : 0u, fs ? fs->info.used_ubo_mask : 0u, fs ? fs->info.used_tex_mask : 0u);
                    int b_pos = -1, o_pos = 0, s_pos = 0, b_bon = -1, o_bon = 0, s_bon = 0, b_wt = -1, o_wt = 0, s_wt = 0;
                    for (uint32_t ai = 0; ai < na; ai++) {
                        uint32_t loc = vattrs[ai].loc;
                        uint32_t va = c.vattr[loc];
                        uint32_t st = (va >> 24) & 0x7u;
                        uint32_t str = c.vstrm[st] & 0xFFFFu;
                        uint32_t div = (c.vstrm[st] >> 16) & 0xFFFFu;
                        const uint32_t* raw = (const uint32_t*)(s_gpu_vb_mapped + bind_offs[vattrs[ai].binding] + vattrs[ai].offset);
                        LOGI("  [FACE-VA cnt=%u loc=%u] nvn=0x%x rel=%u st=%u str=%u div=%u vk=%u int=%d ptr=%p vbsz=%u raw=%08x %08x",
                             c.count, loc, va & 0xffffu, vattrs[ai].offset, st, str, div, vattrs[ai].fmt,
                             (vs->info.int_attr_mask & (1u << loc)) ? 1 : 0, c.vb_ptr[st], c.vb_size[st], raw[0], raw[1]);
                        if (loc == 0) { b_pos = (int)vattrs[ai].binding; o_pos = (int)vattrs[ai].offset; s_pos = (int)str; }
                        if (loc == 5) { b_bon = (int)vattrs[ai].binding; o_bon = (int)vattrs[ai].offset; s_bon = (int)str; }
                        if (loc == 6) { b_wt  = (int)vattrs[ai].binding; o_wt  = (int)vattrs[ai].offset; s_wt  = (int)str; }
                    }
                    uint32_t nv_show = (vtx_span < 8u) ? vtx_span : 8u;
                    for (uint32_t vi = 0; vi < nv_show; vi++) {
                        int16_t p16[4]{}; uint8_t bn[4]{}, wt[4]{};
                        if (b_pos >= 0 && s_pos > 0) memcpy(p16, s_gpu_vb_mapped + bind_offs[b_pos] + (size_t)vi * s_pos + o_pos, 8);
                        if (b_bon >= 0 && s_bon > 0) memcpy(bn, s_gpu_vb_mapped + bind_offs[b_bon] + (size_t)vi * s_bon + o_bon, 4);
                        if (b_wt  >= 0 && s_wt  > 0) memcpy(wt, s_gpu_vb_mapped + bind_offs[b_wt]  + (size_t)vi * s_wt  + o_wt,  4);
                        LOGI("  [FACE-VTX cnt=%u v=%u] pos16=(%d,%d,%d,%d) bone=(%u,%u,%u,%u) wt=(%u,%u,%u,%u)",
                             c.count, vi, p16[0], p16[1], p16[2], p16[3], bn[0], bn[1], bn[2], bn[3], wt[0], wt[1], wt[2], wt[3]);
                    }
                    for (int st2 = 0; st2 < 2; st2++) {
                        for (int sl2 = 0; sl2 < 4; sl2++) {
                            uint32_t uoff = c.ubo_arena_off[st2][sl2], usz = c.ubo_arena_sz[st2][sl2];
                            if (uoff != UINT32_MAX && usz > 0 && (size_t)uoff + usz <= ub_copy) {
                                const float* uf = (const float*)(s_gpu_ub_mapped + uoff);
                                const uint32_t* uu = (const uint32_t*)(s_gpu_ub_mapped + uoff);
                                uint32_t nvec = usz / 16u;
                                uint32_t lim = (st2 == 0 && sl2 == 0) ? nvec : (nvec < 16u ? nvec : 16u);
                                LOGI("  [FACE-UBO cnt=%u st=%d sl=%d sz=%u nvec=%u]", c.count, st2, sl2, usz, nvec);
                                uint32_t z_start = UINT32_MAX;
                                for (uint32_t vi = 0; vi < lim; vi++) {
                                    bool is_z = (uu[vi*4+0] == 0 && uu[vi*4+1] == 0 && uu[vi*4+2] == 0 && uu[vi*4+3] == 0);
                                    if (is_z) {
                                        if (z_start == UINT32_MAX) z_start = vi;
                                    } else {
                                        if (z_start != UINT32_MAX) {
                                            LOGI("    +0x%03x..+0x%03x [ZERO]", z_start * 16u, (vi - 1u) * 16u);
                                            z_start = UINT32_MAX;
                                        }
                                        LOGI("    +0x%03x: %.4f %.4f %.4f %.4f", vi * 16u, uf[vi*4+0], uf[vi*4+1], uf[vi*4+2], uf[vi*4+3]);
                                    }
                                }
                                if (z_start != UINT32_MAX) {
                                    LOGI("    +0x%03x..+0x%03x [ZERO]", z_start * 16u, (lim - 1u) * 16u);
                                }
                            }
                        }
                    }
                    for (int sl = 0; sl < 6; sl++) {
                        if (c.tex[sl].key) {
                            uint32_t px0 = (!c.tex[sl].is_rt && c.tex[sl].rgba) ? *(const uint32_t*)c.tex[sl].rgba : 0u;
                            LOGI("  [FACE-TEX cnt=%u sl=%d] key=0x%llx rt=%d %dx%d fmt=0x%x px0=0x%08x",
                                 c.count, sl, (unsigned long long)c.tex[sl].key, c.tex[sl].is_rt ? 1 : 0,
                                 c.tex[sl].w, c.tex[sl].h, c.tex[sl].fmt, px0);
                        }
                    }
                }
            }
            if ((s_gpu_log == 540 || s_gpu_log == 720) && c.indexed && cur_w > 0 && cur_w <= 1920 && c.count >= 200) {
                uint32_t uo = c.ubo_arena_off[0][0], us = c.ubo_arena_sz[0][0];
                float cw3 = 0, bx = 0, by = 0, bz = 0;
                if (uo != UINT32_MAX && us >= 0x80 && (size_t)uo + us <= ub_copy) {
                    const float* uf = (const float*)(s_gpu_ub_mapped + uo);
                    cw3 = uf[19]; bx = uf[23]; by = uf[27]; bz = uf[31];
                }
                LOGI("[LAB-CMP f=%d ci=%zu] rt=0x%llx(%dx%d nc=%d d=%d) cnt=%u va0=0x%x poly=0x%x ds=0x%llx cs=0x%x ub0=%u cw3=%.2f b0=(%.2f,%.2f,%.2f)",
                     s_gpu_log, ci, (unsigned long long)(cur_nc > 0 ? cur_c_keys[0] : 0), cur_w, cur_h, cur_nc, cur_d ? 1 : 0,
                     c.count, c.vattr[0] & 0xffffu, c.poly_state, (unsigned long long)c.ds_state, c.color_state, us, cw3, bx, by, bz);
            }
            if (s_gpu_log >= 480 && (s_gpu_log % 60) == 0 &&
                (c.count == 5088 || c.count == 2676 || c.count == 9303 || c.count == 2052 || (c.vattr[0] & 0xffffu) == 0x2b)) {
                int b_bon = -1, o_bon = 0, s_bon = 0, b_wt = -1, o_wt = 0, s_wt = 0;
                for (uint32_t ai = 0; ai < na; ai++) {
                    uint32_t loc = vattrs[ai].loc;
                    uint32_t st = (c.vattr[loc] >> 24) & 0x7u;
                    uint32_t str = c.vstrm[st] & 0xFFFFu;
                    if (loc == 5) { b_bon = (int)vattrs[ai].binding; o_bon = (int)vattrs[ai].offset; s_bon = (int)str; }
                    if (loc == 6) { b_wt  = (int)vattrs[ai].binding; o_wt  = (int)vattrs[ai].offset; s_wt  = (int)str; }
                }
                uint32_t max_b = 0, zero_wt = 0;
                if (b_bon >= 0 && s_bon > 0) {
                    for (uint32_t vi = 0; vi < vtx_span; vi++) {
                        uint8_t bn[4]{}, wt[4]{};
                        memcpy(bn, s_gpu_vb_mapped + bind_offs[b_bon] + (size_t)vi * s_bon + o_bon, 4);
                        if (b_wt >= 0 && s_wt > 0) memcpy(wt, s_gpu_vb_mapped + bind_offs[b_wt] + (size_t)vi * s_wt + o_wt, 4);
                        for (int k = 0; k < 4; k++) if (wt[k] > 0 && bn[k] > max_b) max_b = bn[k];
                        if (b_wt >= 0 && wt[0] == 0 && wt[1] == 0 && wt[2] == 0 && wt[3] == 0) zero_wt++;
                    }
                }
                uint32_t uoff = c.ubo_arena_off[0][0], usz = c.ubo_arena_sz[0][0];
                float cam_w3 = 0.0f, b0_z = 0.0f;
                if (uoff != UINT32_MAX && usz >= 0x80 && (size_t)uoff + usz <= ub_copy) {
                    const float* uf = (const float*)(s_gpu_ub_mapped + uoff);
                    cam_w3 = uf[19]; b0_z = uf[31];
                }
                float b0_x = (uoff != UINT32_MAX && usz >= 0x80 && (size_t)uoff + usz <= ub_copy) ? ((const float*)(s_gpu_ub_mapped + uoff))[23] : 0.0f;
                float b0_y = (uoff != UINT32_MAX && usz >= 0x80 && (size_t)uoff + usz <= ub_copy) ? ((const float*)(s_gpu_ub_mapped + uoff))[27] : 0.0f;
                LOGI("[FACE-LAB f=%d ci=%zu] rt=0x%llx(%dx%d nc=%d d=%d) va0=0x%x cnt=%u mn=%u mx=%u poly=0x%x ds=0x%llx cs=0x%x vp=(%.0f,%.0f,%.0fx%.0f) ub0sz=%u maxB=%u camW3=%.2f b0=(%.2f,%.2f,%.2f)",
                     s_gpu_log, ci, (unsigned long long)(cur_nc > 0 ? cur_c_keys[0] : 0), cur_w, cur_h, cur_nc, cur_d ? 1 : 0,
                     c.vattr[0] & 0xffffu, c.count, c.min_vtx, c.max_vtx, c.poly_state, (unsigned long long)c.ds_state, c.color_state,
                     vp.x, vp.y, vp.w, vp.h, usz, max_b, cam_w3, b0_x, b0_y, b0_z);
            }
            if ((s_gpu_log == 540 || s_gpu_log == 620) && c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 && (c.vattr[0] & 0xffffu) == 0x2b) {
                LOGI("  [CHAR-LIVE f=%d ci=%zu] cnt=%u bv=%d mn=%u mx=%u vbsz=%u nb=%u vs=%p(int=0x%x) ub0sz=%u poly=0x%x",
                     s_gpu_log, ci, c.count, c.base_vtx, c.min_vtx, c.max_vtx, c.vb_size[0], nb,
                     c.vs_data, vs->info.int_attr_mask, c.ubo_arena_sz[0][0], c.poly_state);
                if (s_gpu_log == 620 && (c.count == 2676 || c.count == 2052 || c.count == 9303 || c.count == 5088)) {
                    static bool d2676 = false, d2052 = false, d9303 = false, d5088 = false;
                    bool* flag = (c.count == 2676) ? &d2676 : ((c.count == 2052) ? &d2052 : ((c.count == 9303) ? &d9303 : &d5088));
                    if (!*flag) {
                        *flag = true;
                        LOGI("  [C620-HDR cnt=%u ci=%zu] mn=%u mx=%u nb=%u na=%u str=%u ub0sz=%u vs=%p",
                             c.count, ci, c.min_vtx, c.max_vtx, nb, na, nb > 0 ? vbinds[0].stride : 0u, c.ubo_arena_sz[0][0], c.vs_data);
                        for (uint32_t ai = 0; ai < na; ai++) {
                            uint32_t loc = vattrs[ai].loc;
                            LOGI("    [C620-VA cnt=%u loc=%u] nvn=0x%x rel=%u vk=%u int=%d",
                                 c.count, loc, c.vattr[loc] & 0xFFFFu, vattrs[ai].offset, vattrs[ai].fmt,
                                 (vs->info.int_attr_mask & (1u << loc)) ? 1 : 0);
                        }
                        if (nb > 0 && vbinds[0].stride >= 32) {
                            const uint8_t* vb = (const uint8_t*)(s_gpu_vb_mapped + bind_offs[0]);
                            int16_t mn16[3] = {32767, 32767, 32767}, mx16[3] = {-32768, -32768, -32768};
                            uint8_t max_bn = 0;
                            uint32_t logged0 = 0, logged3 = 0;
                            for (uint32_t vi = 0; vi < vtx_span; vi++) {
                                const uint8_t* p = vb + vi * vbinds[0].stride;
                                const int16_t* p16 = (const int16_t*)p;
                                for (int k = 0; k < 3; k++) { if (p16[k] < mn16[k]) mn16[k] = p16[k]; if (p16[k] > mx16[k]) mx16[k] = p16[k]; }
                                for (int k = 0; k < 4; k++) if (p[24+k] > max_bn) max_bn = p[24+k];
                                if ((logged0 < 8) || (p[24] >= 3 && logged3 < 8)) {
                                    if (logged0 < 8) logged0++; else logged3++;
                                    LOGI("    [C620-VTX cnt=%u v=%u] pos16=(%d,%d,%d,%d) bone=(%u,%u,%u,%u) wt=(%u,%u,%u,%u)",
                                         c.count, vi + c.min_vtx, p16[0], p16[1], p16[2], p16[3],
                                         p[24], p[25], p[26], p[27], p[28], p[29], p[30], p[31]);
                                }
                            }
                            LOGI("    [C620-RANGE cnt=%u] pos16_min=(%d,%d,%d) pos16_max=(%d,%d,%d) max_bone=%u",
                                 c.count, mn16[0], mn16[1], mn16[2], mx16[0], mx16[1], mx16[2], max_bn);
                        }
                        uint32_t uoff = c.ubo_arena_off[0][0], usz = c.ubo_arena_sz[0][0];
                        if (uoff != UINT32_MAX && uoff + usz <= ub_copy) {
                            const float* uf = (const float*)(s_gpu_ub_mapped + uoff);
                            const uint32_t* uu = (const uint32_t*)(s_gpu_ub_mapped + uoff);
                            uint32_t nvec = usz / 16u;
                            for (uint32_t vi = 0; vi < nvec && vi < 160u; vi++) {
                                if (vi < 12u || (vi >= 44u && vi <= 55u) || vi + 8u >= nvec) {
                                    LOGI("    [C620-UBO cnt=%u +0x%03x] %.4f %.4f %.4f %.4f | %08x %08x %08x %08x",
                                         c.count, vi * 16u, uf[vi*4+0], uf[vi*4+1], uf[vi*4+2], uf[vi*4+3],
                                         uu[vi*4+0], uu[vi*4+1], uu[vi*4+2], uu[vi*4+3]);
                                }
                            }
                        }
                    }
                }
            }
            static bool s_char_det_logged = false;
            bool is_skinned_char = (!s_char_det_logged && c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 && (vs->info.int_attr_mask & 0x20u) != 0);
            bool is_first_char = (dump_lab_now && !lab_det_char && c.indexed && cur_nc == 1 && cur_d && cur_w == 1920 && (c.vattr[0] & 0xffffu) == 0x2b);
            bool want_lab_det = is_pp_quad || is_first_room || is_first_char || is_skinned_char ||
                                (probe480 && !p480_3d_logged && cur_nc == 1 && cur_d && cur_w == 1920 && c.indexed && (c.ds_state & 2ULL));
            if (want_lab_det) {
                if (probe480) p480_3d_logged = true;
                if (is_first_room) lab_det_room = true;
                if (is_first_char) lab_det_char = true;
                if (is_skinned_char) s_char_det_logged = true;
                LOGI("  [LAB-DET ci=%zu f=%d] rt=0x%llx d=0x%llx vs=%p(attr=0x%x,int=0x%x,ubo=0x%x) fs=%p(ubo=0x%x,tex=0x%x) nb=%u na=%u cnt=%u bv=%d mn=%u mx=%u vbsz=%u",
                     ci, s_gpu_log, (unsigned long long)cur_c_keys[0], (unsigned long long)cur_d_key,
                     c.vs_data, vs->info.input_attr_mask, vs->info.int_attr_mask, vs->info.used_ubo_mask,
                     c.fs_data, fs ? fs->info.used_ubo_mask : 0u, fs ? fs->info.used_tex_mask : 0u, nb, na,
                     c.count, c.base_vtx, c.min_vtx, c.max_vtx, c.vb_size[0]);
                LOGI("    [STATE] ds=0x%llx cs=0x%x bs=0x%llx cm=0x%x vp=(%.0f,%.0f,%.0fx%.0f) vpd=(%.3f,%.3f) sc=(%d,%d,%ux%u)",
                     (unsigned long long)c.ds_state, c.color_state, (unsigned long long)c.blend_state, c.chan_mask,
                     vp.x, vp.y, vp.w, vp.h, c.vp_depth[0], c.vp_depth[1], sc.x, sc.y, sc.w, sc.h);
                for (uint32_t ai = 0; ai < na; ai++) {
                    uint32_t loc = vattrs[ai].loc;
                    uint32_t va = c.vattr[loc];
                    uint32_t st = (va >> 24) & 0x7u;
                    uint32_t stride = c.vstrm[st] & 0xFFFFu;
                    const uint8_t* vp0 = (const uint8_t*)(s_gpu_vb_mapped + bind_offs[vattrs[ai].binding] + vattrs[ai].offset);
                    LOGI("    [VA loc=%u] nvn=0x%x rel=%u st=%u str=%u vk=%u int=%d raw=%02x%02x%02x%02x %02x%02x%02x%02x",
                         loc, va & 0xFFFFu, vattrs[ai].offset, st, stride, vattrs[ai].fmt,
                         (vs->info.int_attr_mask & (1u << loc)) ? 1 : 0,
                         vp0[0], vp0[1], vp0[2], vp0[3], vp0[4], vp0[5], vp0[6], vp0[7]);
                }
                if (is_skinned_char && nb > 0 && vbinds[0].stride >= 32) {
                    const uint8_t* vb = (const uint8_t*)(s_gpu_vb_mapped + bind_offs[0]);
                    for (uint32_t vi = 0; vi < 16 && vi < vtx_span; vi++) {
                        const uint8_t* p = vb + vi * vbinds[0].stride;
                        const int16_t* p16 = (const int16_t*)p;
                        LOGI("    [CHAR-VTX v=%u] pos16=(%d,%d,%d,%d) bone=(%u,%u,%u,%u) wt=(%u,%u,%u,%u)",
                             vi, p16[0], p16[1], p16[2], p16[3], p[24], p[25], p[26], p[27], p[28], p[29], p[30], p[31]);
                    }
                    uint32_t uoff = c.ubo_arena_off[0][0], usz = c.ubo_arena_sz[0][0];
                    if (uoff != UINT32_MAX && uoff + usz <= ub_copy) {
                        const float* uf = (const float*)(s_gpu_ub_mapped + uoff);
                        const uint32_t* uu = (const uint32_t*)(s_gpu_ub_mapped + uoff);
                        uint32_t nvec = usz / 16u;
                        for (uint32_t vi = 0; vi < nvec && vi < 160u; vi++) {
                            LOGI("    [CHAR-UBO +0x%03x] %.4f %.4f %.4f %.4f | %08x %08x %08x %08x",
                                 vi * 16u, uf[vi*4+0], uf[vi*4+1], uf[vi*4+2], uf[vi*4+3],
                                 uu[vi*4+0], uu[vi*4+1], uu[vi*4+2], uu[vi*4+3]);
                        }
                    }
                }
                for (uint32_t sl = 0; sl < 16; sl++) {
                    const auto& tr = c.tex[sl];
                    bool used = fs && ((fs->info.used_tex_mask & (1u << sl)) != 0);
                    if (tr.key || used) {
                        uint32_t px0 = (!tr.is_rt && tr.rgba) ? *(const uint32_t*)tr.rgba : 0u;
                        LOGI("    [TEX sl=%u used=%d] key=0x%llx rt=%d %dx%d fmt=0x%x rgba=%d px0=0x%08x",
                             sl, used ? 1 : 0, (unsigned long long)tr.key, tr.is_rt ? 1 : 0, tr.w, tr.h, tr.fmt, tr.rgba ? 1 : 0, px0);
                    }
                }
                for (int st2 = 0; st2 < 2; st2++) {
                    uint32_t um = (st2 == 0) ? vs->info.used_ubo_mask : (fs ? fs->info.used_ubo_mask : 0u);
                    for (uint32_t sl2 = 0; sl2 < 12; sl2++) {
                        if (c.ubo_arena_off[st2][sl2] != UINT32_MAX || (um & (1u << sl2))) {
                            uint32_t off = c.ubo_arena_off[st2][sl2];
                            uint32_t sz = c.ubo_arena_sz[st2][sl2];
                            const float* uf = (off != UINT32_MAX && off + 32 <= ub_copy) ? (const float*)(s_gpu_ub_mapped + off) : nullptr;
                            if (uf) {
                                LOGI("    [UBO st=%d sl=%u used=%d sz=%u] %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f",
                                     st2, sl2, (um & (1u << sl2)) ? 1 : 0, sz, uf[0], uf[1], uf[2], uf[3], uf[4], uf[5], uf[6], uf[7]);
                            } else {
                                LOGI("    [UBO st=%d sl=%u used=%d sz=%u] UNBOUND", st2, sl2, (um & (1u << sl2)) ? 1 : 0, sz);
                            }
                        }
                    }
                }
            }
            drawn_cnt++;
            rp_draws++;
            uint32_t ic = c.inst_cnt > 0 ? c.inst_cnt : 1u;
            rp_tris += (uint64_t)(c.count / 3u) * (uint64_t)ic;
            if (fs) {
                rp_fs_draws++;
                uint32_t fsz = (uint32_t)(fs->info.spirv.size() * 4u);
                if (fsz > rp_max_fs) rp_max_fs = fsz;
            }
            if (vs) {
                uint32_t vsz = (uint32_t)(vs->info.spirv.size() * 4u);
                if (vsz > rp_max_vs) rp_max_vs = vsz;
            }
            if ((c.poly_state & 3u) == 0u) rp_nocull++;
            if (c.ds_state & 1ULL) rp_dt_cnt++;
            if (c.ds_state & 2ULL) rp_dw_cnt++;
            rp_df_mask |= (1u << ((c.ds_state >> 4) & 0xFu));
            if (s_gpu_log == 1200 && rp_begin_cnt == 1) {
                static uint32_t s_rp0_dbg = 0;
                uint32_t d_tris = (c.count / 3u) * (c.inst_cnt > 0 ? c.inst_cnt : 1u);
                if (s_rp0_dbg < 12 || (fs && s_rp0_dbg < 24) || d_tris >= 800 || is_occ_draw) {
                    if (s_rp0_dbg < 40) {
                        s_rp0_dbg++;
                        LOGI("[RP0-DRAW #%u] %s cnt=%u inst=%u tris=%u occ=%d dt=%llu dw=%llu df=%llu cu=%u ff=%u vs=%uB fs=%uB vp=(%.0f,%.0f,%.0fx%.0f) sc=(%d,%d,%ux%u) va0=0x%x",
                             rp_draws, c.indexed ? "IDX" : "ARR", c.count, c.inst_cnt, d_tris, is_occ_draw ? 1 : 0,
                             (unsigned long long)(c.ds_state & 1ULL), (unsigned long long)((c.ds_state >> 1) & 1ULL),
                             (unsigned long long)((c.ds_state >> 4) & 0xFULL),
                             c.poly_state & 3u, (c.poly_state >> 4) & 0xFu,
                             (uint32_t)(vs->info.spirv.size() * 4u), fs ? (uint32_t)(fs->info.spirv.size() * 4u) : 0u,
                             vp.x, vp.y, vp.w, vp.h, sc.x, sc.y, sc.w, sc.h, c.vattr[0] & 0xffffu);
                    }
                }
            }
        }
    }
    cur_ci = cmd_count;
    flush_rp_end();
    uint32_t ts_blit0 = UINT32_MAX, ts_blit1 = UINT32_MAX;
    if (cur_ts_pool && pCmdWriteTimestamp && ts_idx < 126) {
        ts_blit0 = ts_idx++;
        pCmdWriteTimestamp(s_cmd_buf, 0x2000, cur_ts_pool, ts_blit0);
    }

    GpuRtEntry* pres = nullptr;
    if (present_rt_key) {
        auto it = s_gpu_rt_cache.find(present_rt_key);
        if (it != s_gpu_rt_cache.end() && !it->second.is_depth) pres = &it->second;
    }
    if (!pres && last_color_rt_key) {
        auto it = s_gpu_rt_cache.find(last_color_rt_key);
        if (it != s_gpu_rt_cache.end() && !it->second.is_depth) pres = &it->second;
    }
    // If present RT is invalid or main 3D scene exists, ensure we have a valid presentation target
    if (!pres && main_3d_rt_key && s_gpu_rt_cache.count(main_3d_rt_key)) {
        pres = &s_gpu_rt_cache[main_3d_rt_key];
    }
    GpuRtEntry* m3d_ent = (main_3d_rt_key && s_gpu_rt_cache.count(main_3d_rt_key)) ? &s_gpu_rt_cache[main_3d_rt_key] : nullptr;
    GpuRtEntry* ui_ent = (pres && pres != m3d_ent) ? pres : nullptr;
    if (!pres && m3d_ent) pres = m3d_ent;

    (void)out_1280x720;
    bool has_sw = ensure_swapchain_locked() && s_swapchain != 0 && pAcquireNextImageKHR && pQueuePresentKHR;
    uint32_t sw_idx = 0;
    if (has_sw) {
        VkResult arc = pAcquireNextImageKHR(s_device, s_swapchain, 1000000000ULL, s_acq_sems[cur], 0, &sw_idx);
        if (arc != 0 && arc != 1000001003) {
            s_swap_dirty = true;
            has_sw = false;
        }
    }

    if (has_sw) {
        VkImage sw_img = s_swap_imgs[sw_idx];
        bool do_blend_ui = (m3d_ent && m3d_ent->img && ui_ent && ui_ent->img && s_left_menu_659 &&
                            s_swap_blend_pipe && s_swap_blend_rp && sw_idx < s_swap_fbs.size() &&
                            s_swap_fbs[sw_idx] && s_fs_quad_vb && s_sampler && pAllocDescSets && pUpdateDescSets);
        if (do_blend_ui) {
            // Step 1: Blit 3D scene -> swapchain image
            VkImgBarrier bm1{45, nullptr, 0x1420, 0x800, 5, 6 /*TSRC*/, ~0u, ~0u, m3d_ent->img, 1, 0, 1, 0, 1};
            VkImgBarrier bs1{45, nullptr, 0, 0x1000, 0, 7 /*TDST*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
            VkImgBarrier pre_m[2] = {bm1, bs1};
            pCmdBarrier(s_cmd_buf, 0x1420, 0x1000, 0, 0, nullptr, 0, nullptr, 2, pre_m);
            VkImgBlit b3d{1,0,0,1, {{0,0,0},{m3d_ent->w,m3d_ent->h,1}}, 1,0,0,1, {{0,0,0},{1280,720,1}}};
            pCmdBlitImg(s_cmd_buf, m3d_ent->img, 6, sw_img, 7, 1, &b3d, 1);
            VkImgBarrier bm2{45, nullptr, 0x800, 0x20, 6, 5 /*SRO*/, ~0u, ~0u, m3d_ent->img, 1, 0, 1, 0, 1};
            VkImgBarrier bs2{45, nullptr, 0x1000, 0x180, 7, 2 /*COLOR_ATT*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
            VkImgBarrier mid_m[2] = {bm2, bs2};
            pCmdBarrier(s_cmd_buf, 0x1000, 0x400, 0, 0, nullptr, 0, nullptr, 2, mid_m);

            // Step 2: Alpha-blend UI RT over 3D scene directly on GPU swapchain image
            VkDescriptorSet dset = 0;
            auto dit = s_ui_blend_dsets.find(ui_ent->view);
            if (dit != s_ui_blend_dsets.end()) {
                dset = dit->second;
            } else {
                struct { uint32_t s; const void* p; uint64_t dp; uint32_t cnt; const uint64_t* pDSL; } dsai{34, nullptr, s_desc_pool, 1, &s_dsl};
                if (pAllocDescSets(s_device, &dsai, &dset) == 0 && dset) {
                    struct { uint64_t samp; VkImageView iv; uint32_t lay; } dii{s_sampler, ui_ent->view, 5 /*SRO*/};
                    struct { uint32_t s; const void* p; uint64_t ds; uint32_t b, a, cnt, dt; const void* pii; const void* pbi; const void* pbv; } wds{35, nullptr, dset, 0, 0, 1, 1, &dii, nullptr, nullptr};
                    pUpdateDescSets(s_device, 1, &wds, 0, nullptr);
                    s_ui_blend_dsets[ui_ent->view] = dset;
                }
            }
            if (dset) {
                struct { uint32_t s; const void* p; uint64_t rp, fb; int32_t x, y; uint32_t w, h, cc; const void* pc; } rpbi{43, nullptr, s_swap_blend_rp, s_swap_fbs[sw_idx], 0, 0, 1280, 720, 0, nullptr};
                pCmdBeginRenderPass(s_cmd_buf, &rpbi, 0);
                pCmdBindPipeline(s_cmd_buf, 0, s_swap_blend_pipe);
                struct { float x,y,w,h,md,xd; } vp_f{0,0,1280,720,0,1};
                struct { int32_t x,y; uint32_t w,h; } sc_f{0,0,1280,720};
                pCmdSetViewport(s_cmd_buf, 0, 1, &vp_f);
                pCmdSetScissor(s_cmd_buf, 0, 1, &sc_f);
                pCmdBindDescSets(s_cmd_buf, 0, s_pipe_layout, 0, 1, &dset, 0, nullptr);
                VkDeviceSize zoff = 0;
                pCmdBindVertexBuffers(s_cmd_buf, 0, 1, &s_fs_quad_vb, &zoff);
                pCmdDraw(s_cmd_buf, 6, 1, 0, 0);
                pCmdEndRenderPass(s_cmd_buf);
            }
            VkImgBarrier bs3{45, nullptr, 0x180, 0, 2, 1000001002u /*PRESENT_SRC_KHR*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
            pCmdBarrier(s_cmd_buf, 0x400, 0x2000, 0, 0, nullptr, 0, nullptr, 1, &bs3);
        } else {
            GpuRtEntry* src_ent = (m3d_ent && ui_ent && !s_left_menu_659) ? ui_ent : (m3d_ent ? m3d_ent : pres);
            if (src_ent && src_ent->img) {
                int sw = src_ent->w, sh = src_ent->h;
                if (src_ent == ui_ent || src_ent == pres) {
                    if (pres_vp_w > 0 && pres_vp_w <= src_ent->w) sw = pres_vp_w;
                    else if (src_ent == pres && present_w > 0 && present_w <= src_ent->w) sw = present_w;
                    if (pres_vp_h > 0 && pres_vp_h <= src_ent->h) sh = pres_vp_h;
                    else if (src_ent == pres && present_h > 0 && present_h <= src_ent->h) sh = present_h;
                }
                VkImgBarrier b1{45, nullptr, 0x1420, 0x800, 5, 6 /*TSRC*/, ~0u, ~0u, src_ent->img, 1, 0, 1, 0, 1};
                VkImgBarrier b2{45, nullptr, 0, 0x1000, 0, 7 /*TDST*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
                VkImgBarrier pre[2] = {b1, b2};
                pCmdBarrier(s_cmd_buf, 0x1420, 0x1000, 0, 0, nullptr, 0, nullptr, 2, pre);
                VkImgBlit blit{1,0,0,1, {{0,0,0},{sw,sh,1}}, 1,0,0,1, {{0,0,0},{1280,720,1}}};
                pCmdBlitImg(s_cmd_buf, src_ent->img, 6, sw_img, 7, 1, &blit, 1);
                VkImgBarrier b3{45, nullptr, 0x800, 0x20, 6, 5 /*SRO*/, ~0u, ~0u, src_ent->img, 1, 0, 1, 0, 1};
                VkImgBarrier b4{45, nullptr, 0x1000, 0, 7, 1000001002u /*PRESENT_SRC_KHR*/, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
                VkImgBarrier post[2] = {b3, b4};
                pCmdBarrier(s_cmd_buf, 0x1000, 0x2000, 0, 0, nullptr, 0, nullptr, 2, post);
            } else {
                VkImgBarrier bc{45, nullptr, 0, 0, 0, 1000001002u, ~0u, ~0u, sw_img, 1, 0, 1, 0, 1};
                pCmdBarrier(s_cmd_buf, 0x1, 0x2000, 0, 0, nullptr, 0, nullptr, 1, &bc);
            }
        }
    }

    if (cur_ts_pool && pCmdWriteTimestamp && ts_idx < 128) {
        ts_blit1 = ts_idx++;
        pCmdWriteTimestamp(s_cmd_buf, 0x2000, cur_ts_pool, ts_blit1);
    }
    s_rt_init_layouts[cur] = true;
    pEndCB(s_cmd_buf);
    auto t_vk1 = std::chrono::steady_clock::now();
    VkResult rc = 0;
    if (has_sw) {
        uint32_t wstage = 0x1400u;
        struct { uint32_t s; const void* p; uint32_t wc; const VkSemaphore* pw; const uint32_t* pm; uint32_t cbc; const VkCommandBuffer* pcb; uint32_t sc; const VkSemaphore* ps; } si{4, nullptr, 1, &s_acq_sems[cur], &wstage, 1, &s_cmd_buf, 1, &s_pres_sems[sw_idx]};
        rc = pQueueSubmit(s_queue, 1, &si, s_fences[cur]);
    } else {
        VkSubmit si{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
        rc = pQueueSubmit(s_queue, 1, &si, s_fences[cur]);
    }
    if (rc == 0) {
        s_fence_submitted[cur] = true;
        s_slot_occ_queries[cur] = std::move(frame_occ_queries);
        s_slot_occ_qidx[cur] = occ_qidx;
        s_slot_has_ui[cur] = (m3d_ent && ui_ent && ui_ent->img);
        s_slot_gpu_log[cur] = s_gpu_log;
        s_slot_rp_prof[cur] = std::move(frame_rp_prof);
        s_slot_ts_cnt[cur] = ts_idx;
        s_slot_ts_blit0[cur] = ts_blit0;
        s_slot_ts_blit1[cur] = ts_blit1;
    }
    if (has_sw && rc == 0) {
        VkPresentInfoKHR pi{1000001001u, nullptr, 1, &s_pres_sems[sw_idx], 1, &s_swapchain, &sw_idx, nullptr};
        VkResult prc = pQueuePresentKHR(s_queue, &pi);
        if (prc != 0 && prc != 1000001003) s_swap_dirty = true;
    }
    uint32_t rslot = s_fence_submitted[prv] ? prv : cur;
    if (s_fence_submitted[rslot]) {
        pWaitFences(s_device, 1, &s_fences[rslot], 1, 5000000000ULL);
        s_fence_submitted[rslot] = false;
    }
    flush_pending_retires_locked();
    auto t_w_fence = std::chrono::steady_clock::now();
    const auto& rocc = s_slot_occ_queries[rslot];
    uint32_t rqidx = s_slot_occ_qidx[rslot];
    uint64_t rqpool = s_occ_query_pools[rslot];
    if (rc == 0 && !rocc.empty()) {
        std::vector<uint64_t> qres(rqidx > 0 ? rqidx : 1, 0);
        if (rqidx > 0 && rqpool && pGetQueryPoolResults) {
            pGetQueryPoolResults(s_device, rqpool, 0, rqidx, qres.size() * sizeof(uint64_t), qres.data(), sizeof(uint64_t), 0x3);
        }
        struct timespec ts_occ{}; clock_gettime(CLOCK_MONOTONIC, &ts_occ);
        uint64_t now_ns = (uint64_t)ts_occ.tv_sec * 1000000000ULL + (uint64_t)ts_occ.tv_nsec;
        uint32_t occ_pass = 0, occ_zero = 0;
        for (const auto& q : rocc) {
            uint64_t raw = (q.qidx < rqidx) ? qres[q.qidx] : 1ULL;
            uint64_t samples = (raw > 0) ? (raw == 1ULL ? 10000ULL : raw * 100ULL) : 0ULL;
            if (samples > 0) occ_pass++; else occ_zero++;
            if (q.addr >= 0x40000000ULL && q.addr < 0x8000000000ULL) {
                uint64_t pair[2] = {samples, now_ns};
                memcpy((void*)(uintptr_t)q.addr, pair, 16);
            }
        }
        int rlog = s_slot_gpu_log[rslot];
        if (rlog < 10 || (rlog % 60) == 0) {
            LOGI("[OCC-VK #%d] queries=%zu (hw=%u) passed=%u culled=%u", rlog, rocc.size(), rqidx, occ_pass, occ_zero);
        }
    }
    auto t_w_qres = std::chrono::steady_clock::now();
    {
        int rlog = s_slot_gpu_log[rslot];
        uint64_t rtspool = s_ts_query_pools[rslot];
        uint32_t rtscnt = s_slot_ts_cnt[rslot];
        if (rtspool && rtscnt >= 2 && pGetQueryPoolResults && rlog >= 660 && (rlog % 60) == 0) {
            uint64_t ts_vals[128]{};
            if (pGetQueryPoolResults(s_device, rtspool, 0, rtscnt, sizeof(ts_vals), ts_vals, sizeof(uint64_t), 0x3) == 0) {
                uint64_t t_start = ts_vals[0];
                uint64_t t_end = (s_slot_ts_blit1[rslot] < rtscnt) ? ts_vals[s_slot_ts_blit1[rslot]] : ts_vals[rtscnt - 1];
                uint64_t t_span = (t_end > t_start) ? (t_end - t_start) : 1ULL;
                const auto& rps = s_slot_rp_prof[rslot];
                uint64_t b_ticks = (s_slot_ts_blit0[rslot] < rtscnt && s_slot_ts_blit1[rslot] < rtscnt && ts_vals[s_slot_ts_blit1[rslot]] > ts_vals[s_slot_ts_blit0[rslot]])
                    ? (ts_vals[s_slot_ts_blit1[rslot]] - ts_vals[s_slot_ts_blit0[rslot]]) : 0ULL;
                LOGI("[GPU-TS #%d] rps=%zu blit_rb=%.1f%% | total_ticks=%llu",
                     rlog, rps.size(), 100.0 * (double)b_ticks / (double)t_span, (unsigned long long)t_span);
                for (size_t ri = 0; ri < rps.size(); ri++) {
                    const auto& rp = rps[ri];
                    uint64_t dt = (rp.t1 < rtscnt && rp.t0 < rtscnt && ts_vals[rp.t1] > ts_vals[rp.t0]) ? (ts_vals[rp.t1] - ts_vals[rp.t0]) : 0ULL;
                    double pct = 100.0 * (double)dt / (double)t_span;
                    if (rlog == 900 || rlog == 1200) {
                        LOGI("  [GPU-RP-ALL #%02zu] %dx%d(c=%d,d=%d) draws=%u tris=%llu fs=%u nocull=%u occ=%u dt=%u dw=%u spv=(%u,%u) ticks=%llu (%.1f%%)",
                             ri, rp.w, rp.h, rp.has_c ? 1 : 0, rp.has_d ? 1 : 0, rp.draws,
                             (unsigned long long)rp.tris, rp.fs_draws, rp.nocull,
                             rp.occ_cnt, rp.dt_cnt, rp.dw_cnt, rp.max_vs_spv, rp.max_fs_spv,
                             (unsigned long long)dt, pct);
                    }
                    if (pct >= 1.5 || rp.draws >= 10) {
                        LOGI("  [GPU-RP #%02zu] %dx%d(c=%d,d=%d) draws=%u tris=%llu fs=%u nocull=%u occ=%u dt=%u dw=%u spv=(%u,%u) -> %.1f%%",
                             ri, rp.w, rp.h, rp.has_c ? 1 : 0, rp.has_d ? 1 : 0, rp.draws,
                             (unsigned long long)rp.tris, rp.fs_draws, rp.nocull,
                             rp.occ_cnt, rp.dt_cnt, rp.dw_cnt, rp.max_vs_spv, rp.max_fs_spv, pct);
                    }
                }
            }
        }
    }
    s_readback_mem = s_readback_mems[rslot];
    s_readback_mapped = s_readback_mappeds[rslot];
    if (s_rb_need_inval && pInvalMapped && s_readback_mem) {
        struct { uint32_t s; const void* p; VkDeviceMemory m; uint64_t o, sz; } mr{6, nullptr, s_readback_mem, 0, ~0ULL};
        pInvalMapped(s_device, 1, &mr);
    }
    auto t_vk2 = std::chrono::steady_clock::now();
    auto t_vk3 = std::chrono::steady_clock::now();
    if (s_gpu_log < 5 || (s_gpu_log % 15) == 0) {
        double ms_rec = std::chrono::duration<double, std::milli>(t_vk1 - t_vk0).count();
        double ms_wait = std::chrono::duration<double, std::milli>(t_vk2 - t_vk1).count();
        double ms_comp = std::chrono::duration<double, std::milli>(t_vk3 - t_vk2).count();
        double ms_wf = std::chrono::duration<double, std::milli>(t_w_fence - t_vk1).count();
        double ms_wq = std::chrono::duration<double, std::milli>(t_w_qres - t_w_fence).count();
        double ms_wi = std::chrono::duration<double, std::milli>(t_vk2 - t_w_qres).count();
        LOGI("[PERF-VK #%d] rec=%.2fms wait=%.2fms(fence=%.2f qres=%.2f inval=%.2f) comp=%.2fms draws=%u/%u",
             s_gpu_log, ms_rec, ms_wait, ms_wf, ms_wq, ms_wi, ms_comp, drawn_cnt, total_draw_cmds);
        LOGI("[PERF-VK-SUB #%d] pre=%.2fms vb_ib=%.2fms pipe=%.2fms desc=%.2fms(hit=%u miss=%u) cmd=%.2fms rp=%u",
             s_gpu_log, ms_pre, ms_vbib, ms_pipe, ms_desc, ds_hit_cnt, ds_miss_cnt, ms_cmd, rp_begin_cnt);
    }
    if (s_gpu_log < 12 || (s_gpu_log % 60) == 0 || trace_frame) {
        uint32_t px0 = 0, pxc = 0;
        if (false && s_readback_mapped) {
            const uint32_t* p32 = (const uint32_t*)s_readback_mapped;
            px0 = p32[0]; pxc = p32[360 * 1280 + 640];
        }
        if (s_pipe_cache && pGetPipelineCacheData && s_gpu_pipe_cache.size() >= s_pipe_cache_saved_cnt + 25) {
            size_t csz = 0;
            if (pGetPipelineCacheData(s_device, s_pipe_cache, &csz, nullptr) == 0 && csz > 0 && csz < 64 * 1024 * 1024) {
                std::vector<uint8_t> cbuf(csz);
                if (pGetPipelineCacheData(s_device, s_pipe_cache, &csz, cbuf.data()) == 0) {
                    if (FILE* pf = fopen(ac2_paths::pipe_cache(), "wb")) {
                        fwrite(cbuf.data(), 1, csz, pf);
                        fclose(pf);
                        s_pipe_cache_saved_cnt = s_gpu_pipe_cache.size();
                    }
                }
            }
        }
        LOGI("[NVN-VK-GPU #%d] >>> Executed %u/%u draws (cmds=%zu sk:sh=%u rp=%u ib=%u pipe=%u desc=%u) pres=0x%llx px0=0x%08x pxc=0x%08x ub=%zuKB vb=%zuKB ib=%zuKB shaders=%zu pipes=%zu rts=%zu rc=%d <<<",
             s_gpu_log, drawn_cnt, total_draw_cmds, cmd_count, sk_sh, sk_rp, sk_ib, sk_pipe, sk_desc,
             (unsigned long long)(pres ? pres->img : 0), px0, pxc,
             ub_copy / 1024, vb_head / 1024, ib_head / 1024,
             s_gpu_sh_cache.size(), s_gpu_pipe_cache.size(), s_gpu_rt_cache.size(), rc);
    }
    VkImage dst_img = s_gpu_pres_img ? s_gpu_pres_img : s_rt_image;
    if (false && (deep480 || s_gpu_log == 480 || s_gpu_log == 900) && rc == 0 && s_readback_buf && s_readback_mapped) {
        struct ProbeRt { uint64_t key; int w, h, fmt; VkImage img; };
        std::vector<ProbeRt> prs;
        for (auto& kv : s_gpu_rt_cache) {
            if (!kv.second.is_depth && kv.second.img && kv.second.layout_init && (kv.second.vk_fmt == 37 || kv.second.vk_fmt == 43 || kv.second.vk_fmt == 97 || kv.second.vk_fmt == 76)) {
                prs.push_back({kv.first, kv.second.w, kv.second.h, kv.second.fmt, kv.second.img});
                if (prs.size() >= 64) break;
            }
        }
        if (!prs.empty()) {
            pResetFences(s_device, 1, &s_fence);
            pResetCB(s_cmd_buf, 0);
            pBeginCB(s_cmd_buf, &cbbi);
            for (size_t pi = 0; pi < prs.size(); pi++) {
                const auto& pr = prs[pi];
                VkImgBarrier b1{45, nullptr, 0x420u, 0x800u, 5u, 6u, ~0u, ~0u, pr.img, 1, 0, 1, 0, 1};
                pCmdBarrier(s_cmd_buf, 0x480u, 0x800u, 0, 0, nullptr, 0, nullptr, 1, &b1);
                VkBufImgCopy bc0{pi * 8ULL, 0, 0, 1, 0, 0, 1, {0, 0, 0}, {1, 1, 1}};
                VkBufImgCopy bcc{pi * 8ULL + 4ULL, 0, 0, 1, 0, 0, 1, {pr.w / 2, pr.h / 2, 0}, {1, 1, 1}};
                pCmdCopyImgToBuf(s_cmd_buf, pr.img, 6u, s_readback_buf, 1, &bc0);
                pCmdCopyImgToBuf(s_cmd_buf, pr.img, 6u, s_readback_buf, 1, &bcc);
                VkImgBarrier b2{45, nullptr, 0x800u, 0x20u, 6u, 5u, ~0u, ~0u, pr.img, 1, 0, 1, 0, 1};
                pCmdBarrier(s_cmd_buf, 0x800u, 0x80u, 0, 0, nullptr, 0, nullptr, 1, &b2);
            }
            pEndCB(s_cmd_buf);
            VkSubmit psi{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
            if (pQueueSubmit(s_queue, 1, &psi, s_fence) == 0) {
                pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
                const uint32_t* p32 = (const uint32_t*)s_readback_mapped;
                for (size_t pi = 0; pi < prs.size(); pi++) {
                    LOGI("  [P480-RT-PX] key=0x%llx (%dx%d fmt=0x%x) px0=0x%08x pxc=0x%08x%s",
                         (unsigned long long)prs[pi].key, prs[pi].w, prs[pi].h, prs[pi].fmt,
                         p32[pi * 2], p32[pi * 2 + 1], prs[pi].key == present_rt_key ? " [PRES]" : "");
                }
            }
        }
        if (deep480 && main_3d_rt_key && s_gpu_rt_cache.count(main_3d_rt_key)) {
            GpuRtEntry& m3d = s_gpu_rt_cache[main_3d_rt_key];
            if (m3d.img && dst_img) {
                pResetFences(s_device, 1, &s_fence);
                pResetCB(s_cmd_buf, 0);
                pBeginCB(s_cmd_buf, &cbbi);
                VkImgBarrier b1{45, nullptr, 0x420u, 0x800u, 5u, 6u, ~0u, ~0u, m3d.img, 1, 0, 1, 0, 1};
                VkImgBarrier b2{45, nullptr, 0x800u, 0x1000u, 6u, 7u, ~0u, ~0u, dst_img, 1, 0, 1, 0, 1};
                VkImgBarrier pre2[2] = {b1, b2};
                pCmdBarrier(s_cmd_buf, 0x480u, 0x1000u, 0, 0, nullptr, 0, nullptr, 2, pre2);
                VkImgBlit bl{1,0,0,1, {{0,0,0},{m3d.w,m3d.h,1}}, 1,0,0,1, {{0,0,0},{1280,720,1}}};
                pCmdBlitImg(s_cmd_buf, m3d.img, 6u, dst_img, 7u, 1, &bl, 1);
                VkImgBarrier b3{45, nullptr, 0x800u, 0x20u, 6u, 5u, ~0u, ~0u, m3d.img, 1, 0, 1, 0, 1};
                VkImgBarrier b4{45, nullptr, 0x1000u, 0x800u, 7u, 6u, ~0u, ~0u, dst_img, 1, 0, 1, 0, 1};
                VkImgBarrier post2[2] = {b3, b4};
                pCmdBarrier(s_cmd_buf, 0x1000u, 0x1080u, 0, 0, nullptr, 0, nullptr, 2, post2);
                VkBufImgCopy ob{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {1280, 720, 1}};
                pCmdCopyImgToBuf(s_cmd_buf, dst_img, 6u, s_readback_buf, 1, &ob);
                pEndCB(s_cmd_buf);
                VkSubmit si2{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
                if (pQueueSubmit(s_queue, 1, &si2, s_fence) == 0) {
                    pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
                    const uint32_t* p32 = (const uint32_t*)s_readback_mapped;
                    uint32_t nz = 0, nrgb = 0, first_x = 0, first_y = 0, first_px = 0;
                    for (uint32_t y = 0; y < 720; y++) {
                        for (uint32_t x = 0; x < 1280; x++) {
                            uint32_t px = p32[y * 1280 + x];
                            if (px != 0) {
                                nz++;
                                if ((px & 0x00ffffffu) != 0) {
                                    if (nrgb == 0) { first_x = x; first_y = y; first_px = px; }
                                    nrgb++;
                                }
                            }
                        }
                    }
                    LOGI("  [P480-MAIN3D-STATS] key=0x%llx nz=%u/921600 nrgb=%u first=(%u,%u)=0x%08x",
                         (unsigned long long)main_3d_rt_key, nz, nrgb, first_x, first_y, first_px);
                    FILE* fp = fopen("/sdcard/Download/rt_3d_scene.bmp", "wb");
                    if (fp) {
                        uint32_t data_sz = 1280u * 720u * 3u;
                        uint8_t hdr[54] = {0};
                        hdr[0]='B'; hdr[1]='M';
                        uint32_t fsz = 54u + data_sz; memcpy(hdr+2, &fsz, 4);
                        uint32_t off = 54u; memcpy(hdr+10, &off, 4);
                        uint32_t bisz = 40u; memcpy(hdr+14, &bisz, 4);
                        int32_t bw = 1280, bh = -720; memcpy(hdr+18, &bw, 4); memcpy(hdr+22, &bh, 4);
                        uint16_t pl = 1, bpp = 24; memcpy(hdr+26, &pl, 2); memcpy(hdr+28, &bpp, 2);
                        fwrite(hdr, 1, 54, fp);
                        std::vector<uint8_t> row(1280u * 3u);
                        for (uint32_t y = 0; y < 720; y++) {
                            for (uint32_t x = 0; x < 1280; x++) {
                                uint32_t px = p32[y * 1280 + x];
                                row[x*3+0] = (uint8_t)(px & 0xffu);
                                row[x*3+1] = (uint8_t)((px >> 8) & 0xffu);
                                row[x*3+2] = (uint8_t)((px >> 16) & 0xffu);
                            }
                            fwrite(row.data(), 1, 1280u * 3u, fp);
                        }
                        fclose(fp);
                        LOGI("  [P480-MAIN3D-BMP] Saved /sdcard/Download/rt_3d_scene.bmp");
                    }
                }
            }
        }
    }
    s_gpu_log++;
    
    if (false && dump_lab_now && s_readback_mapped && rc == 0) {
        s_rts_dumped_654 = true;
        auto save_bmp_dump = [](const char* path, const uint32_t* p32, int w, int h) {
            FILE* fp = fopen(path, "wb");
            if (!fp) return;
            uint32_t data_sz = (uint32_t)w * (uint32_t)h * 3u;
            uint8_t hdr[54] = {0};
            hdr[0]='B'; hdr[1]='M';
            uint32_t fsz = 54u + data_sz; memcpy(hdr+2, &fsz, 4);
            uint32_t off = 54u; memcpy(hdr+10, &off, 4);
            uint32_t bisz = 40u; memcpy(hdr+14, &bisz, 4);
            int32_t bw = w, bh = -h; memcpy(hdr+18, &bw, 4); memcpy(hdr+22, &bh, 4);
            uint16_t pl = 1, bpp = 24; memcpy(hdr+26, &pl, 2); memcpy(hdr+28, &bpp, 2);
            fwrite(hdr, 1, 54, fp);
            std::vector<uint8_t> row((size_t)w * 3u);
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < w; x++) {
                    uint32_t px = p32[y * w + x];
                    row[x*3+0] = (uint8_t)(px & 0xffu);
                    row[x*3+1] = (uint8_t)((px >> 8) & 0xffu);
                    row[x*3+2] = (uint8_t)((px >> 16) & 0xffu);
                }
                fwrite(row.data(), 1, (size_t)w * 3u, fp);
            }
            fclose(fp);
        };
        struct DumpTarget { uint64_t key; int w, h, fmt; VkImage img; bool is_pres, is_m3d, is_last; };
        std::vector<DumpTarget> targets;
        for (auto& kv : s_gpu_rt_cache) {
            GpuRtEntry& rt = kv.second;
            if (rt.is_depth || !rt.img || rt.w < 240 || rt.h < 135) continue;
            targets.push_back({kv.first, rt.w, rt.h, rt.fmt, rt.img,
                              kv.first == present_rt_key, kv.first == main_3d_rt_key, kv.first == last_color_rt_key});
        }
        int count_saved = 0;
        for (size_t ti = 0; ti < targets.size(); ti++) {
            const auto& t = targets[ti];
            pResetFences(s_device, 1, &s_fence);
            pResetCB(s_cmd_buf, 0);
            pBeginCB(s_cmd_buf, &cbbi);
            VkImgBarrier b_src{45, nullptr, 0x420u, 0x800u, 5u, 6u, ~0u, ~0u, t.img, 1, 0, 1, 0, 1};
            VkImgBarrier b_dst{45, nullptr, 0x800u, 0x1000u, 6u, 7u, ~0u, ~0u, dst_img, 1, 0, 1, 0, 1};
            VkImgBarrier pre_bar[2] = {b_src, b_dst};
            pCmdBarrier(s_cmd_buf, 0x480u, 0x1000u, 0, 0, nullptr, 0, nullptr, 2, pre_bar);
            VkImgBlit blit_dump{1,0,0,1, {{0,0,0},{t.w,t.h,1}}, 1,0,0,1, {{0,0,0},{1280,720,1}}};
            pCmdBlitImg(s_cmd_buf, t.img, 6u, dst_img, 7u, 1, &blit_dump, 1);
            VkImgBarrier b_src_post{45, nullptr, 0x800u, 0x20u, 6u, 5u, ~0u, ~0u, t.img, 1, 0, 1, 0, 1};
            VkImgBarrier b_dst_post{45, nullptr, 0x1000u, 0x800u, 7u, 6u, ~0u, ~0u, dst_img, 1, 0, 1, 0, 1};
            VkImgBarrier post_bar[2] = {b_src_post, b_dst_post};
            pCmdBarrier(s_cmd_buf, 0x1000u, 0x1080u, 0, 0, nullptr, 0, nullptr, 2, post_bar);
            VkBufImgCopy bic_dump{0, 0, 0, 1, 0, 0, 1, {0,0,0}, {1280, 720, 1}};
            pCmdCopyImgToBuf(s_cmd_buf, dst_img, 6u, s_readback_buf, 1, &bic_dump);
            pEndCB(s_cmd_buf);
            VkSubmit sub_dump{4, nullptr, 0, nullptr, nullptr, 1, &s_cmd_buf, 0, nullptr};
            if (pQueueSubmit(s_queue, 1, &sub_dump, s_fence) == 0) {
                pWaitFences(s_device, 1, &s_fence, 1, 5000000000ULL);
                if (s_rb_need_inval && pInvalMapped && s_readback_mem) {
                    struct { uint32_t s; const void* p; VkDeviceMemory m; uint64_t o, sz; } mr{6, nullptr, s_readback_mem, 0, ~0ULL};
                    pInvalMapped(s_device, 1, &mr);
                }
                const uint32_t* p32 = (const uint32_t*)s_readback_mapped;
                uint32_t nz_count = 0;
                for (int i = 0; i < 1280 * 720; i++) if ((p32[i] & 0x00ffffffu) != 0) nz_count++;
                if (nz_count > 0 || t.is_pres || t.is_m3d || t.is_last) {
                    char filename[256];
                    snprintf(filename, sizeof(filename), "/sdcard/Download/rt664_%02zu_%dx%d_fmt%x_%s%s%snz%u.bmp",
                             ti + 1, t.w, t.h, t.fmt,
                             t.is_pres ? "PRES_" : "", t.is_m3d ? "M3D_" : "", t.is_last ? "LAST_" : "",
                             nz_count);
                    save_bmp_dump(filename, p32, 1280, 720);
                    count_saved++;
                    LOGI("  [RT-DUMP-654 #%zu] key=0x%llx %s (nz=%u)", ti + 1, (unsigned long long)t.key, filename, nz_count);
                }
            }
        }
        LOGI("[RT-DUMP-654] Saved %d non-empty/key RTs at frame #%d!", count_saved, s_gpu_log);
    }
return rc == 0;
}

bool is_ready() { return s_vk_ready; }
void* get_mapped_readback() { return s_readback_mapped; }

} // namespace nvn_vk
