// OpenXR headset output (issue #132). See psp_xr.h and docs/VR.md. The loader is opened at run time, like Vulkan's.
#include "psp_xr.h"
#include "psp_ge_draw.h"
#include "psp_settings.h"
#include "psp_vr.h"
#include <SDL.h>
#ifdef __ANDROID__
#include <jni.h>
#include <unistd.h>
#define XR_USE_PLATFORM_ANDROID
#endif
#define XR_USE_GRAPHICS_API_VULKAN
#define XR_NO_PROTOTYPES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#define XR_FUNCS(X) \
    X(xrDestroyInstance) X(xrGetInstanceProperties) X(xrGetSystem) X(xrGetSystemProperties) X(xrEnumerateViewConfigurationViews) \
    X(xrCreateSession) X(xrBeginSession) X(xrEndSession) X(xrPollEvent) X(xrCreateReferenceSpace) X(xrEnumerateSwapchainFormats) \
    X(xrCreateSwapchain) X(xrDestroySwapchain) X(xrEnumerateSwapchainImages) X(xrAcquireSwapchainImage) X(xrWaitSwapchainImage) X(xrReleaseSwapchainImage) \
    X(xrWaitFrame) X(xrBeginFrame) X(xrEndFrame) X(xrLocateViews) X(xrStringToPath) X(xrCreateActionSet) X(xrCreateAction) \
    X(xrSuggestInteractionProfileBindings) X(xrAttachSessionActionSets) X(xrSyncActions) X(xrGetActionStateBoolean) \
    X(xrGetActionStateFloat) X(xrGetActionStateVector2f) X(xrGetVulkanGraphicsRequirements2KHR) X(xrCreateVulkanInstanceKHR) \
    X(xrGetVulkanGraphicsDevice2KHR) X(xrCreateVulkanDeviceKHR)

