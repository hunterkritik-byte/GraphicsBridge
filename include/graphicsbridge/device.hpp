#pragma once
#include "graphicsbridge/result.hpp"
#include "graphicsbridge/types.hpp"
#include <cstddef>
#include <memory>
#include <span>
#include <vector>
namespace gb {
class Buffer {
public: virtual ~Buffer()=default; [[nodiscard]] virtual std::uint64_t size() const noexcept=0; [[nodiscard]] virtual Result<std::span<std::byte>> map()=0; virtual Result<void> unmap()=0;
};
class Device {
public: virtual ~Device()=default; [[nodiscard]] virtual const AdapterInfo& adapter_info() const noexcept=0; [[nodiscard]] virtual Result<std::shared_ptr<Buffer>> create_buffer(const BufferDesc&)=0; virtual Result<void> wait_idle()=0;
};
[[nodiscard]] Result<std::vector<AdapterInfo>> enumerate_adapters(Backend);
[[nodiscard]] Result<std::unique_ptr<Device>> create_device(Backend,const AdapterInfo&,const DeviceDesc& desc={});
}
