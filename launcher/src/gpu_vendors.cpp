#include "gpu_vendors.h"
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>

std::vector<unsigned> gpu_vendors()
{
	std::vector<unsigned> out;
	if (!SDL_Vulkan_LoadLibrary(nullptr))
		return out;
	const auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
	const auto create = get ? reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance")) : nullptr;
	VkInstance instance = VK_NULL_HANDLE;
	VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	info.pApplicationInfo = &app;
	if (create && create(&info, nullptr, &instance) == VK_SUCCESS)
	{
		const auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
		const auto list = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get(instance, "vkEnumeratePhysicalDevices"));
		const auto props = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get(instance, "vkGetPhysicalDeviceProperties"));
		VkPhysicalDevice gpus[16];
		uint32_t n = 16;
		if (list && props && list(instance, &n, gpus) >= VK_SUCCESS)
			for (uint32_t i = 0; i < n; i++)
			{
				VkPhysicalDeviceProperties p;
				props(gpus[i], &p);
				// the game takes only a Vulkan 1.3 device (runtime/nvn_vk.c)
				if (p.apiVersion >= VK_API_VERSION_1_3 && std::find(out.begin(), out.end(), p.vendorID) == out.end())
					out.push_back(p.vendorID);
			}
		if (destroy)
			destroy(instance, nullptr);
	}
	SDL_Vulkan_UnloadLibrary();
	return out;
}
