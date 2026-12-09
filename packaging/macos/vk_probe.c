// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Packaging check only, never shipped (task 16.3): creates a Vulkan instance
// through the loader and the MoltenVK ICD of the bundle it is copied into
// (Contents/MacOS of a test copy of Hefesto.app), lists the physical devices
// and exits 0 when the instance was created. Stands in for the desktop's
// Vulkan probe of the SYSREQ workstream (round 2).

#include <stdio.h>
#include <vulkan/vulkan.h>

int main(void) {
  const char* extensions[] = {VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME};
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "hefesto-vk-probe", 1, NULL, 0, VK_API_VERSION_1_1};
  VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, NULL,
                               VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR, &app, 0, NULL, 1, extensions};
  VkInstance instance = VK_NULL_HANDLE;
  VkResult result = vkCreateInstance(&info, NULL, &instance);
  if (result != VK_SUCCESS) {
    fprintf(stderr, "vkCreateInstance failed: %d\n", (int)result);
    return 1;
  }
  uint32_t count = 0;
  vkEnumeratePhysicalDevices(instance, &count, NULL);
  printf("Vulkan instance created; %u physical device(s)\n", count);
  VkPhysicalDevice devices[8];
  if (count > 8) count = 8;
  if (count > 0 && vkEnumeratePhysicalDevices(instance, &count, devices) >= 0) {
    for (uint32_t i = 0; i < count; ++i) {
      VkPhysicalDeviceProperties props;
      vkGetPhysicalDeviceProperties(devices[i], &props);
      printf("  %s\n", props.deviceName);
    }
  }
  vkDestroyInstance(instance, NULL);
  return 0;
}
