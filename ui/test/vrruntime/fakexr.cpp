/*
  Q Light Controller Plus
  fakexr.cpp
*/

#include <vulkan/vulkan.h>
#define XR_USE_GRAPHICS_API_VULKAN
#if defined(_WIN32)
#include <windows.h>
#endif
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openxr/openxr_loader_negotiation.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <thread>

#include "fakexr.h"

namespace
{

FakeXrState &state()
{
    static FakeXrState s;
    return s;
}

struct Space { int kind; int hand; };           // 0 play, 1 view, 2 grip, 3 aim
struct Action { std::string name; };
struct Chain { std::vector<VkImage> images; std::vector<VkDeviceMemory> memory; int width, height; uint32_t next = 0; bool acquired = false; };

VkInstance g_vkInstance = VK_NULL_HANDLE;
VkPhysicalDevice g_physical = VK_NULL_HANDLE;
VkDevice g_device = VK_NULL_HANDLE;
uint32_t g_family = 0;
VkQueue g_queue = VK_NULL_HANDLE;
std::vector<std::string> g_paths = { "" };
std::vector<XrSessionState> g_events;
bool g_frameBegun = false, g_passthroughExists = false;

template <typename T, typename H> T *from(H handle) { return reinterpret_cast<T *>(handle); }
template <typename H, typename T> H to(T *object) { return reinterpret_cast<H>(object); }

void mistake(const std::string &text)
{
    std::lock_guard<std::mutex> guard(state().lock);
    if (std::find(state().mistakes.begin(), state().mistakes.end(), text) == state().mistakes.end())
        state().mistakes.push_back(text);
}

XrPosef pose(const FakeXrPose &p)
{
    XrPosef out;
    out.position = { p.pos[0], p.pos[1], p.pos[2] };
    out.orientation = { p.rot[0], p.rot[1], p.rot[2], p.rot[3] };
    return out;
}

XrVector3f turned(const float q[4], XrVector3f v)
{
    const XrVector3f t = { 2 * (q[1] * v.z - q[2] * v.y), 2 * (q[2] * v.x - q[0] * v.z), 2 * (q[0] * v.y - q[1] * v.x) };
    return { v.x + q[3] * t.x + q[1] * t.z - q[2] * t.y, v.y + q[3] * t.y + q[2] * t.x - q[0] * t.z,
             v.z + q[3] * t.z + q[0] * t.y - q[1] * t.x };
}

// ---- instance and system -------------------------------------------------

XrResult XRAPI_CALL EnumerateExtensions(const char *, uint32_t capacity, uint32_t *count, XrExtensionProperties *out)
{
    std::vector<const char *> names = { XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME, XR_EXT_LOCAL_FLOOR_EXTENSION_NAME,
                                        XR_EXT_HAND_TRACKING_EXTENSION_NAME };
    if (state().passthroughLayer)
        names.push_back(XR_FB_PASSTHROUGH_EXTENSION_NAME);
    *count = uint32_t(names.size());
    for (uint32_t i = 0; out != nullptr && i < capacity && i < names.size(); ++i)
    {
        std::strncpy(out[i].extensionName, names[i], XR_MAX_EXTENSION_NAME_SIZE - 1);
        out[i].extensionVersion = 1;
    }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL CreateInstance(const XrInstanceCreateInfo *, XrInstance *out) { *out = to<XrInstance>(&state()); return XR_SUCCESS; }
XrResult XRAPI_CALL DestroyInstance(XrInstance) { return XR_SUCCESS; }
XrResult XRAPI_CALL GetInstanceProperties(XrInstance, XrInstanceProperties *p)
{
    p->runtimeVersion = XR_MAKE_VERSION(1, 0, 0);
    std::strcpy(p->runtimeName, "QLC+ test headset");
    return XR_SUCCESS;
}
XrResult XRAPI_CALL GetSystem(XrInstance, const XrSystemGetInfo *, XrSystemId *id) { *id = 1; return XR_SUCCESS; }
XrResult XRAPI_CALL GetSystemProperties(XrInstance, XrSystemId, XrSystemProperties *p)
{
    std::strcpy(p->systemName, "Test headset");
    for (XrBaseOutStructure *n = reinterpret_cast<XrBaseOutStructure *>(p->next); n != nullptr; n = n->next)
        if (n->type == XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES2_FB)
            reinterpret_cast<XrSystemPassthroughProperties2FB *>(n)->capabilities = XR_PASSTHROUGH_CAPABILITY_BIT_FB;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL EnumerateBlendModes(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t capacity, uint32_t *count,
                                        XrEnvironmentBlendMode *out)
{
    *count = state().alphaBlend ? 2 : 1;
    if (capacity > 0) out[0] = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    if (capacity > 1 && state().alphaBlend) out[1] = XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL EnumerateViews(XrInstance, XrSystemId, XrViewConfigurationType, uint32_t capacity, uint32_t *count,
                                   XrViewConfigurationView *out)
{
    *count = 2;
    for (uint32_t i = 0; i < capacity && i < 2; ++i)
    {
        out[i].recommendedImageRectWidth = out[i].maxImageRectWidth = uint32_t(state().width);
        out[i].recommendedImageRectHeight = out[i].maxImageRectHeight = uint32_t(state().height);
        out[i].recommendedSwapchainSampleCount = out[i].maxSwapchainSampleCount = 1;
    }
    return XR_SUCCESS;
}

// ---- Vulkan --------------------------------------------------------------

XrResult XRAPI_CALL VulkanRequirements(XrInstance, XrSystemId, XrGraphicsRequirementsVulkanKHR *r)
{
    r->minApiVersionSupported = XR_MAKE_VERSION(1, 1, 0);
    r->maxApiVersionSupported = XR_MAKE_VERSION(1, 4, 0);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL CreateVulkanInstance(XrInstance, const XrVulkanInstanceCreateInfoKHR *info, VkInstance *out, VkResult *result)
{
    *result = vkCreateInstance(info->vulkanCreateInfo, info->vulkanAllocator, out);
    g_vkInstance = *out;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL VulkanDevice(XrInstance, const XrVulkanGraphicsDeviceGetInfoKHR *info, VkPhysicalDevice *out)
{
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(info->vulkanInstance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(info->vulkanInstance, &count, devices.data());
    *out = VK_NULL_HANDLE;
    for (VkPhysicalDevice d : devices)
    {
        VkPhysicalDeviceProperties p{};
        vkGetPhysicalDeviceProperties(d, &p);
        if (*out == VK_NULL_HANDLE || p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            *out = d;
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
            break;
    }
    g_physical = *out;
    return *out != VK_NULL_HANDLE ? XR_SUCCESS : XR_ERROR_RUNTIME_FAILURE;
}
XrResult XRAPI_CALL CreateVulkanDevice(XrInstance, const XrVulkanDeviceCreateInfoKHR *info, VkDevice *out, VkResult *result)
{
    if (state().plainDevice && info->vulkanCreateInfo->enabledExtensionCount > 0)
    {
        *result = VK_ERROR_EXTENSION_NOT_PRESENT;
        return XR_SUCCESS;
    }
    *result = vkCreateDevice(info->vulkanPhysicalDevice, info->vulkanCreateInfo, info->vulkanAllocator, out);
    return XR_SUCCESS;
}

uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags wanted)
{
    VkPhysicalDeviceMemoryProperties p{};
    vkGetPhysicalDeviceMemoryProperties(g_physical, &p);
    for (uint32_t i = 0; i < p.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (p.memoryTypes[i].propertyFlags & wanted) == wanted)
            return i;
    return 0;
}

// ---- session -------------------------------------------------------------

XrResult XRAPI_CALL CreateSession(XrInstance, const XrSessionCreateInfo *info, XrSession *out)
{
    const auto *b = reinterpret_cast<const XrGraphicsBindingVulkanKHR *>(info->next);
    g_device = b->device;
    g_physical = b->physicalDevice;
    g_family = b->queueFamilyIndex;
    vkGetDeviceQueue(g_device, g_family, b->queueIndex, &g_queue);
    *out = to<XrSession>(&g_events);
    g_events = { XR_SESSION_STATE_IDLE, XR_SESSION_STATE_READY };
    g_frameBegun = g_passthroughExists = false;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL DestroySession(XrSession) { return XR_SUCCESS; }
XrResult XRAPI_CALL BeginSession(XrSession, const XrSessionBeginInfo *)
{
    g_events.insert(g_events.end(), { XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED });
    return XR_SUCCESS;
}
XrResult XRAPI_CALL EndSession(XrSession) { return XR_SUCCESS; }
XrResult XRAPI_CALL PollEvent(XrInstance, XrEventDataBuffer *buffer)
{
    if (!g_events.empty())
    {
        auto *e = reinterpret_cast<XrEventDataSessionStateChanged *>(buffer);
        e->type = XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED;
        e->next = nullptr;
        e->state = g_events.front();
        g_events.erase(g_events.begin());
        return XR_SUCCESS;
    }
    std::lock_guard<std::mutex> guard(state().lock);
    if (state().passthroughEvent != 0)
    {
        auto *e = reinterpret_cast<XrEventDataPassthroughStateChangedFB *>(buffer);
        e->type = XR_TYPE_EVENT_DATA_PASSTHROUGH_STATE_CHANGED_FB;
        e->next = nullptr;
        e->flags = XrPassthroughStateChangedFlagsFB(state().passthroughEvent);
        state().passthroughEvent = 0;
        return XR_SUCCESS;
    }
    return XR_EVENT_UNAVAILABLE;
}
XrResult XRAPI_CALL CreateReferenceSpace(XrSession, const XrReferenceSpaceCreateInfo *info, XrSpace *out)
{
    *out = to<XrSpace>(new Space{ info->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_VIEW ? 1 : 0, 0 });
    return XR_SUCCESS;
}
XrResult XRAPI_CALL DestroySpace(XrSpace space) { delete from<Space>(space); return XR_SUCCESS; }

// ---- actions -------------------------------------------------------------

XrResult XRAPI_CALL StringToPath(XrInstance, const char *text, XrPath *out)
{
    for (size_t i = 0; i < g_paths.size(); ++i)
        if (g_paths[i] == text) { *out = i; return XR_SUCCESS; }
    g_paths.push_back(text);
    *out = g_paths.size() - 1;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL PathToString(XrInstance, XrPath path, uint32_t capacity, uint32_t *count, char *out)
{
    if (path >= g_paths.size()) return XR_ERROR_PATH_INVALID;
    *count = uint32_t(g_paths[path].size() + 1);
    if (capacity >= *count) std::strcpy(out, g_paths[path].c_str());
    return XR_SUCCESS;
}
int handOf(XrPath path) { return path < g_paths.size() && g_paths[path].find("right") != std::string::npos ? 1 : 0; }
XrResult XRAPI_CALL CreateActionSet(XrInstance, const XrActionSetCreateInfo *, XrActionSet *out) { *out = to<XrActionSet>(&g_paths); return XR_SUCCESS; }
XrResult XRAPI_CALL DestroyActionSet(XrActionSet) { return XR_SUCCESS; }
XrResult XRAPI_CALL CreateAction(XrActionSet, const XrActionCreateInfo *info, XrAction *out)
{
    *out = to<XrAction>(new Action{ info->actionName });
    return XR_SUCCESS;
}
XrResult XRAPI_CALL SuggestBindings(XrInstance, const XrInteractionProfileSuggestedBinding *) { return XR_SUCCESS; }
XrResult XRAPI_CALL AttachActionSets(XrSession, const XrSessionActionSetsAttachInfo *) { return XR_SUCCESS; }
XrResult XRAPI_CALL CreateActionSpace(XrSession, const XrActionSpaceCreateInfo *info, XrSpace *out)
{
    *out = to<XrSpace>(new Space{ from<Action>(info->action)->name.find("aim") == 0 ? 3 : 2, handOf(info->subactionPath) });
    return XR_SUCCESS;
}
XrResult XRAPI_CALL SyncActions(XrSession, const XrActionsSyncInfo *) { return XR_SUCCESS; }
XrResult XRAPI_CALL CurrentProfile(XrSession, XrPath path, XrInteractionProfileState *s)
{
    s->interactionProfile = XR_NULL_PATH;
    if (state().controllers[handOf(path)].active)
        StringToPath(XR_NULL_HANDLE, "/interaction_profiles/oculus/touch_controller", &s->interactionProfile);
    return XR_SUCCESS;
}
const FakeXrController &controllerOf(const XrActionStateGetInfo *info) { return state().controllers[handOf(info->subactionPath)]; }
bool isAction(const XrActionStateGetInfo *info, const char *name) { return from<Action>(info->action)->name.find(name) == 0; }
XrResult XRAPI_CALL StateFloat(XrSession, const XrActionStateGetInfo *info, XrActionStateFloat *s)
{
    std::lock_guard<std::mutex> guard(state().lock);
    const FakeXrController &c = controllerOf(info);
    s->isActive = c.active;
    s->currentState = !c.active ? 0.0f : (isAction(info, "trigger") ? c.trigger : c.squeeze);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL StateBool(XrSession, const XrActionStateGetInfo *info, XrActionStateBoolean *s)
{
    std::lock_guard<std::mutex> guard(state().lock);
    const FakeXrController &c = controllerOf(info);
    s->isActive = c.active;
    s->currentState = c.active && (isAction(info, "primary") ? c.primary : (isAction(info, "secondary") ? c.secondary : c.menu));
    return XR_SUCCESS;
}
XrResult XRAPI_CALL StateVector(XrSession, const XrActionStateGetInfo *info, XrActionStateVector2f *s)
{
    std::lock_guard<std::mutex> guard(state().lock);
    const FakeXrController &c = controllerOf(info);
    s->isActive = c.active;
    s->currentState = { c.active ? c.stick[0] : 0.0f, c.active ? c.stick[1] : 0.0f };
    return XR_SUCCESS;
}
XrResult XRAPI_CALL StatePose(XrSession, const XrActionStateGetInfo *info, XrActionStatePose *s)
{
    std::lock_guard<std::mutex> guard(state().lock);
    s->isActive = controllerOf(info).active;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL Haptic(XrSession, const XrHapticActionInfo *, const XrHapticBaseHeader *)
{
    std::lock_guard<std::mutex> guard(state().lock);
    ++state().haptics;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL LocateSpace(XrSpace space, XrSpace, XrTime, XrSpaceLocation *out)
{
    std::lock_guard<std::mutex> guard(state().lock);
    const Space *s = from<Space>(space);
    const XrSpaceLocationFlags all = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT |
            XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
    out->pose = pose(FakeXrPose());
    out->locationFlags = all;
    if (s->kind == 1)
        out->pose = pose(state().head);
    else if (s->kind > 1)
    {
        // like a real controller on the table: the last pose stays valid
        const FakeXrController &c = state().controllers[s->hand];
        out->pose = pose(s->kind == 2 ? c.grip : c.aim);
        out->locationFlags = c.active ? all : (XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
    }
    return XR_SUCCESS;
}

// ---- hands ---------------------------------------------------------------

XrResult XRAPI_CALL CreateHandTracker(XrSession, const XrHandTrackerCreateInfoEXT *info, XrHandTrackerEXT *out)
{
    *out = to<XrHandTrackerEXT>(new Space{ 4, info->hand == XR_HAND_RIGHT_EXT ? 1 : 0 });
    return XR_SUCCESS;
}
XrResult XRAPI_CALL DestroyHandTracker(XrHandTrackerEXT tracker) { delete from<Space>(tracker); return XR_SUCCESS; }
XrResult XRAPI_CALL LocateHand(XrHandTrackerEXT tracker, const XrHandJointsLocateInfoEXT *, XrHandJointLocationsEXT *out)
{
    std::lock_guard<std::mutex> guard(state().lock);
    const FakeXrHand &h = state().hands[from<Space>(tracker)->hand];
    out->isActive = h.active;
    for (uint32_t i = 0; h.active && i < out->jointCount; ++i)
    {
        out->jointLocations[i].locationFlags = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        out->jointLocations[i].pose.position = { h.joints[i][0], h.joints[i][1], h.joints[i][2] };
        out->jointLocations[i].pose.orientation = { 0, 0, 0, 1 };
        out->jointLocations[i].radius = h.joints[i][3];
    }
    return XR_SUCCESS;
}

// ---- passthrough ---------------------------------------------------------

XrResult XRAPI_CALL CreatePassthrough(XrSession, const XrPassthroughCreateInfoFB *info, XrPassthroughFB *out)
{
    if (g_passthroughExists) mistake("a second passthrough was created");
    g_passthroughExists = true;
    std::lock_guard<std::mutex> guard(state().lock);
    state().passthroughRunning = (info->flags & XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB) != 0;
    *out = to<XrPassthroughFB>(&g_passthroughExists);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL DestroyPassthrough(XrPassthroughFB)
{
    g_passthroughExists = false;
    std::lock_guard<std::mutex> guard(state().lock);
    state().passthroughRunning = false;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL StartPassthrough(XrPassthroughFB)
{
    std::unique_lock<std::mutex> guard(state().lock);
    const bool was = state().passthroughRunning;
    state().passthroughRunning = true;
    guard.unlock();
    if (was) mistake("passthrough was started although it runs");
    return XR_SUCCESS;
}
XrResult XRAPI_CALL PausePassthrough(XrPassthroughFB)
{
    std::unique_lock<std::mutex> guard(state().lock);
    const bool was = state().passthroughRunning;
    state().passthroughRunning = false;
    guard.unlock();
    if (!was) mistake("passthrough was paused although it does not run");
    return XR_SUCCESS;
}
XrResult XRAPI_CALL CreatePassthroughLayer(XrSession, const XrPassthroughLayerCreateInfoFB *, XrPassthroughLayerFB *out)
{
    *out = to<XrPassthroughLayerFB>(&g_passthroughExists);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL DestroyPassthroughLayer(XrPassthroughLayerFB) { return XR_SUCCESS; }

// ---- pictures ------------------------------------------------------------

XrResult XRAPI_CALL Formats(XrSession, uint32_t capacity, uint32_t *count, int64_t *out)
{
    *count = 1;
    if (capacity > 0) out[0] = VK_FORMAT_R8G8B8A8_SRGB;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL CreateSwapchain(XrSession, const XrSwapchainCreateInfo *info, XrSwapchain *out)
{
    Chain *c = new Chain;
    c->width = int(info->width);
    c->height = int(info->height);
    for (int i = 0; i < 3; ++i)
    {
        VkImageCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = VkFormat(info->format);
        ci.extent = { info->width, info->height, 1 };
        ci.mipLevels = ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        if (vkCreateImage(g_device, &ci, nullptr, &image) != VK_SUCCESS) return XR_ERROR_RUNTIME_FAILURE;
        VkMemoryRequirements r{};
        vkGetImageMemoryRequirements(g_device, image, &r);
        VkMemoryAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        ai.allocationSize = r.size;
        ai.memoryTypeIndex = memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(g_device, &ai, nullptr, &memory) != VK_SUCCESS) return XR_ERROR_RUNTIME_FAILURE;
        vkBindImageMemory(g_device, image, memory, 0);
        c->images.push_back(image);
        c->memory.push_back(memory);
    }
    *out = to<XrSwapchain>(c);
    return XR_SUCCESS;
}
XrResult XRAPI_CALL DestroySwapchain(XrSwapchain handle)
{
    Chain *c = from<Chain>(handle);
    vkDeviceWaitIdle(g_device);
    for (size_t i = 0; i < c->images.size(); ++i)
    {
        vkDestroyImage(g_device, c->images[i], nullptr);
        vkFreeMemory(g_device, c->memory[i], nullptr);
    }
    delete c;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL SwapchainImages(XrSwapchain handle, uint32_t capacity, uint32_t *count, XrSwapchainImageBaseHeader *out)
{
    Chain *c = from<Chain>(handle);
    *count = uint32_t(c->images.size());
    for (uint32_t i = 0; i < capacity && i < c->images.size(); ++i)
        reinterpret_cast<XrSwapchainImageVulkanKHR *>(out)[i].image = c->images[i];
    return XR_SUCCESS;
}
XrResult XRAPI_CALL Acquire(XrSwapchain handle, const XrSwapchainImageAcquireInfo *, uint32_t *index)
{
    Chain *c = from<Chain>(handle);
    if (c->acquired) mistake("an image was acquired twice");
    c->acquired = true;
    c->next = (c->next + 1) % uint32_t(c->images.size());
    *index = c->next;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL WaitImage(XrSwapchain, const XrSwapchainImageWaitInfo *)
{
    std::lock_guard<std::mutex> guard(state().lock);
    if (state().refuseFrames > 0) { --state().refuseFrames; return XR_ERROR_RUNTIME_FAILURE; }
    return XR_SUCCESS;
}
XrResult XRAPI_CALL Release(XrSwapchain handle, const XrSwapchainImageReleaseInfo *)
{
    Chain *c = from<Chain>(handle);
    if (!c->acquired) mistake("an image was released that was not acquired");
    c->acquired = false;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL WaitFrame(XrSession, const XrFrameWaitInfo *, XrFrameState *s)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    s->predictedDisplayTime = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count() + 11000000;
    s->predictedDisplayPeriod = 11000000;
    s->shouldRender = XR_TRUE;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL BeginFrame(XrSession, const XrFrameBeginInfo *)
{
    if (g_frameBegun) mistake("a frame was begun before the last one ended");
    g_frameBegun = true;
    return XR_SUCCESS;
}
XrResult XRAPI_CALL LocateViews(XrSession, const XrViewLocateInfo *, XrViewState *vs, uint32_t capacity, uint32_t *count, XrView *out)
{
    std::lock_guard<std::mutex> guard(state().lock);
    *count = 2;
    vs->viewStateFlags = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    for (uint32_t i = 0; i < capacity && i < 2; ++i)
    {
        out[i].pose = pose(state().head);
        const XrVector3f side = turned(state().head.rot, { i == 0 ? -0.032f : 0.032f, 0, 0 });
        out[i].pose.position.x += side.x;
        out[i].pose.position.y += side.y;
        out[i].pose.position.z += side.z;
        // a bit more to the outside, as in a real headset
        out[i].fov = { i == 0 ? -0.88f : -0.74f, i == 0 ? 0.74f : 0.88f, 0.80f, -0.86f };
    }
    return XR_SUCCESS;
}

float linear(uint8_t v) { const float f = v / 255.0f; return f <= 0.04045f ? f / 12.92f : std::pow((f + 0.055f) / 1.055f, 2.4f); }
uint8_t encoded(float f)
{
    f = std::min(1.0f, std::max(0.0f, f));
    return uint8_t((f <= 0.0031308f ? f * 12.92f : 1.055f * std::pow(f, 1 / 2.4f) - 0.055f) * 255.0f + 0.5f);
}

/** What the lens shows: the picture of the host over the real room, a wall of warm and cold squares. */
void look(int eye, const Chain &chain, bool alpha, bool room)
{
    const VkDeviceSize size = VkDeviceSize(chain.width) * chain.height * 4;
    VkBufferCreateInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buffer = VK_NULL_HANDLE;
    vkCreateBuffer(g_device, &bi, nullptr, &buffer);
    VkMemoryRequirements r{};
    vkGetBufferMemoryRequirements(g_device, buffer, &r);
    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = r.size;
    ai.memoryTypeIndex = memoryType(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory memory = VK_NULL_HANDLE;
    vkAllocateMemory(g_device, &ai, nullptr, &memory);
    vkBindBufferMemory(g_device, buffer, memory, 0);
    VkCommandPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pi.queueFamilyIndex = g_family;
    VkCommandPool pool = VK_NULL_HANDLE;
    vkCreateCommandPool(g_device, &pi, nullptr, &pool);
    VkCommandBufferAllocateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ci.commandPool = pool;
    ci.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(g_device, &ci, &cmd);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer(cmd, &begin);
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = chain.images[chain.next];
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy copy{};
    copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    copy.imageExtent = { uint32_t(chain.width), uint32_t(chain.height), 1 };
    vkCmdCopyImageToBuffer(cmd, b.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer, 1, &copy);
    std::swap(b.oldLayout, b.newLayout);
    std::swap(b.srcAccessMask, b.dstAccessMask);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    vkEndCommandBuffer(cmd);
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit(g_queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(g_queue);
    void *mapped = nullptr;
    vkMapMemory(g_device, memory, 0, size, 0, &mapped);
    const uint8_t *in = static_cast<const uint8_t *>(mapped);
    std::vector<uint8_t> &out = state().eyes[eye];
    out.resize(size_t(size));
    for (int y = 0; y < chain.height; ++y)
        for (int x = 0; x < chain.width; ++x)
        {
            const uint8_t *p = in + (size_t(y) * chain.width + x) * 4;
            uint8_t *q = out.data() + (size_t(y) * chain.width + x) * 4;
            const float through = alpha && room ? 1.0f - p[3] / 255.0f : 0.0f;
            const bool warm = ((x / 60) + (y / 60)) & 1;
            const float wall[3] = { warm ? 0.42f : 0.22f, 0.30f, warm ? 0.18f : 0.40f };
            for (int i = 0; i < 3; ++i)
                q[i] = encoded(linear(p[i]) + wall[i] * through);
            q[3] = 255;
        }
    vkUnmapMemory(g_device, memory);
    vkDestroyCommandPool(g_device, pool, nullptr);
    vkDestroyBuffer(g_device, buffer, nullptr);
    vkFreeMemory(g_device, memory, nullptr);
}

XrResult XRAPI_CALL EndFrame(XrSession, const XrFrameEndInfo *info)
{
    if (info == nullptr)
    {
        mistake("a frame was ended without its data");
        return XR_ERROR_VALIDATION_FAILURE;
    }
    if (!g_frameBegun) mistake("a frame was ended that was not begun");
    g_frameBegun = false;
    if (info->environmentBlendMode == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND && !state().alphaBlend)
        mistake("a blend mode was used that the headset does not have");
    std::lock_guard<std::mutex> guard(state().lock);
    FakeXrState &s = state();
    s.blendMode = info->environmentBlendMode;
    s.passthroughLayers = 0;
    s.sceneUsesAlpha = false;
    const XrCompositionLayerProjection *scene = nullptr;
    for (uint32_t i = 0; i < info->layerCount; ++i)
    {
        if (info->layers[i]->type == XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB)
        {
            ++s.passthroughLayers;
            if (info->layers[i]->space != XR_NULL_HANDLE) s.mistakes.push_back("the passthrough layer has a space");
            if (!s.passthroughRunning) s.mistakes.push_back("a passthrough layer was sent while passthrough does not run");
            if (scene != nullptr) s.mistakes.push_back("the passthrough layer covers the scene");
        }
        else if (info->layers[i]->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION)
            scene = reinterpret_cast<const XrCompositionLayerProjection *>(info->layers[i]);
    }
    if (scene != nullptr)
    {
        s.sceneUsesAlpha = (scene->layerFlags & XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT) != 0;
        if (s.capture)
        {
            const bool room = s.passthroughLayers > 0 || info->environmentBlendMode == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND;
            for (uint32_t eye = 0; eye < 2 && eye < scene->viewCount; ++eye)
                look(int(eye), *from<Chain>(scene->views[eye].subImage.swapchain), s.sceneUsesAlpha, room);
            s.capture = false;
        }
        ++s.frames;
    }
    return XR_SUCCESS;
}

XrResult XRAPI_CALL GetProc(XrInstance, const char *name, PFN_xrVoidFunction *out)
{
#define F(xr, own) { xr, reinterpret_cast<PFN_xrVoidFunction>(own) }
    static const std::map<std::string, PFN_xrVoidFunction> functions = {
        F("xrGetInstanceProcAddr", GetProc), F("xrEnumerateInstanceExtensionProperties", EnumerateExtensions),
        F("xrCreateInstance", CreateInstance), F("xrDestroyInstance", DestroyInstance),
        F("xrGetInstanceProperties", GetInstanceProperties), F("xrPollEvent", PollEvent), F("xrGetSystem", GetSystem),
        F("xrGetSystemProperties", GetSystemProperties), F("xrEnumerateEnvironmentBlendModes", EnumerateBlendModes),
        F("xrEnumerateViewConfigurationViews", EnumerateViews), F("xrCreateSession", CreateSession),
        F("xrDestroySession", DestroySession), F("xrBeginSession", BeginSession), F("xrEndSession", EndSession),
        F("xrCreateReferenceSpace", CreateReferenceSpace), F("xrDestroySpace", DestroySpace), F("xrLocateSpace", LocateSpace),
        F("xrStringToPath", StringToPath), F("xrPathToString", PathToString), F("xrCreateActionSet", CreateActionSet),
        F("xrDestroyActionSet", DestroyActionSet), F("xrCreateAction", CreateAction),
        F("xrSuggestInteractionProfileBindings", SuggestBindings), F("xrAttachSessionActionSets", AttachActionSets),
        F("xrCreateActionSpace", CreateActionSpace), F("xrSyncActions", SyncActions),
        F("xrGetCurrentInteractionProfile", CurrentProfile), F("xrGetActionStateFloat", StateFloat),
        F("xrGetActionStateBoolean", StateBool), F("xrGetActionStateVector2f", StateVector),
        F("xrGetActionStatePose", StatePose), F("xrApplyHapticFeedback", Haptic),
        F("xrEnumerateSwapchainFormats", Formats), F("xrCreateSwapchain", CreateSwapchain),
        F("xrDestroySwapchain", DestroySwapchain), F("xrEnumerateSwapchainImages", SwapchainImages),
        F("xrAcquireSwapchainImage", Acquire), F("xrWaitSwapchainImage", WaitImage), F("xrReleaseSwapchainImage", Release),
        F("xrWaitFrame", WaitFrame), F("xrBeginFrame", BeginFrame), F("xrEndFrame", EndFrame), F("xrLocateViews", LocateViews),
        F("xrGetVulkanGraphicsRequirements2KHR", VulkanRequirements), F("xrCreateVulkanInstanceKHR", CreateVulkanInstance),
        F("xrGetVulkanGraphicsDevice2KHR", VulkanDevice), F("xrCreateVulkanDeviceKHR", CreateVulkanDevice),
        F("xrCreateHandTrackerEXT", CreateHandTracker), F("xrDestroyHandTrackerEXT", DestroyHandTracker),
        F("xrLocateHandJointsEXT", LocateHand), F("xrCreatePassthroughFB", CreatePassthrough),
        F("xrDestroyPassthroughFB", DestroyPassthrough), F("xrPassthroughStartFB", StartPassthrough),
        F("xrPassthroughPauseFB", PausePassthrough), F("xrCreatePassthroughLayerFB", CreatePassthroughLayer),
        F("xrDestroyPassthroughLayerFB", DestroyPassthroughLayer)
    };
#undef F
    const auto it = functions.find(name);
    *out = it != functions.end() ? it->second : nullptr;
    return *out != nullptr ? XR_SUCCESS : XR_ERROR_FUNCTION_UNSUPPORTED;
}

} // namespace

FAKEXR_EXPORT FakeXrState *fakeXrState() { return &state(); }

FAKEXR_EXPORT XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(const XrNegotiateLoaderInfo *, XrNegotiateRuntimeRequest *request)
{
    request->runtimeInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    request->runtimeApiVersion = XR_CURRENT_API_VERSION;
    request->getInstanceProcAddr = GetProc;
    return XR_SUCCESS;
}