namespace psp_xr {
namespace {
using clk = std::chrono::steady_clock;
PFN_xrGetInstanceProcAddr xrGetInstanceProcAddr = nullptr;
PFN_xrCreateInstance xrCreateInstance = nullptr;
PFN_xrEnumerateInstanceExtensionProperties xrEnumerateInstanceExtensionProperties = nullptr;
#define X(n) PFN_##n n = nullptr;
XR_FUNCS(X)
#undef X

XrInstance g_inst = XR_NULL_HANDLE;
XrSystemId g_sys = XR_NULL_SYSTEM_ID;
XrSession g_ses = XR_NULL_HANDLE;
XrSpace g_local = XR_NULL_HANDLE;
struct Chain { XrSwapchain h = XR_NULL_HANDLE; std::vector<XrSwapchainImageVulkan2KHR> imgs; int w = 0, h_px = 0; bool filled = false; };
Chain g_chain[2];                           // SCENE, PANEL
bool g_running = false, g_begun = false;
XrFrameState g_fs{XR_TYPE_FRAME_STATE};

double g_ms_image = 0, g_ms_end = 0, g_ms_pad = 0;   // for the [XR] line: waiting for an image, handing the frame over, controllers
struct Timed { double& t; clk::time_point a = clk::now(); ~Timed() { t += std::chrono::duration<double, std::milli>(clk::now() - a).count(); } };

bool ok(XrResult r, const char* what) {
    if (XR_FAILED(r)) std::fprintf(stderr, "[XR] %s failed (%d)\n", what, int(r));
    return XR_SUCCEEDED(r);
}

// ---- Controllers: the Touch controllers act as a virtual gamepad, so remapping, prompts and the settings menu work as usual ----
enum { A_A, A_B, A_X, A_Y, A_MENU, A_LCLICK, A_RCLICK, A_LTRIG, A_RTRIG, A_LGRIP, A_RGRIP, A_LSTICK, A_RSTICK, A_N };
XrActionSet g_set = XR_NULL_HANDLE;
XrAction g_act[A_N] = {};
SDL_Joystick* g_pad = nullptr;

bool make_actions() {
    static const struct { const char* name; XrActionType type; const char* touch; const char* simple; } defs[A_N] = {
        {"cross", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/a/click", "/user/hand/right/input/select/click"},
        {"circle", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/b/click", nullptr},
        {"square", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/x/click", nullptr},
        {"triangle", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/y/click", nullptr},
        {"start", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/menu/click", "/user/hand/left/input/menu/click"},
        {"select", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/left/input/thumbstick/click", nullptr},
        {"switch_view", XR_ACTION_TYPE_BOOLEAN_INPUT, "/user/hand/right/input/thumbstick/click", "/user/hand/right/input/menu/click"},
        {"l_button", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/left/input/trigger/value", nullptr},
        {"r_button", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/right/input/trigger/value", nullptr},
        {"left_grip", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/left/input/squeeze/value", nullptr},
        {"right_grip", XR_ACTION_TYPE_FLOAT_INPUT, "/user/hand/right/input/squeeze/value", nullptr},
        {"left_stick", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/left/input/thumbstick", nullptr},
        {"right_stick", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/right/input/thumbstick", nullptr},
    };
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(si.actionSetName, "game"); std::strcpy(si.localizedActionSetName, "Game");
    if (!ok(xrCreateActionSet(g_inst, &si, &g_set), "xrCreateActionSet")) return false;
    std::vector<XrActionSuggestedBinding> touch, simple;
    for (int i = 0; i < A_N; i++) {
        XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO};
        ai.actionType = defs[i].type; std::strcpy(ai.actionName, defs[i].name); std::strcpy(ai.localizedActionName, defs[i].name);
        if (!ok(xrCreateAction(g_set, &ai, &g_act[i]), defs[i].name)) return false;
        XrPath p;
        if (XR_SUCCEEDED(xrStringToPath(g_inst, defs[i].touch, &p))) touch.push_back({g_act[i], p});
        if (defs[i].simple && XR_SUCCEEDED(xrStringToPath(g_inst, defs[i].simple, &p))) simple.push_back({g_act[i], p});
    }
    auto suggest = [&](const char* profile, const std::vector<XrActionSuggestedBinding>& b) {
        XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        if (XR_FAILED(xrStringToPath(g_inst, profile, &s.interactionProfile))) return;
        s.suggestedBindings = b.data(); s.countSuggestedBindings = uint32_t(b.size());
        ok(xrSuggestInteractionProfileBindings(g_inst, &s), profile);
    };
    suggest("/interaction_profiles/oculus/touch_controller", touch);
    suggest("/interaction_profiles/khr/simple_controller", simple);
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    at.countActionSets = 1; at.actionSets = &g_set;
    return ok(xrAttachSessionActionSets(g_ses, &at), "xrAttachSessionActionSets");
}

bool act_bool(int a) {
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = g_act[a];
    XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN};
    return XR_SUCCEEDED(xrGetActionStateBoolean(g_ses, &gi, &s)) && s.isActive && s.currentState;
}
bool act_pressed(int a) {
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = g_act[a];
    XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT};
    return XR_SUCCEEDED(xrGetActionStateFloat(g_ses, &gi, &s)) && s.isActive && s.currentState > 0.5f;
}
XrVector2f act_stick(int a) {
    XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = g_act[a];
    XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F};
    return XR_SUCCEEDED(xrGetActionStateVector2f(g_ses, &gi, &s)) && s.isActive ? s.currentState : XrVector2f{0, 0};
}

void switch_view() {
    psp_vr::toggle_view();
    const bool arena = psp_vr::mode() == psp_vr::Mode::Arena;
    std::fprintf(stderr, "[XR] view: %s\n", arena ? "arena" : "game camera");
    ge_draw_toast(arena ? "View 2: arena in front of you" : "View 1: game camera", 2500, 40);
}

void read_controllers() {
    XrActiveActionSet as{g_set, XR_NULL_PATH};
    XrActionsSyncInfo sy{XR_TYPE_ACTIONS_SYNC_INFO}; sy.countActiveActionSets = 1; sy.activeActionSets = &as;
    const XrResult r = xrSyncActions(g_ses, &sy);
    if (XR_FAILED(r)) return;   // (not focused: every action reads as released)
    if (!g_pad) {
        const int idx = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, 6, 15, 0);
        g_pad = idx >= 0 ? SDL_JoystickOpen(idx) : nullptr;
        if (!g_pad) {
            static bool told = false;
            if (!told) { told = true; std::fprintf(stderr, "[XR] no virtual gamepad: %s\n", SDL_GetError()); }
            return;
        }
    }
    static bool view_was = false;
    const bool view = act_bool(A_RCLICK);
    if (view && !view_was) switch_view();
    view_was = view;
    {   // PSPRECOMP_XR_TEST_SWITCH=<seconds>: switches the view on its own, for a simulated headset without controllers
        static const int every = std::getenv("PSPRECOMP_XR_TEST_SWITCH") ? std::atoi(std::getenv("PSPRECOMP_XR_TEST_SWITCH")) : 0;
        static auto t = std::chrono::steady_clock::now();
        if (every > 0 && std::chrono::steady_clock::now() - t > std::chrono::seconds(every)) { t = std::chrono::steady_clock::now(); switch_view(); }
    }

    XrVector2f l = act_stick(A_LSTICK), rs = act_stick(A_RSTICK);
    const bool lg = act_pressed(A_LGRIP), rg = act_pressed(A_RGRIP), fight = psp_vr::scene_drawn() && !psp_vr::menu_open() && !psp_settings_menu_open();
    uint32_t b = 0;
    auto set = [&](SDL_GameControllerButton k, bool on) { if (on) b |= 1u << k; };
    if (lg || !fight) {   // menus, and in a fight with the left grip held: the left stick is the D-pad
        if (std::fabs(l.x) > std::fabs(l.y)) { set(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, l.x > 0.5f); set(SDL_CONTROLLER_BUTTON_DPAD_LEFT, l.x < -0.5f); }
        else { set(SDL_CONTROLLER_BUTTON_DPAD_UP, l.y > 0.5f); set(SDL_CONTROLLER_BUTTON_DPAD_DOWN, l.y < -0.5f); }
        l = {0, 0};
    }
    // In a fight both sticks move the fighter; with the right grip held the right stick is the camera: the game's own in
    // view 1, in view 2 it moves the viewer, in steps (a smooth turn makes people sick).
    if (fight && !rg) { if (std::hypot(rs.x, rs.y) > std::hypot(l.x, l.y) && !lg) l = rs; rs = {0, 0}; }
    if (fight && psp_vr::mode() == psp_vr::Mode::Arena) {
        static bool stepped = false;
        const float ax = std::fabs(rs.x), ay = std::fabs(rs.y);
        if (std::max(ax, ay) < 0.4f) stepped = false;
        else if (!stepped && std::max(ax, ay) > 0.7f) { stepped = true; if (ax > ay) psp_vr::orbit(rs.x > 0 ? -30.f : 30.f, 1.f); else psp_vr::orbit(0.f, rs.y > 0 ? 0.8f : 1.25f); }
        rs = {0, 0};
        psp_vr::turn_stick(&l.x, &l.y);
    }
    set(SDL_CONTROLLER_BUTTON_A, act_bool(A_A)); set(SDL_CONTROLLER_BUTTON_B, act_bool(A_B));
    set(SDL_CONTROLLER_BUTTON_X, act_bool(A_X)); set(SDL_CONTROLLER_BUTTON_Y, act_bool(A_Y));
    set(SDL_CONTROLLER_BUTTON_START, act_bool(A_MENU)); set(SDL_CONTROLLER_BUTTON_BACK, act_bool(A_LCLICK));
    set(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, act_pressed(A_LTRIG)); set(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, act_pressed(A_RTRIG));
    set(SDL_CONTROLLER_BUTTON_GUIDE, lg && rg);   // our settings menu
    for (int i = 0; i < 15; i++) SDL_JoystickSetVirtualButton(g_pad, i, (b >> i) & 1);
    auto axis = [](float v) { return Sint16(std::clamp(v, -1.f, 1.f) * 32767.f); };
    SDL_JoystickSetVirtualAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTX, axis(l.x)); SDL_JoystickSetVirtualAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTY, axis(-l.y));
    SDL_JoystickSetVirtualAxis(g_pad, SDL_CONTROLLER_AXIS_RIGHTX, axis(rs.x)); SDL_JoystickSetVirtualAxis(g_pad, SDL_CONTROLLER_AXIS_RIGHTY, axis(-rs.y));
    SDL_JoystickSetVirtualAxis(g_pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768); SDL_JoystickSetVirtualAxis(g_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
}

void poll_events() {
    for (;;) {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        if (xrPollEvent(g_inst, &ev) != XR_SUCCESS) return;
        if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) { SDL_Event q{}; q.type = SDL_QUIT; SDL_PushEvent(&q); }
        if (ev.type != XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
        const XrSessionState st = reinterpret_cast<const XrEventDataSessionStateChanged&>(ev).state;
        std::fprintf(stderr, "[XR] session state %d\n", int(st));
        if (st == XR_SESSION_STATE_READY) {
            XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            g_running = ok(xrBeginSession(g_ses, &bi), "xrBeginSession");
        } else if (st == XR_SESSION_STATE_STOPPING) {
            g_running = false;
            ok(xrEndSession(g_ses), "xrEndSession");
        } else if (st == XR_SESSION_STATE_EXITING || st == XR_SESSION_STATE_LOSS_PENDING) {
            g_running = false;
            SDL_Event q{}; q.type = SDL_QUIT; SDL_PushEvent(&q);
        }
    }
}

template <class F> bool load(const char* name, F& f, XrInstance inst) {
    PFN_xrVoidFunction p = nullptr;
    if (XR_FAILED(xrGetInstanceProcAddr(inst, name, &p)) || !p) return false;
    f = reinterpret_cast<F>(p);
    return true;
}
}  // namespace

bool active() { return g_ses != XR_NULL_HANDLE; }
void panel_size(int* w, int* h) { *w = 1440; *h = 816; }   // 3x: about what the panel covers on a Quest 3

bool start(std::string* err) {
    auto fail = [&](const std::string& m) { *err = m; if (g_inst) { xrDestroyInstance(g_inst); g_inst = XR_NULL_HANDLE; } return false; };
    void* lib = nullptr;
    for (const char* n : {static_cast<const char*>(std::getenv("PSPRECOMP_XR_LOADER")), "libopenxr_loader.so", "libopenxr_loader.so.1", "openxr_loader.dll"})
        if (n && !lib) lib = SDL_LoadObject(n);
    if (!lib || !(xrGetInstanceProcAddr = reinterpret_cast<PFN_xrGetInstanceProcAddr>(SDL_LoadFunction(lib, "xrGetInstanceProcAddr")))) return fail("the OpenXR loader was not found");
    std::vector<const char*> ext{XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
#ifdef __ANDROID__
    JNIEnv* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    JavaVM* vm = nullptr; env->GetJavaVM(&vm);
    static jobject activity = env->NewGlobalRef(static_cast<jobject>(SDL_AndroidGetActivity()));
    PFN_xrInitializeLoaderKHR init = nullptr;
    if (!load("xrInitializeLoaderKHR", init, XR_NULL_HANDLE)) return fail("the OpenXR loader has no xrInitializeLoaderKHR");
    XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR}; li.applicationVM = vm; li.applicationContext = activity;
    if (XR_FAILED(init(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR*>(&li)))) return fail("xrInitializeLoaderKHR failed");
    XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR}; ai.applicationVM = vm; ai.applicationActivity = activity;
    ci.next = &ai; ext.push_back(XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME);
#endif
    if (!load("xrCreateInstance", xrCreateInstance, XR_NULL_HANDLE) || !load("xrEnumerateInstanceExtensionProperties", xrEnumerateInstanceExtensionProperties, XR_NULL_HANDLE))
        return fail("the OpenXR loader is incomplete");
    uint32_t n = 0;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr))) return fail("no OpenXR runtime (no headset software) on this device");
    std::vector<XrExtensionProperties> have(n, {XR_TYPE_EXTENSION_PROPERTIES});
    xrEnumerateInstanceExtensionProperties(nullptr, n, &n, have.data());
    auto want = [&](const char* name) {
        for (const auto& e : have) if (!std::strcmp(e.extensionName, name)) { ext.push_back(name); return true; }
        return false;
    };
    const bool perf = want(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
#ifdef __ANDROID__
    want(XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME);
#endif
    std::strcpy(ci.applicationInfo.applicationName, "Dissidia 012 VR");
    std::strcpy(ci.applicationInfo.engineName, "psprecomp");
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ci.enabledExtensionCount = uint32_t(ext.size()); ci.enabledExtensionNames = ext.data();
    XrResult r = xrCreateInstance(&ci, &g_inst);
    if (XR_FAILED(r)) return fail("xrCreateInstance failed (" + std::to_string(int(r)) + ")");
#define X(f) if (!load(#f, f, g_inst)) return fail("OpenXR runtime without " #f);
    XR_FUNCS(X)
#undef X
    XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO}; si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    r = xrGetSystem(g_inst, &si, &g_sys);
    if (XR_FAILED(r)) return fail("no headset connected (" + std::to_string(int(r)) + ")");
    XrViewConfigurationView v[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    r = xrEnumerateViewConfigurationViews(g_inst, g_sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, v);
    if (XR_FAILED(r)) return fail("no stereo views (" + std::to_string(int(r)) + ")");
    XrGraphicsRequirementsVulkan2KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR};
    if (XR_FAILED(xrGetVulkanGraphicsRequirements2KHR(g_inst, g_sys, &req))) return fail("xrGetVulkanGraphicsRequirements2KHR failed");
    XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES}; xrGetInstanceProperties(g_inst, &ip);
    XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES}; xrGetSystemProperties(g_inst, g_sys, &sp);
    std::fprintf(stderr, "[XR] runtime %s, headset %s, wants %ux%u per eye%s\n", ip.runtimeName, sp.systemName, v[0].recommendedImageRectWidth, v[0].recommendedImageRectHeight, perf ? ", performance levels" : "");
    return true;
}

