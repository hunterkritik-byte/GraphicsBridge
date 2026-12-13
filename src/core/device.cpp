#include "graphicsbridge/device.hpp"
namespace gb {
Result<std::vector<AdapterInfo>> enumerate_adapters(Backend) {
 return Result<std::vector<AdapterInfo>>::failure(Status::unsupported_feature,"Requested backend is not compiled into this build.");
}
Result<std::unique_ptr<Device>> create_device(Backend,const AdapterInfo&,const DeviceDesc&) {
 return Result<std::unique_ptr<Device>>::failure(Status::unsupported_feature,"Requested backend is not compiled into this build.");
}
}
