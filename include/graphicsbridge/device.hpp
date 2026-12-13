#pragma once
#include "graphicsbridge/result.hpp"
#include "graphicsbridge/types.hpp"
#include <cstddef>
#include <memory>
#include <span>
#include <vector>
namespace gb {
class Buffer {
public:
 virtual ~Buffer()=default;
 [[nodiscard]] virtual std::uint64_t size() const noexcept=0;
 [[nodiscard]] virtual Result<std::span<std::byte>> map()=0;
 virtual Result<void> unmap()=0;
};
class Texture {
public:
 virtual ~Texture()=default;
 [[nodiscard]] virtual std::uint32_t width() const noexcept=0;
 [[nodiscard]] virtual std::uint32_t height() const noexcept=0;
 [[nodiscard]] virtual TextureFormat format() const noexcept=0;
};
class CommandBuffer { public: virtual ~CommandBuffer()=default; };
class CommandEncoder {
public:
 virtual ~CommandEncoder()=default;
 virtual Result<void> copy_buffer(const std::shared_ptr<Buffer>& source,const std::shared_ptr<Buffer>& destination,std::uint64_t size)=0;
 // Fills the first size bytes with the 32-bit value. Backend alignment and supported values are validated explicitly.
 virtual Result<void> clear_buffer(const std::shared_ptr<Buffer>& buffer,std::uint32_t value,std::uint64_t size)=0;
 [[nodiscard]] virtual Result<std::shared_ptr<CommandBuffer>> finish()=0;
};
class Device {
public:
 virtual ~Device()=default;
 [[nodiscard]] virtual const AdapterInfo& adapter_info() const noexcept=0;
 [[nodiscard]] virtual Result<std::shared_ptr<Buffer>> create_buffer(const BufferDesc&)=0;
 [[nodiscard]] virtual Result<std::shared_ptr<Texture>> create_texture(const TextureDesc&)=0;
 [[nodiscard]] virtual Result<std::unique_ptr<CommandEncoder>> create_command_encoder()=0;
 virtual Result<void> submit(const std::shared_ptr<CommandBuffer>&)=0;
 virtual Result<void> wait_idle()=0;
};
[[nodiscard]] Result<std::vector<AdapterInfo>> enumerate_adapters(Backend);
[[nodiscard]] Result<std::unique_ptr<Device>> create_device(Backend,const AdapterInfo&,const DeviceDesc& desc={});
}