VkResult create_instance(const VkInstanceCreateInfo* info, VkInstance* out) {
    XrVulkanInstanceCreateInfoKHR ci{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};
    ci.systemId = g_sys; ci.pfnGetInstanceProcAddr = vkGetInstanceProcAddr; ci.vulkanCreateInfo = info;
    VkResult vr = VK_ERROR_INITIALIZATION_FAILED;
    return ok(xrCreateVulkanInstanceKHR(g_inst, &ci, out, &vr), "xrCreateVulkanInstanceKHR") ? vr : (vr ? vr : VK_ERROR_INITIALIZATION_FAILED);
}
VkPhysicalDevice physical_device(VkInstance inst) {
    XrVulkanGraphicsDeviceGetInfoKHR gi{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR}; gi.systemId = g_sys; gi.vulkanInstance = inst;
    VkPhysicalDevice d = VK_NULL_HANDLE;
    ok(xrGetVulkanGraphicsDevice2KHR(g_inst, &gi, &d), "xrGetVulkanGraphicsDevice2KHR");
    return d;
}
VkResult create_device(VkPhysicalDevice phys, const VkDeviceCreateInfo* info, VkDevice* out) {
    XrVulkanDeviceCreateInfoKHR ci{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};
    ci.systemId = g_sys; ci.pfnGetInstanceProcAddr = vkGetInstanceProcAddr; ci.vulkanPhysicalDevice = phys; ci.vulkanCreateInfo = info;
    VkResult vr = VK_ERROR_INITIALIZATION_FAILED;
    return ok(xrCreateVulkanDeviceKHR(g_inst, &ci, out, &vr), "xrCreateVulkanDeviceKHR") ? vr : (vr ? vr : VK_ERROR_INITIALIZATION_FAILED);
}

