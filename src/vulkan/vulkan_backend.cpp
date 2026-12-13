#include "graphicsbridge/device.hpp"
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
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
 VulkanBuffer(std::shared_ptr<Context> context,VkBuffer buffer,VkDeviceMemory memory,VkDeviceSize size,bool host_visible)
 :context_(std::move(context)),buffer_(buffer),memory_(memory),size_(size),host_visible_(host_visible){}
 ~VulkanBuffer() override {
  if(mapped_) vkUnmapMemory(context_->device,memory_);
  if(buffer_!=VK_NULL_HANDLE) vkDestroyBuffer(context_->device,buffer_,nullptr);
  if(memory_!=VK_NULL_HANDLE) vkFreeMemory(context_->device,memory_,nullptr);
 }
 std::uint64_t size() const noexcept override {return static_cast<std::uint64_t>(size_);}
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
 VkDeviceSize size_{0}; bool host_visible_{false}; bool mapped_{false};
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
  return Result<std::shared_ptr<Buffer>>::success(std::make_shared<VulkanBuffer>(context_,buffer,memory,create.size,host_visible));
 }
 Result<void> wait_idle() override {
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
