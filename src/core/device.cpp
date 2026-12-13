#include "graphicsbridge/device.hpp"
#ifdef GB_HAS_VULKAN
namespace gb::detail {
Result<std::vector<AdapterInfo>> enumerate_vulkan_adapters();
Result<std::unique_ptr<Device>> create_vulkan_device(const AdapterInfo&, const DeviceDesc&);
}
#endif
#ifdef GB_HAS_DAWN
namespace gb::detail {
Result<std::vector<AdapterInfo>> enumerate_dawn_adapters();
Result<std::unique_ptr<Device>> create_dawn_device(const AdapterInfo&, const DeviceDesc&);
}
#endif
namespace gb {
Result<std::vector<AdapterInfo>> enumerate_adapters(Backend backend) {
#ifdef GB_HAS_VULKAN
 if (backend == Backend::vulkan) return detail::enumerate_vulkan_adapters();
#else
 if (backend == Backend::vulkan) return Result<std::vector<AdapterInfo>>::failure(Status::unsupported_feature,"GraphicsBridge was built without the Vulkan 1.3 SDK.");
#endif
#ifdef GB_HAS_DAWN
 if (backend == Backend::dawn) return detail::enumerate_dawn_adapters();
#else
 if (backend == Backend::dawn) return Result<std::vector<AdapterInfo>>::failure(Status::unsupported_feature,"GraphicsBridge was built without the Dawn/WebGPU SDK.");
#endif
 return Result<std::vector<AdapterInfo>>::failure(Status::unsupported_feature,"The requested backend is not available in this build.");
}
Result<std::unique_ptr<Device>> create_device(Backend backend,const AdapterInfo& adapter,const DeviceDesc& desc) {
#ifdef GB_HAS_VULKAN
 if (backend == Backend::vulkan) return detail::create_vulkan_device(adapter,desc);
#else
 if (backend == Backend::vulkan) return Result<std::unique_ptr<Device>>::failure(Status::unsupported_feature,"GraphicsBridge was built without the Vulkan 1.3 SDK.");
#endif
#ifdef GB_HAS_DAWN
 if (backend == Backend::dawn) return detail::create_dawn_device(adapter,desc);
#else
 if (backend == Backend::dawn) return Result<std::unique_ptr<Device>>::failure(Status::unsupported_feature,"GraphicsBridge was built without the Dawn/WebGPU SDK.");
#endif
 return Result<std::unique_ptr<Device>>::failure(Status::unsupported_feature,"The requested backend is not available in this build.");
}
}
