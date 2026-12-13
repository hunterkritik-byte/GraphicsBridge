#include "graphicsbridge/device.hpp"
#include <vulkan/vulkan.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace gb::detail {
namespace {
std::string vk_message(const char* operation, VkResult result) {
 return std::string(operation) + " failed with VkResult " + std::to_string(static_cast<int>(result));
}
DeviceType convert_type(VkPhysicalDeviceType type) {
 switch (type) {
 case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return DeviceType::integrated_gpu;
 case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU: return DeviceType::discrete_gpu;
 case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU: return DeviceType::virtual_gpu;
 case VK_PHYSICAL_DEVICE_TYPE_CPU: return DeviceType::cpu;
 default: return DeviceType::other;
 }
}
AdapterInfo make_info(VkPhysicalDevice physical) {
 VkPhysicalDeviceProperties p{};
 vkGetPhysicalDeviceProperties(physical,&p);
 AdapterInfo info;
 info.name=p.deviceName;
 info.backend=Backend::vulkan;
 info.type=convert_type(p.deviceType);
 info.vendor_id=p.vendorID;
 info.device_id=p.deviceID;
 info.api_major=VK_API_VERSION_MAJOR(p.apiVersion);
 info.api_minor=VK_API_VERSION_MINOR(p.apiVersion);
 info.api_patch=VK_API_VERSION_PATCH(p.apiVersion);
 return info;
}
struct Context {
 VkInstance instance{VK_NULL_HANDLE};
 VkPhysicalDevice physical{VK_NULL_HANDLE};
 VkDevice device{VK_NULL_HANDLE};
 VkQueue queue{VK_NULL_HANDLE};
 std::mutex queue_mutex;
 std::uint32_t queue_family{0};
 ~Context() {
  if (device != VK_NULL_HANDLE) vkDestroyDevice(device,nullptr);
  if (instance != VK_NULL_HANDLE) vkDestroyInstance(instance,nullptr);
 }
};
Result<std::shared_ptr<Context>> make_context(const AdapterInfo* requested,const DeviceDesc& desc) {
 VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
 app.pApplicationName="GraphicsBridge";
 app.applicationVersion=VK_MAKE_API_VERSION(0,0,1,0);
 app.pEngineName="GraphicsBridge";
 app.engineVersion=VK_MAKE_API_VERSION(0,0,1,0);
 app.apiVersion=VK_API_VERSION_1_3;
 VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
 create.pApplicationInfo=&app;
 VkInstance instance=VK_NULL_HANDLE;
 VkResult vr=vkCreateInstance(&create,nullptr,&instance);
 if(vr!=VK_SUCCESS) return Result<std::shared_ptr<Context>>::failure(Status::backend_error,vk_message("vkCreateInstance",vr));
 auto context=std::make_shared<Context>();
 context->instance=instance;
 std::uint32_t count=0;
 vr=vkEnumeratePhysicalDevices(instance,&count,nullptr);
 if(vr!=VK_SUCCESS || count==0) return Result<std::shared_ptr<Context>>::failure(Status::not_found,vr==VK_SUCCESS?"No Vulkan physical devices were found.":vk_message("vkEnumeratePhysicalDevices",vr));
 std::vector<VkPhysicalDevice> physicals(count);
 vr=vkEnumeratePhysicalDevices(instance,&count,physicals.data());
 if(vr!=VK_SUCCESS) return Result<std::shared_ptr<Context>>::failure(Status::backend_error,vk_message("vkEnumeratePhysicalDevices",vr));
 struct Candidate { VkPhysicalDevice device; AdapterInfo info; };
 std::vector<Candidate> candidates;
 for(auto physical:physicals) {
  auto info=make_info(physical);
  if(info.api_major<1 || (info.api_major==1 && info.api_minor<3)) continue;
  if(requested && (info.vendor_id!=requested->vendor_id || info.device_id!=requested->device_id || info.name!=requested->name)) continue;
  candidates.push_back({physical,std::move(info)});
 }
 if(candidates.empty()) return Result<std::shared_ptr<Context>>::failure(Status::not_found,"No matching Vulkan 1.3 adapter was found.");
 auto chosen=candidates.begin();
 if(!requested && desc.prefer_discrete_gpu) {
  auto discrete=std::find_if(candidates.begin(),candidates.end(),[](const Candidate& c){return c.info.type==DeviceType::discrete_gpu;});
  if(discrete!=candidates.end()) chosen=discrete;
 }
 context->physical=chosen->device;
 std::uint32_t family_count=0;
 vkGetPhysicalDeviceQueueFamilyProperties(context->physical,&family_count,nullptr);
 std::vector<VkQueueFamilyProperties> families(family_count);
 vkGetPhysicalDeviceQueueFamilyProperties(context->physical,&family_count,families.data());
 bool found=false;
 for(std::uint32_t i=0;i<family_count;++i) {
  if((families[i].queueFlags&VK_QUEUE_GRAPHICS_BIT)!=0 && families[i].queueCount>0) {context->queue_family=i;found=true;break;}
 }
 if(!found) return Result<std::shared_ptr<Context>>::failure(Status::unsupported_feature,"Selected Vulkan adapter has no graphics-capable queue family.");
 const float priority=1.0F;
 VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
 queue.queueFamilyIndex=context->queue_family; queue.queueCount=1; queue.pQueuePriorities=&priority;
 VkPhysicalDeviceFeatures features{};
 VkDeviceCreateInfo device_info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
 device_info.queueCreateInfoCount=1; device_info.pQueueCreateInfos=&queue; device_info.pEnabledFeatures=&features;
 vr=vkCreateDevice(context->physical,&device_info,nullptr,&context->device);
 if(vr!=VK_SUCCESS) return Result<std::shared_ptr<Context>>::failure(Status::backend_error,vk_message("vkCreateDevice",vr));
 vkGetDeviceQueue(context->device,context->queue_family,0,&context->queue);
 return Result<std::shared_ptr<Context>>::success(std::move(context));
}
VkBufferUsageFlags convert_usage(BufferUsage usage) {
 VkBufferUsageFlags flags=0;
 if(has_usage(usage,BufferUsage::copy_source)) flags|=VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
 if(has_usage(usage,BufferUsage::copy_destination)) flags|=VK_BUFFER_USAGE_TRANSFER_DST_BIT;
 if(has_usage(usage,BufferUsage::vertex)) flags|=VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
 if(has_usage(usage,BufferUsage::index)) flags|=VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
 if(has_usage(usage,BufferUsage::uniform)) flags|=VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
 if(has_usage(usage,BufferUsage::storage)) flags|=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
 return flags;
}
class VulkanBuffer final:public Buffer {
public:
 VulkanBuffer(std::shared_ptr<Context> context,VkBuffer buffer,VkDeviceMemory memory,VkDeviceSize size,bool host_visible,BufferUsage usage)
 :context_(std::move(context)),buffer_(buffer),memory_(memory),size_(size),host_visible_(host_visible),usage_(usage){}
 ~VulkanBuffer() override {
  if(mapped_) vkUnmapMemory(context_->device,memory_);
  if(buffer_!=VK_NULL_HANDLE) vkDestroyBuffer(context_->device,buffer_,nullptr);
  if(memory_!=VK_NULL_HANDLE) vkFreeMemory(context_->device,memory_,nullptr);
 }
 std::uint64_t size() const noexcept override {return static_cast<std::uint64_t>(size_);}
 [[nodiscard]] VkBuffer handle() const noexcept {return buffer_;}
 [[nodiscard]] BufferUsage usage() const noexcept {return usage_;}
 [[nodiscard]] bool host_visible() const noexcept {return host_visible_;}
 [[nodiscard]] const Context* context() const noexcept {return context_.get();}
 Result<std::span<std::byte>> map() override {
  if(!host_visible_) return Result<std::span<std::byte>>::failure(Status::unsupported_feature,"Buffer memory is not host-visible.");
  if(mapped_) return Result<std::span<std::byte>>::failure(Status::invalid_argument,"Buffer is already mapped.");
  void* data=nullptr; VkResult vr=vkMapMemory(context_->device,memory_,0,size_,0,&data);
  if(vr!=VK_SUCCESS) return Result<std::span<std::byte>>::failure(Status::backend_error,vk_message("vkMapMemory",vr));
  mapped_=true;
  return Result<std::span<std::byte>>::success({static_cast<std::byte*>(data),static_cast<std::size_t>(size_)});
 }
 Result<void> unmap() override {
  if(!mapped_) return Result<void>::failure(Status::invalid_argument,"Buffer is not mapped.");
  vkUnmapMemory(context_->device,memory_); mapped_=false; return Result<void>::success();
 }
private:
 std::shared_ptr<Context> context_; VkBuffer buffer_{VK_NULL_HANDLE}; VkDeviceMemory memory_{VK_NULL_HANDLE};
 VkDeviceSize size_{0}; bool host_visible_{false}; bool mapped_{false}; BufferUsage usage_{BufferUsage::none};
};
class VulkanTexture final:public Texture {
public:
 VulkanTexture(std::shared_ptr<Context> context,VkImage image,VkDeviceMemory memory,const TextureDesc& desc)
 :context_(std::move(context)),image_(image),memory_(memory),desc_(desc){}
 ~VulkanTexture() override {
  if(image_!=VK_NULL_HANDLE) vkDestroyImage(context_->device,image_,nullptr);
  if(memory_!=VK_NULL_HANDLE) vkFreeMemory(context_->device,memory_,nullptr);
 }
 std::uint32_t width() const noexcept override {return desc_.width;}
 std::uint32_t height() const noexcept override {return desc_.height;}
 TextureFormat format() const noexcept override {return desc_.format;}
private:
 std::shared_ptr<Context> context_; VkImage image_{VK_NULL_HANDLE}; VkDeviceMemory memory_{VK_NULL_HANDLE}; TextureDesc desc_;
};
VkFormat convert_format(TextureFormat format) {
 switch(format) {
 case TextureFormat::rgba8_unorm:return VK_FORMAT_R8G8B8A8_UNORM;
 case TextureFormat::bgra8_unorm:return VK_FORMAT_B8G8R8A8_UNORM;
 case TextureFormat::depth24_stencil8:return VK_FORMAT_D24_UNORM_S8_UINT;
 }
 return VK_FORMAT_UNDEFINED;
}
VkImageUsageFlags convert_texture_usage(TextureUsage usage) {
 VkImageUsageFlags flags=0;
 if(has_usage(usage,TextureUsage::copy_source)) flags|=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
 if(has_usage(usage,TextureUsage::copy_destination)) flags|=VK_IMAGE_USAGE_TRANSFER_DST_BIT;
 if(has_usage(usage,TextureUsage::sampled)) flags|=VK_IMAGE_USAGE_SAMPLED_BIT;
 if(has_usage(usage,TextureUsage::storage)) flags|=VK_IMAGE_USAGE_STORAGE_BIT;
 if(has_usage(usage,TextureUsage::render_attachment)) flags|=VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
 return flags;
}
class VulkanCommandBuffer final:public CommandBuffer {
public:
 VulkanCommandBuffer(std::shared_ptr<Context> context,VkCommandPool pool,VkCommandBuffer command,std::vector<std::shared_ptr<Buffer>> keep_alive)
 :context_(std::move(context)),pool_(pool),command_(command),keep_alive_(std::move(keep_alive)){}
 ~VulkanCommandBuffer() override {if(pool_!=VK_NULL_HANDLE) vkDestroyCommandPool(context_->device,pool_,nullptr);}
 [[nodiscard]] VkCommandBuffer handle() const noexcept {return command_;}
 [[nodiscard]] const Context* context() const noexcept {return context_.get();}
 [[nodiscard]] bool mark_submitted() noexcept {bool expected=false; return submitted_.compare_exchange_strong(expected,true);}
private:
 std::shared_ptr<Context> context_; VkCommandPool pool_{VK_NULL_HANDLE}; VkCommandBuffer command_{VK_NULL_HANDLE};
 std::vector<std::shared_ptr<Buffer>> keep_alive_; std::atomic<bool> submitted_{false};
};
class VulkanCommandEncoder final:public CommandEncoder {
public:
 VulkanCommandEncoder(std::shared_ptr<Context> context,VkCommandPool pool,VkCommandBuffer command)
 :context_(std::move(context)),pool_(pool),command_(command){}
 ~VulkanCommandEncoder() override {if(pool_!=VK_NULL_HANDLE) vkDestroyCommandPool(context_->device,pool_,nullptr);}
 Result<void> copy_buffer(const std::shared_ptr<Buffer>& source,const std::shared_ptr<Buffer>& destination,std::uint64_t size) override {
  if(finished_) return Result<void>::failure(Status::invalid_argument,"Command encoder is already finished.");
  auto src=std::dynamic_pointer_cast<VulkanBuffer>(source); auto dst=std::dynamic_pointer_cast<VulkanBuffer>(destination);
  if(!src || !dst) return Result<void>::failure(Status::invalid_argument,"Both buffers must belong to the Vulkan backend.");
  if(src->context()!=context_.get() || dst->context()!=context_.get()) return Result<void>::failure(Status::invalid_argument,"Buffers must belong to the same Vulkan device as the command encoder.");
  if(src==dst) return Result<void>::failure(Status::invalid_argument,"Overlapping self-buffer copies are not supported.");
  if(size==0 || size>src->size() || size>dst->size()) return Result<void>::failure(Status::invalid_argument,"Copy size must be non-zero and fit both buffers.");
  if(!has_usage(src->usage(),BufferUsage::copy_source) || !has_usage(dst->usage(),BufferUsage::copy_destination)) return Result<void>::failure(Status::invalid_argument,"Buffer usage flags do not permit this copy operation.");
  VkBufferCopy region{}; region.size=static_cast<VkDeviceSize>(size);
  vkCmdCopyBuffer(command_,src->handle(),dst->handle(),1,&region);
  VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT; barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  VkPipelineStageFlags destination_stage=VK_PIPELINE_STAGE_TRANSFER_BIT;
  if(dst->host_visible()) {barrier.dstAccessMask|=VK_ACCESS_HOST_READ_BIT; destination_stage|=VK_PIPELINE_STAGE_HOST_BIT;}
  barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED; barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer=dst->handle(); barrier.offset=0; barrier.size=static_cast<VkDeviceSize>(size);
  vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,destination_stage,0,0,nullptr,1,&barrier,0,nullptr);
  keep_alive_.push_back(source); keep_alive_.push_back(destination);
  return Result<void>::success();
 }
 
