#include "graphicsbridge/device.hpp"

#include <dawn/native/DawnNative.h>
#include <webgpu/webgpu_cpp.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace gb::detail {
namespace {
std::string view_string(wgpu::StringView value) {
    return value.data == nullptr ? std::string{} : std::string(value.data, value.length);
}
DeviceType convert_type(wgpu::AdapterType type) {
    switch (type) {
    case wgpu::AdapterType::IntegratedGPU: return DeviceType::integrated_gpu;
    case wgpu::AdapterType::DiscreteGPU: return DeviceType::discrete_gpu;
    case wgpu::AdapterType::CPU: return DeviceType::cpu;
    default: return DeviceType::other;
    }
}
AdapterInfo get_info(const dawn::native::Adapter& native_adapter) {
    auto adapter = wgpu::Adapter::Acquire(native_adapter.Get());
    wgpu::AdapterInfo properties{};
    const auto status = adapter.GetInfo(&properties);
    AdapterInfo result;
    if (status == wgpu::Status::Success) {
        result.name = view_string(properties.device);
        result.vendor_id = properties.vendorID;
        result.device_id = properties.deviceID;
        result.type = convert_type(properties.adapterType);
    }
    result.backend = Backend::dawn;
    return result;
}
struct DawnContext {
    explicit DawnContext(std::unique_ptr<dawn::native::Instance> native)
        : native_instance(std::move(native)),
          instance(wgpu::Instance::Acquire(native_instance->Get())) {}
    std::unique_ptr<dawn::native::Instance> native_instance;
    wgpu::Instance instance;
    dawn::native::Adapter native_adapter;
    wgpu::Device device;
    wgpu::Queue queue;
    std::mutex queue_mutex;
};
wgpu::BufferUsage convert_usage(BufferUsage usage) {
    auto flags = static_cast<wgpu::BufferUsage>(0);
    if (has_usage(usage, BufferUsage::copy_source)) flags |= wgpu::BufferUsage::CopySrc;
    if (has_usage(usage, BufferUsage::copy_destination)) flags |= wgpu::BufferUsage::CopyDst;
    if (has_usage(usage, BufferUsage::vertex)) flags |= wgpu::BufferUsage::Vertex;
    if (has_usage(usage, BufferUsage::index)) flags |= wgpu::BufferUsage::Index;
    if (has_usage(usage, BufferUsage::uniform)) flags |= wgpu::BufferUsage::Uniform;
    if (has_usage(usage, BufferUsage::storage)) flags |= wgpu::BufferUsage::Storage;
    return flags;
}
class DawnBuffer final : public Buffer {
public:
    DawnBuffer(std::shared_ptr<DawnContext> context, wgpu::Buffer buffer,
               std::uint64_t size, BufferUsage usage)
        : context_(std::move(context)), buffer_(std::move(buffer)), size_(size), usage_(usage) {}
    std::uint64_t size() const noexcept override { return size_; }
    Result<std::span<std::byte>> map() override {
        return Result<std::span<std::byte>>::failure(
            Status::unsupported_feature,
            "Synchronous host mapping is not exposed by this GraphicsBridge Dawn adapter yet; use queue uploads/readback in the upcoming staging-buffer API.");
    }
    Result<void> unmap() override {
        return Result<void>::failure(Status::unsupported_feature,
                                     "This Dawn buffer was not mapped through GraphicsBridge.");
    }
    [[nodiscard]] wgpu::Buffer handle() const { return buffer_; }
    [[nodiscard]] BufferUsage usage() const noexcept { return usage_; }
    [[nodiscard]] const DawnContext* context() const noexcept { return context_.get(); }
private:
    std::shared_ptr<DawnContext> context_;
    wgpu::Buffer buffer_;
    std::uint64_t size_{0};
    BufferUsage usage_{BufferUsage::none};
};
wgpu::TextureFormat convert_format(TextureFormat format) {
    switch (format) {
    case TextureFormat::rgba8_unorm: return wgpu::TextureFormat::RGBA8Unorm;
    case TextureFormat::bgra8_unorm: return wgpu::TextureFormat::BGRA8Unorm;
    case TextureFormat::depth24_stencil8: return wgpu::TextureFormat::Depth24PlusStencil8;
    }
    return wgpu::TextureFormat::Undefined;
}
wgpu::TextureUsage convert_texture_usage(TextureUsage usage) {
    auto flags = static_cast<wgpu::TextureUsage>(0);
    if (has_usage(usage, TextureUsage::copy_source)) flags |= wgpu::TextureUsage::CopySrc;
    if (has_usage(usage, TextureUsage::copy_destination)) flags |= wgpu::TextureUsage::CopyDst;
    if (has_usage(usage, TextureUsage::sampled)) flags |= wgpu::TextureUsage::TextureBinding;
    if (has_usage(usage, TextureUsage::storage)) flags |= wgpu::TextureUsage::StorageBinding;
    if (has_usage(usage, TextureUsage::render_attachment)) flags |= wgpu::TextureUsage::RenderAttachment;
    return flags;
}
class DawnTexture final : public Texture {
public:
    DawnTexture(std::shared_ptr<DawnContext> context, wgpu::Texture texture, TextureDesc desc)
        : context_(std::move(context)), texture_(std::move(texture)), desc_(desc) {}
    std::uint32_t width() const noexcept override { return desc_.width; }
    std::uint32_t height() const noexcept override { return desc_.height; }
    TextureFormat format() const noexcept override { return desc_.format; }
private:
    std::shared_ptr<DawnContext> context_;
    wgpu::Texture texture_;
    TextureDesc desc_;
};
class DawnCommandBuffer final : public CommandBuffer {
public:
    DawnCommandBuffer(std::shared_ptr<DawnContext> context, wgpu::CommandBuffer command,
                      std::vector<std::shared_ptr<Buffer>> keep_alive)
        : context_(std::move(context)), command_(std::move(command)),
          keep_alive_(std::move(keep_alive)) {}
    [[nodiscard]] wgpu::CommandBuffer handle() const { return command_; }
    [[nodiscard]] const DawnContext* context() const noexcept { return context_.get(); }
    [[nodiscard]] bool mark_submitted() noexcept {
        bool expected = false;
        return submitted_.compare_exchange_strong(expected, true);
    }
private:
    std::shared_ptr<DawnContext> context_;
    wgpu::CommandBuffer command_;
    std::vector<std::shared_ptr<Buffer>> keep_alive_;
    std::atomic<bool> submitted_{false};
};
class DawnCommandEncoder final : public CommandEncoder {
public:
    DawnCommandEncoder(std::shared_ptr<DawnContext> context, wgpu::CommandEncoder encoder)
        : context_(std::move(context)), encoder_(std::move(encoder)) {}
    Result<void> copy_buffer(const std::shared_ptr<Buffer>& source,
                             const std::shared_ptr<Buffer>& destination,
                             std::uint64_t size) override {
        if (finished_) return Result<void>::failure(Status::invalid_argument, "Command encoder is already finished.");
        auto src = std::dynamic_pointer_cast<DawnBuffer>(source);
        auto dst = std::dynamic_pointer_cast<DawnBuffer>(destination);
        if (!src || !dst || src->context() != context_.get() || dst->context() != context_.get())
            return Result<void>::failure(Status::invalid_argument, "Both buffers must belong to this Dawn device.");
        if (src == dst || size == 0 || size > src->size() || size > dst->size() || (size % 4U) != 0U)
            return Result<void>::failure(Status::invalid_argument, "WebGPU buffer copies require distinct buffers and a non-zero, 4-byte-aligned size within both buffers.");
        if (!has_usage(src->usage(), BufferUsage::copy_source) ||
            !has_usage(dst->usage(), BufferUsage::copy_destination))
            return Result<void>::failure(Status::invalid_argument, "Buffer usage flags do not permit this copy operation.");
        encoder_.CopyBufferToBuffer(src->handle(), 0, dst->handle(), 0, size);
        keep_alive_.push_back(source);
        keep_alive_.push_back(destination);
        return Result<void>::success();
    }
    Result<void> clear_buffer(const std::shared_ptr<Buffer>& buffer, std::uint32_t value, std::uint64_t size) override {
        if (finished_) return Result<void>::failure(Status::invalid_argument, "Command encoder is already finished.");
        auto target = std::dynamic_pointer_cast<DawnBuffer>(buffer);
        if (!target || target->context() != context_.get())
            return Result<void>::failure(Status::invalid_argument, "Buffer must belong to this Dawn device.");
        if (size == 0 || size > target->size() || (size % 4U) != 0U)
            return Result<void>::failure(Status::invalid_argument, "WebGPU clear size must be non-zero, 4-byte aligned, and fit the buffer.");
        if (!has_usage(target->usage(), BufferUsage::copy_destination))
            return Result<void>::failure(Status::invalid_argument, "Buffer usage flags do not permit GPU clearing.");
        if (value != 0U)
            return Result<void>::failure(Status::unsupported_feature,
                "WebGPU clearBuffer only supports zero fill; non-zero fill requires a compute pipeline.");
        encoder_.ClearBuffer(target->handle(), 0, size);
        keep_alive_.push_back(buffer);
        return Result<void>::success();
    }
    Result<std::shared_ptr<CommandBuffer>> finish() override {
        if (finished_) return Result<std::shared_ptr<CommandBuffer>>::failure(Status::invalid_argument, "Command encoder is already finished.");
        auto command = encoder_.Finish();
        if (!command) return Result<std::shared_ptr<CommandBuffer>>::failure(Status::backend_error, "Dawn failed to finish the command encoder.");
        finished_ = true;
        return Result<std::shared_ptr<CommandBuffer>>::success(
            std::make_shared<DawnCommandBuffer>(context_, std::move(command), std::move(keep_alive_)));
    }
private:
    std::shared_ptr<DawnContext> context_;
    wgpu::CommandEncoder encoder_;
    std::vector<std::shared_ptr<Buffer>> keep_alive_;
    bool finished_{false};
};
class DawnDevice final : public Device {
public:
    DawnDevice(std::shared_ptr<DawnContext> context, AdapterInfo info)
        : context_(std::move(context)), info_(std::move(info)) {}
    const AdapterInfo& adapter_info() const noexcept override { return info_; }
    Result<std::shared_ptr<Buffer>> create_buffer(const BufferDesc& desc) override {
        if (desc.size == 0 || desc.size > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()) ||
            (desc.size % 4U) != 0U)
            return Result<std::shared_ptr<Buffer>>::failure(Status::invalid_argument, "WebGPU buffer size must be non-zero, 4-byte aligned, and fit in host address space.");
        const auto usage = convert_usage(desc.usage);
        if (static_cast<std::uint64_t>(usage) == 0)
            return Result<std::shared_ptr<Buffer>>::failure(Status::invalid_argument, "Buffer must declare at least one WebGPU usage.");
        if (desc.host_visible || has_usage(desc.usage, BufferUsage::map_read) ||
            has_usage(desc.usage, BufferUsage::map_write))
            return Result<std::shared_ptr<Buffer>>::failure(Status::unsupported_feature,
                "Dawn host-visible mapping and staging buffers are not implemented yet; do not request map_read, map_write, or host_visible on this backend.");
        wgpu::BufferDescriptor descriptor{};
        descriptor.size = desc.size;
        descriptor.usage = usage;
        descriptor.mappedAtCreation = false;
        auto buffer = context_->device.CreateBuffer(&descriptor);
        if (!buffer) return Result<std::shared_ptr<Buffer>>::failure(Status::out_of_memory, "Dawn failed to create the requested WebGPU buffer.");
        return Result<std::shared_ptr<Buffer>>::success(
            std::make_shared<DawnBuffer>(context_, std::move(buffer), desc.size, desc.usage));
    }
    Result<std::shared_ptr<Texture>> create_texture(const TextureDesc& desc) override {
        if (desc.width == 0 || desc.height == 0 || desc.mip_levels == 0 ||
            desc.usage == TextureUsage::none || convert_format(desc.format) == wgpu::TextureFormat::Undefined)
            return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument,
                "Texture dimensions, mip levels, format, and usage must be valid.");
        std::uint32_t max_mips = 1;
        for (std::uint32_t dimension = std::max(desc.width, desc.height); dimension > 1; dimension >>= 1U) ++max_mips;
        if (desc.mip_levels > max_mips)
            return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument, "Texture mip count exceeds the dimensions.");
        if (desc.format == TextureFormat::depth24_stencil8 &&
            (has_usage(desc.usage, TextureUsage::storage) || !has_usage(desc.usage, TextureUsage::render_attachment)))
            return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument,
                "Depth textures must be render attachments and cannot use storage binding.");
        if (desc.format == TextureFormat::bgra8_unorm && has_usage(desc.usage, TextureUsage::storage))
            return Result<std::shared_ptr<Texture>>::failure(Status::unsupported_feature,
                "BGRA8 storage textures require the optional bgra8unorm-storage device feature, which this backend does not request yet.");
        wgpu::TextureDescriptor descriptor{};
        descriptor.usage = convert_texture_usage(desc.usage);
        descriptor.dimension = wgpu::TextureDimension::e2D;
        descriptor.size = {desc.width, desc.height, 1};
        descriptor.format = convert_format(desc.format);
        descriptor.mipLevelCount = desc.mip_levels;
        descriptor.sampleCount = 1;
        auto texture = context_->device.CreateTexture(&descriptor);
        if (!texture) return Result<std::shared_ptr<Texture>>::failure(Status::out_of_memory,
            "Dawn failed to create the requested WebGPU texture.");
        return Result<std::shared_ptr<Texture>>::success(std::make_shared<DawnTexture>(context_, std::move(texture), desc));
    }
    Result<std::unique_ptr<CommandEncoder>> create_command_encoder() override {
        wgpu::CommandEncoderDescriptor descriptor{};
        auto encoder = context_->device.CreateCommandEncoder(&descriptor);
        if (!encoder) return Result<std::unique_ptr<CommandEncoder>>::failure(Status::backend_error, "Dawn failed to create a command encoder.");
        return Result<std::unique_ptr<CommandEncoder>>::success(
            std::make_unique<DawnCommandEncoder>(context_, std::move(encoder)));
    }
    Result<void> submit(const std::shared_ptr<CommandBuffer>& command_buffer) override {
        auto command = std::dynamic_pointer_cast<DawnCommandBuffer>(command_buffer);
        if (!command || command->context() != context_.get())
            return Result<void>::failure(Status::invalid_argument, "Command buffer belongs to a different backend or device.");
        if (!command->mark_submitted())
            return Result<void>::failure(Status::invalid_argument, "A one-time command buffer cannot be submitted more than once.");
        const auto handle = command->handle();
        context_->queue.Submit(1, &handle);
        return wait_idle();
    }
    Result<void> wait_idle() override {
        std::lock_guard<std::mutex> lock(context_->queue_mutex);
        struct Completion {
            std::mutex mutex;
            std::condition_variable ready;
            bool done{false};
            wgpu::QueueWorkDoneStatus status{wgpu::QueueWorkDoneStatus::Error};
        };
        Completion completion;
        wgpu::QueueWorkDoneCallbackInfo callback{};
        callback.mode = wgpu::CallbackMode::AllowSpontaneous;
        callback.callback = [](wgpu::QueueWorkDoneStatus status, wgpu::StringView,
                                void* userdata1, void*) {
            auto* state = static_cast<Completion*>(userdata1);
            {
                std::lock_guard<std::mutex> guard(state->mutex);
                state->status = status;
                state->done = true;
            }
            state->ready.notify_one();
        };
        callback.userdata1 = &completion;
        (void)context_->queue.OnSubmittedWorkDone(callback);
        std::unique_lock<std::mutex> wait_lock(completion.mutex);
        completion.ready.wait(wait_lock, [&completion] { return completion.done; });
        if (completion.status != wgpu::QueueWorkDoneStatus::Success)
            return Result<void>::failure(Status::backend_error, "Dawn queue completion wait failed.");
        return Result<void>::success();
    }
