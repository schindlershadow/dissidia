#pragma once
// OpenXR headset output for the Vulkan backend (issue #132, docs/VR.md). Built only with -DPSPRECOMP_OPENXR_INCLUDE=<folder>,
// used only with PSPRECOMP_XR=1. Everything runs on the render thread, from vkgl_core.cpp.
#include "psp_vk_loader.h"
#include <string>

namespace psp_xr {
bool start(std::string* err);     // loader, instance, headset; false = no headset, the game runs in its window
bool active();
void panel_size(int* w, int* h);  // the flat panel: menus, videos, the HUD and our own overlays; it stands in the room
// The runtime makes the Vulkan objects itself (XR_KHR_vulkan_enable2).
VkResult create_instance(const VkInstanceCreateInfo* info, VkInstance* out);
VkPhysicalDevice physical_device(VkInstance inst);
VkResult create_device(VkPhysicalDevice phys, const VkDeviceCreateInfo* info, VkDevice* out);
bool create_session(VkInstance inst, VkPhysicalDevice phys, VkDevice dev, uint32_t queue_family, std::string* err);
enum Layer { SCENE, PANEL };      // the 3D picture (both eyes side by side), and the panel over it
/// The w x h image to fill for the frame being ended; VK_NULL_HANDLE when there is nothing to show.
/// It comes and goes in COLOR_ATTACHMENT_OPTIMAL. A new size makes new images: the device must be idle then (size_changes).
VkImage acquire(Layer l, int w, int h);
bool size_changes(Layer l, int w, int h);
void end_frame();                 // after the queue submit: hands the picture to the headset
void next_frame();                // events, controllers, wait for the headset's rhythm, the new head pose
}  // namespace psp_xr