bool create_session(VkInstance inst, VkPhysicalDevice phys, VkDevice dev, uint32_t qf, std::string* err) {
    XrGraphicsBindingVulkan2KHR gb{XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR};
    gb.instance = inst; gb.physicalDevice = phys; gb.device = dev; gb.queueFamilyIndex = qf; gb.queueIndex = 0;
    XrSessionCreateInfo ci{XR_TYPE_SESSION_CREATE_INFO}; ci.next = &gb; ci.systemId = g_sys;
    if (!ok(xrCreateSession(g_inst, &ci, &g_ses), "xrCreateSession")) { g_ses = XR_NULL_HANDLE; *err = "xrCreateSession failed"; return false; }
    XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; ri.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; ri.poseInReferenceSpace.orientation.w = 1.f;
    // The picture holds sRGB-encoded values, so the image is an sRGB one filled by a raw copy (vkgl_core.cpp).
    uint32_t n = 0; xrEnumerateSwapchainFormats(g_ses, 0, &n, nullptr);
    std::vector<int64_t> f(n); xrEnumerateSwapchainFormats(g_ses, n, &n, f.data());
    const bool has_fmt = std::find(f.begin(), f.end(), int64_t(VK_FORMAT_R8G8B8A8_SRGB)) != f.end();
    if (!has_fmt || !ok(xrCreateReferenceSpace(g_ses, &ri, &g_local), "xrCreateReferenceSpace") || !make_actions()) {
        *err = has_fmt ? "could not set up the headset session" : "the headset has no RGBA8 sRGB images"; return false;
    }
    PFN_xrPerfSettingsSetPerformanceLevelEXT level = nullptr;
    if (load("xrPerfSettingsSetPerformanceLevelEXT", level, g_inst)) {
        const char* b = std::getenv("PSPRECOMP_XR_BOOST");
        const XrPerfSettingsLevelEXT l = b && b[0] == '1' ? XR_PERF_SETTINGS_LEVEL_BOOST_EXT : XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT;
        ok(level(g_ses, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, l), "CPU level");
        ok(level(g_ses, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, l), "GPU level");
    }
#ifdef __ANDROID__
    PFN_xrSetAndroidApplicationThreadKHR set_thread = nullptr;   // this is the render thread: a fast core and a high priority
    if (load("xrSetAndroidApplicationThreadKHR", set_thread, g_inst)) ok(set_thread(g_ses, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, uint32_t(gettid())), "xrSetAndroidApplicationThreadKHR");
#endif
    const char* v = std::getenv("PSPRECOMP_XR_VIEW");
    psp_vr::start_headset(v && v[0] == '2' ? psp_vr::Mode::Arena : psp_vr::Mode::GameCamera);
    return true;
}

