// The GPUs the game could run on here, by PCI vendor ID, so the settings offer only the upscalers and frame generators
// one of them runs (runtime/upscaler_support.h). Asked once of the Vulkan loader; empty without one (macOS, no driver).
#pragma once
#include <vector>

std::vector<unsigned> gpu_vendors();