private:
    std::shared_ptr<DawnContext> context_;
    AdapterInfo info_;
};
}
Result<std::vector<AdapterInfo>> enumerate_dawn_adapters() {
    auto instance = std::make_unique<dawn::native::Instance>();
    const auto adapters = instance->EnumerateAdapters();
    std::vector<AdapterInfo> result;
    result.reserve(adapters.size());
    for (const auto& adapter : adapters) {
        auto info = get_info(adapter);
        if (!info.name.empty()) result.push_back(std::move(info));
    }
    return Result<std::vector<AdapterInfo>>::success(std::move(result));
}
Result<std::unique_ptr<Device>> create_dawn_device(const AdapterInfo& requested, const DeviceDesc&) {
    auto native_instance = std::make_unique<dawn::native::Instance>();
    const auto adapters = native_instance->EnumerateAdapters();
    for (const auto& adapter : adapters) {
        const auto info = get_info(adapter);
        if (info.name != requested.name || info.vendor_id != requested.vendor_id ||
            info.device_id != requested.device_id) continue;
        auto context = std::make_shared<DawnContext>(std::move(native_instance));
        context->native_adapter = adapter;
        const auto raw_device = context->native_adapter.CreateDevice(nullptr);
        if (raw_device == nullptr)
            return Result<std::unique_ptr<Device>>::failure(Status::backend_error, "Dawn could not create a WebGPU device for the selected adapter.");
        context->device = wgpu::Device::Acquire(raw_device);
        context->queue = context->device.GetQueue();
        return Result<std::unique_ptr<Device>>::success(
            std::make_unique<DawnDevice>(std::move(context), info));
    }
    return Result<std::unique_ptr<Device>>::failure(Status::not_found, "No matching Dawn/WebGPU adapter was found.");
}
} // namespace gb::detail