bool size_changes(Layer l, int w, int h) { return g_chain[l].h && (g_chain[l].w != w || g_chain[l].h_px != h); }

VkImage acquire(Layer l, int w, int h) {
    if (!g_begun || !g_fs.shouldRender) return VK_NULL_HANDLE;
    Chain& c = g_chain[l];
    if (size_changes(l, w, h)) { xrDestroySwapchain(c.h); c = Chain{}; }
    if (!c.h) {
        XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
        sc.format = VK_FORMAT_R8G8B8A8_SRGB; sc.sampleCount = 1; sc.width = uint32_t(w); sc.height = uint32_t(h); sc.faceCount = sc.arraySize = sc.mipCount = 1;
        if (!ok(xrCreateSwapchain(g_ses, &sc, &c.h), "xrCreateSwapchain")) { c = Chain{}; return VK_NULL_HANDLE; }
        c.w = w; c.h_px = h;
        uint32_t n = 0; xrEnumerateSwapchainImages(c.h, 0, &n, nullptr);
        c.imgs.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});
        xrEnumerateSwapchainImages(c.h, n, &n, reinterpret_cast<XrSwapchainImageBaseHeader*>(c.imgs.data()));
        std::fprintf(stderr, "[XR] %s pictures %dx%d\n", l == SCENE ? "scene" : "panel", w, h);
    }
    Timed tm{g_ms_image};
    uint32_t i = 0;
    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (!ok(xrAcquireSwapchainImage(c.h, &ai, &i), "xrAcquireSwapchainImage")) return VK_NULL_HANDLE;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = XR_INFINITE_DURATION;
    if (!ok(xrWaitSwapchainImage(c.h, &wi), "xrWaitSwapchainImage")) return VK_NULL_HANDLE;
    c.filled = true;
    return c.imgs[i].image;
}