 Result<void> clear_buffer(const std::shared_ptr<Buffer>& buffer,std::uint32_t value,std::uint64_t size) override {
  if(finished_) return Result<void>::failure(Status::invalid_argument,"Command encoder is already finished.");
  auto target=std::dynamic_pointer_cast<VulkanBuffer>(buffer);
  if(!target || target->context()!=context_.get()) return Result<void>::failure(Status::invalid_argument,"Buffer must belong to this Vulkan device.");
  if(size==0 || size>target->size() || (size%4U)!=0U) return Result<void>::failure(Status::invalid_argument,"Vulkan fill size must be non-zero, 4-byte aligned, and fit the buffer.");
  if(!has_usage(target->usage(),BufferUsage::copy_destination)) return Result<void>::failure(Status::invalid_argument,"Buffer usage flags do not permit GPU clearing.");
  vkCmdFillBuffer(command_,target->handle(),0,static_cast<VkDeviceSize>(size),value);
  VkBufferMemoryBarrier barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
  barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
  barrier.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT | (target->host_visible()?VK_ACCESS_HOST_READ_BIT:0U);
  barrier.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  barrier.buffer=target->handle(); barrier.offset=0; barrier.size=static_cast<VkDeviceSize>(size);
  VkPipelineStageFlags destination_stage=VK_PIPELINE_STAGE_TRANSFER_BIT;
  if(target->host_visible()) destination_stage|=VK_PIPELINE_STAGE_HOST_BIT;
  vkCmdPipelineBarrier(command_,VK_PIPELINE_STAGE_TRANSFER_BIT,destination_stage,0,0,nullptr,1,&barrier,0,nullptr);
  keep_alive_.push_back(buffer);
  return Result<void>::success();
 }
 Result<std::shared_ptr<CommandBuffer>> finish() override {
  if(finished_) return Result<std::shared_ptr<CommandBuffer>>::failure(Status::invalid_argument,"Command encoder is already finished.");
  const VkResult vr=vkEndCommandBuffer(command_);
  if(vr!=VK_SUCCESS) return Result<std::shared_ptr<CommandBuffer>>::failure(Status::backend_error,vk_message("vkEndCommandBuffer",vr));
  finished_=true;
  auto result=std::make_shared<VulkanCommandBuffer>(context_,pool_,command_,std::move(keep_alive_));
  pool_=VK_NULL_HANDLE; command_=VK_NULL_HANDLE;
  return Result<std::shared_ptr<CommandBuffer>>::success(std::move(result));
 }
private:
 std::shared_ptr<Context> context_; VkCommandPool pool_{VK_NULL_HANDLE}; VkCommandBuffer command_{VK_NULL_HANDLE};
 std::vector<std::shared_ptr<Buffer>> keep_alive_; bool finished_{false};
};
class VulkanDevice final:public Device {
public:
 VulkanDevice(std::shared_ptr<Context> context,AdapterInfo info):context_(std::move(context)),info_(std::move(info)){}
 const AdapterInfo& adapter_info() const noexcept override {return info_;}
 Result<std::shared_ptr<Buffer>> create_buffer(const BufferDesc& desc) override {
  if(desc.size==0 || desc.size>static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max()))
   return Result<std::shared_ptr<Buffer>>::failure(Status::invalid_argument,"Buffer size must be non-zero and fit in host address space.");
  const auto usage=convert_usage(desc.usage);
  if(usage==0) return Result<std::shared_ptr<Buffer>>::failure(Status::invalid_argument,"Buffer must declare at least one GPU usage.");
  const bool host_visible=desc.host_visible || has_usage(desc.usage,BufferUsage::map_read) || has_usage(desc.usage,BufferUsage::map_write);
  VkBufferCreateInfo create{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  create.size=static_cast<VkDeviceSize>(desc.size); create.usage=usage; create.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  VkBuffer buffer=VK_NULL_HANDLE; VkResult vr=vkCreateBuffer(context_->device,&create,nullptr,&buffer);
  if(vr!=VK_SUCCESS) return Result<std::shared_ptr<Buffer>>::failure(Status::backend_error,vk_message("vkCreateBuffer",vr));
  VkMemoryRequirements requirements{}; vkGetBufferMemoryRequirements(context_->device,buffer,&requirements);
  VkPhysicalDeviceMemoryProperties memory_properties{}; vkGetPhysicalDeviceMemoryProperties(context_->physical,&memory_properties);
  const VkMemoryPropertyFlags wanted=host_visible?(VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT):VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
  std::uint32_t memory_type=memory_properties.memoryTypeCount;
  for(std::uint32_t i=0;i<memory_properties.memoryTypeCount;++i) {
   if((requirements.memoryTypeBits&(1U<<i))!=0 && (memory_properties.memoryTypes[i].propertyFlags&wanted)==wanted) {memory_type=i;break;}
  }
  if(memory_type==memory_properties.memoryTypeCount) {
   vkDestroyBuffer(context_->device,buffer,nullptr);
   return Result<std::shared_ptr<Buffer>>::failure(Status::out_of_memory,"No compatible Vulkan memory type satisfies the requested visibility.");
  }
  VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  allocation.allocationSize=requirements.size; allocation.memoryTypeIndex=memory_type;
  VkDeviceMemory memory=VK_NULL_HANDLE; vr=vkAllocateMemory(context_->device,&allocation,nullptr,&memory);
  if(vr!=VK_SUCCESS) {vkDestroyBuffer(context_->device,buffer,nullptr);return Result<std::shared_ptr<Buffer>>::failure(Status::out_of_memory,vk_message("vkAllocateMemory",vr));}
  vr=vkBindBufferMemory(context_->device,buffer,memory,0);
  if(vr!=VK_SUCCESS) {vkFreeMemory(context_->device,memory,nullptr);vkDestroyBuffer(context_->device,buffer,nullptr);return Result<std::shared_ptr<Buffer>>::failure(Status::backend_error,vk_message("vkBindBufferMemory",vr));}
  return Result<std::shared_ptr<Buffer>>::success(std::make_shared<VulkanBuffer>(context_,buffer,memory,create.size,host_visible,desc.usage));
 }
 Result<std::shared_ptr<Texture>> create_texture(const TextureDesc& desc) override {
  if(desc.width==0 || desc.height==0 || desc.mip_levels==0 || desc.usage==TextureUsage::none)
   return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument,"Texture dimensions, mip levels, and usage must be non-zero.");
  std::uint32_t max_mips=1; for(std::uint32_t dimension=std::max(desc.width,desc.height);dimension>1;dimension>>=1U) ++max_mips;
  if(desc.mip_levels>max_mips) return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument,"Texture mip count exceeds the dimensions.");
  const bool depth=desc.format==TextureFormat::depth24_stencil8;
  if((depth && (has_usage(desc.usage,TextureUsage::storage)||has_usage(desc.usage,TextureUsage::render_attachment)==false)) ||
     (!depth && has_usage(desc.usage,TextureUsage::render_attachment) && convert_format(desc.format)==VK_FORMAT_UNDEFINED))
   return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument,"Texture format and usage combination is invalid.");
  VkImageCreateInfo create{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
  create.imageType=VK_IMAGE_TYPE_2D; create.format=convert_format(desc.format);
  if(create.format==VK_FORMAT_UNDEFINED) return Result<std::shared_ptr<Texture>>::failure(Status::invalid_argument,"Unsupported texture format.");
  create.extent={desc.width,desc.height,1}; create.mipLevels=desc.mip_levels; create.arrayLayers=1;
  create.samples=VK_SAMPLE_COUNT_1_BIT; create.tiling=VK_IMAGE_TILING_OPTIMAL;
  create.usage=convert_texture_usage(desc.usage);
  if(depth) create.usage&=~VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  else create.usage&=~VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
  create.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
  create.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
  VkImage image=VK_NULL_HANDLE; VkResult vr=vkCreateImage(context_->device,&create,nullptr,&image);
  if(vr!=VK_SUCCESS) return Result<std::shared_ptr<Texture>>::failure(Status::backend_error,vk_message("vkCreateImage",vr));
  VkMemoryRequirements requirements{}; vkGetImageMemoryRequirements(context_->device,image,&requirements);
  VkPhysicalDeviceMemoryProperties properties{}; vkGetPhysicalDeviceMemoryProperties(context_->physical,&properties);
  std::uint32_t memory_type=properties.memoryTypeCount;
  for(std::uint32_t i=0;i<properties.memoryTypeCount;++i)
   if((requirements.memoryTypeBits&(1U<<i))!=0 && (properties.memoryTypes[i].propertyFlags&VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)!=0) {memory_type=i;break;}
  if(memory_type==properties.memoryTypeCount) {vkDestroyImage(context_->device,image,nullptr);return Result<std::shared_ptr<Texture>>::failure(Status::out_of_memory,"No compatible device-local memory type for texture.");}
  VkMemoryAllocateInfo allocation{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; allocation.allocationSize=requirements.size; allocation.memoryTypeIndex=memory_type;
  VkDeviceMemory memory=VK_NULL_HANDLE; vr=vkAllocateMemory(context_->device,&allocation,nullptr,&memory);
  if(vr!=VK_SUCCESS) {vkDestroyImage(context_->device,image,nullptr);return Result<std::shared_ptr<Texture>>::failure(Status::out_of_memory,vk_message("vkAllocateMemory(texture)",vr));}
  vr=vkBindImageMemory(context_->device,image,memory,0);
  if(vr!=VK_SUCCESS) {vkFreeMemory(context_->device,memory,nullptr);vkDestroyImage(context_->device,image,nullptr);return Result<std::shared_ptr<Texture>>::failure(Status::backend_error,vk_message("vkBindImageMemory",vr));}
  return Result<std::shared_ptr<Texture>>::success(std::make_shared<VulkanTexture>(context_,image,memory,desc));
 }
 Result<std::unique_ptr<CommandEncoder>> create_command_encoder() override {
  VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pool_info.flags=VK_COMMAND_POOL_CREATE_TRANSIENT_BIT; pool_info.queueFamilyIndex=context_->queue_family;
  VkCommandPool pool=VK_NULL_HANDLE; VkResult vr=vkCreateCommandPool(context_->device,&pool_info,nullptr,&pool);
  if(vr!=VK_SUCCESS) return Result<std::unique_ptr<CommandEncoder>>::failure(Status::backend_error,vk_message("vkCreateCommandPool",vr));
  VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  allocate.commandPool=pool; allocate.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY; allocate.commandBufferCount=1;
  VkCommandBuffer command=VK_NULL_HANDLE; vr=vkAllocateCommandBuffers(context_->device,&allocate,&command);
  if(vr!=VK_SUCCESS) {vkDestroyCommandPool(context_->device,pool,nullptr);return Result<std::unique_ptr<CommandEncoder>>::failure(Status::backend_error,vk_message("vkAllocateCommandBuffers",vr));}
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vr=vkBeginCommandBuffer(command,&begin);
  if(vr!=VK_SUCCESS) {vkDestroyCommandPool(context_->device,pool,nullptr);return Result<std::unique_ptr<CommandEncoder>>::failure(Status::backend_error,vk_message("vkBeginCommandBuffer",vr));}
  return Result<std::unique_ptr<CommandEncoder>>::success(std::make_unique<VulkanCommandEncoder>(context_,pool,command));
 }
 Result<void> submit(const std::shared_ptr<CommandBuffer>& command_buffer) override {
  auto command=std::dynamic_pointer_cast<VulkanCommandBuffer>(command_buffer);
  if(!command || command->context()!=context_.get()) return Result<void>::failure(Status::invalid_argument,"Command buffer belongs to a different backend or device.");
  if(!command->mark_submitted()) return Result<void>::failure(Status::invalid_argument,"A one-time command buffer cannot be submitted more than once.");
  VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fence=VK_NULL_HANDLE;
  VkResult vr=vkCreateFence(context_->device,&fence_info,nullptr,&fence);
  if(vr!=VK_SUCCESS) return Result<void>::failure(Status::backend_error,vk_message("vkCreateFence",vr));
  VkSubmitInfo submit_info{VK_STRUCTURE_TYPE_SUBMIT_INFO}; VkCommandBuffer handle=command->handle();
  submit_info.commandBufferCount=1; submit_info.pCommandBuffers=&handle;
  {
   std::lock_guard<std::mutex> lock(context_->queue_mutex);
   vr=vkQueueSubmit(context_->queue,1,&submit_info,fence);
   if(vr==VK_SUCCESS) vr=vkWaitForFences(context_->device,1,&fence,VK_TRUE,std::numeric_limits<std::uint64_t>::max());
  }
  vkDestroyFence(context_->device,fence,nullptr);
  if(vr!=VK_SUCCESS) return Result<void>::failure(vr==VK_ERROR_DEVICE_LOST?Status::device_lost:Status::backend_error,vk_message("Vulkan queue submission",vr));
  return Result<void>::success();
 }
 Result<void> wait_idle() override {
  std::lock_guard<std::mutex> lock(context_->queue_mutex);
  const VkResult vr=vkDeviceWaitIdle(context_->device);
  if(vr!=VK_SUCCESS) return Result<void>::failure(vr==VK_ERROR_DEVICE_LOST?Status::device_lost:Status::backend_error,vk_message("vkDeviceWaitIdle",vr));
  return Result<void>::success();
 }
private: std::shared_ptr<Context> context_; AdapterInfo info_;
};
}
Result<std::vector<AdapterInfo>> enumerate_vulkan_adapters() {
 VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
 app.pApplicationName="GraphicsBridge"; app.applicationVersion=VK_MAKE_API_VERSION(0,0,1,0);
 app.pEngineName="GraphicsBridge"; app.engineVersion=VK_MAKE_API_VERSION(0,0,1,0); app.apiVersion=VK_API_VERSION_1_3;
 VkInstanceCreateInfo create{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; create.pApplicationInfo=&app;
 VkInstance instance=VK_NULL_HANDLE;
 VkResult vr=vkCreateInstance(&create,nullptr,&instance);
 if(vr!=VK_SUCCESS) return Result<std::vector<AdapterInfo>>::failure(Status::backend_error,vk_message("vkCreateInstance",vr));
 struct InstanceGuard { VkInstance value; ~InstanceGuard(){if(value!=VK_NULL_HANDLE) vkDestroyInstance(value,nullptr);} } guard{instance};
 std::uint32_t count=0; vr=vkEnumeratePhysicalDevices(instance,&count,nullptr);
 if(vr!=VK_SUCCESS) return Result<std::vector<AdapterInfo>>::failure(Status::backend_error,vk_message("vkEnumeratePhysicalDevices",vr));
 if(count==0) return Result<std::vector<AdapterInfo>>::success({});
 std::vector<VkPhysicalDevice> devices(count); vr=vkEnumeratePhysicalDevices(instance,&count,devices.data());
 if(vr!=VK_SUCCESS) return Result<std::vector<AdapterInfo>>::failure(Status::backend_error,vk_message("vkEnumeratePhysicalDevices",vr));
 std::vector<AdapterInfo> result;
 for(auto physical:devices) {auto info=make_info(physical); if(info.api_major>1 || (info.api_major==1 && info.api_minor>=3)) result.push_back(std::move(info));}
 return Result<std::vector<AdapterInfo>>::success(std::move(result));
}
Result<std::unique_ptr<Device>> create_vulkan_device(const AdapterInfo& adapter,const DeviceDesc& desc) {
 auto context=make_context(&adapter,desc);
 if(!context) return Result<std::unique_ptr<Device>>::failure(context.error().status(),context.error().message());
 auto info=make_info(context.value()->physical);
 return Result<std::unique_ptr<Device>>::success(std::make_unique<VulkanDevice>(std::move(context).value(),std::move(info)));
}
}