void end_frame() {
    if (!g_begun) return;
    g_begun = false;
    const psp_vr::Eyes& s = psp_vr::eyes_shown();
    Chain &sc = g_chain[SCENE], &pc = g_chain[PANEL];
    XrCompositionLayerProjectionView pv[2];
    for (int e = 0; e < 2; e++) {
        pv[e] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        const psp_vr::Eye& y = s.eye[e];
        pv[e].pose = {{y.quat[0], y.quat[1], y.quat[2], y.quat[3]}, {y.pos[0], y.pos[1], y.pos[2]}};
        pv[e].fov = {y.fov[0], y.fov[1], y.fov[2], y.fov[3]};
        pv[e].subImage.swapchain = sc.h;
        pv[e].subImage.imageRect = {{e * sc.w / 2, 0}, {sc.w / 2, sc.h_px}};
    }
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION}; layer.space = g_local; layer.viewCount = 2; layer.views = pv;
    // The panel stands in the room, so it does not follow the head; over a fight it is see-through (premultiplied alpha).
    XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD}; quad.space = g_local; quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    if (sc.filled) quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad.subImage.swapchain = pc.h; quad.subImage.imageRect = {{0, 0}, {pc.w, pc.h_px}};
    quad.pose.orientation.w = 1.f; quad.pose.position.z = -psp_vr::config().panel_dist;
    psp_vr::panel_metres(&quad.size.width, &quad.size.height);
    const XrCompositionLayerBaseHeader* layers[4]; uint32_t n = 0;
    // A running fight: the panel's picture is cut in three that float around the player: the fighters' bars low in front,
    // left and right, turned towards the player, and the rest (command list, attack names) above.
    XrCompositionLayerQuad part[3] = {quad, quad, quad};
    const bool split = sc.filled && pc.filled && psp_vr::hud_split();
    if (split) {
        static const struct { int x0, y0, x1, y1; float yaw, pitch, dist, width; } cut[3] = {   // PSP pixels; degrees; metres
            {0, 0, 480, 180, 0.f, 4.f, 2.5f, 2.3f}, {0, 180, 240, 272, 17.f, -27.f, 1.5f, 0.7f}, {240, 180, 480, 272, -17.f, -27.f, 1.5f, 0.7f}};
        for (int i = 0; i < 3; i++) {
            const auto& c = cut[i];
            part[i].subImage.imageRect = {{c.x0 * pc.w / 480, c.y0 * pc.h_px / 272}, {(c.x1 - c.x0) * pc.w / 480, (c.y1 - c.y0) * pc.h_px / 272}};
            part[i].size = {c.width, c.width * (c.y1 - c.y0) / (c.x1 - c.x0)};
            float p[3], q[4]; psp_vr::hud_place(c.yaw, c.pitch, c.dist, p, q);
            part[i].pose = {{q[0], q[1], q[2], q[3]}, {p[0], p[1], p[2]}};
        }
    }
    if (sc.filled && s.valid) layers[n++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&layer);
    if (split) for (const auto& p : part) layers[n++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&p);
    else if (pc.filled) layers[n++] = reinterpret_cast<const XrCompositionLayerBaseHeader*>(&quad);
    for (Chain& c : g_chain) if (c.filled) { XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; ok(xrReleaseSwapchainImage(c.h, &ri), "xrReleaseSwapchainImage"); c.filled = false; }
    XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
    ei.displayTime = g_fs.predictedDisplayTime; ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE; ei.layerCount = n; ei.layers = layers;
    Timed tm{g_ms_end};
    ok(xrEndFrame(g_ses, &ei), "xrEndFrame");
}

void next_frame() {
    poll_events();
    if (!g_running) { SDL_Delay(20); return; }   // headset off or another app in front: do not spin
    { Timed tm{g_ms_pad}; read_controllers(); }
    static clk::time_point last = clk::now(), t0 = last; static int frames = 0; static double work = 0;   // one [XR] line every 5 s
    const auto before = clk::now();
    work += std::chrono::duration<double, std::milli>(before - last).count();
    XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
    g_fs = {XR_TYPE_FRAME_STATE};
    if (!ok(xrWaitFrame(g_ses, &wi, &g_fs), "xrWaitFrame")) { SDL_Delay(20); return; }
    last = clk::now();
    if (++frames && last - t0 > std::chrono::seconds(5)) {
        const double s = std::chrono::duration<double>(last - t0).count();
        std::fprintf(stderr, "[XR] %.1f frames/s of %.0f, %.1f ms work per frame (image %.1f, end %.1f, controllers %.1f), view %d\n", frames / s, 1e9 / std::max<double>(1, double(g_fs.predictedDisplayPeriod)), work / frames, g_ms_image / frames, g_ms_end / frames, g_ms_pad / frames, int(psp_vr::mode()));
        g_ms_image = g_ms_end = g_ms_pad = 0;
        t0 = last; frames = 0; work = 0;
    }
    XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
    if (!ok(xrBeginFrame(g_ses, &bi), "xrBeginFrame")) return;
    g_begun = true;
    XrViewLocateInfo vl{XR_TYPE_VIEW_LOCATE_INFO}; vl.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; vl.displayTime = g_fs.predictedDisplayTime; vl.space = g_local;
    XrViewState vs{XR_TYPE_VIEW_STATE}; XrView v[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}; uint32_t n = 0;
    if (!ok(xrLocateViews(g_ses, &vl, &vs, 2, &n, v), "xrLocateViews") || !(vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT)) return;   // keeps the last pose
    psp_vr::Eyes e; e.valid = true;
    for (int i = 0; i < 2; i++) {
        const XrPosef& p = v[i].pose; const XrFovf& f = v[i].fov;
        const float pos[3] = {p.position.x, p.position.y, p.position.z}, q[4] = {p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}, fov[4] = {f.angleLeft, f.angleRight, f.angleUp, f.angleDown};
        std::copy(pos, pos + 3, e.eye[i].pos); std::copy(q, q + 4, e.eye[i].quat); std::copy(fov, fov + 4, e.eye[i].fov);
    }
    psp_vr::set_eyes(e);
}
}  // namespace psp_xr
