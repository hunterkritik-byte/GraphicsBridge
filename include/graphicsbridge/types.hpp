#pragma once
#include <cstdint>
#include <string>
namespace gb {
enum class Backend:std::uint8_t { vulkan, dawn };
enum class DeviceType:std::uint8_t { other, integrated_gpu, discrete_gpu, virtual_gpu, cpu };
struct AdapterInfo {
 std::string name; Backend backend{Backend::vulkan}; DeviceType type{DeviceType::other};
 std::uint32_t vendor_id{0},device_id{0},api_major{0},api_minor{0},api_patch{0};
};
struct DeviceDesc { bool enable_validation{true}; bool prefer_discrete_gpu{true}; };
enum class BufferUsage:std::uint32_t { none=0,map_read=1U<<0U,map_write=1U<<1U,copy_source=1U<<2U,copy_destination=1U<<3U,vertex=1U<<4U,index=1U<<5U,uniform=1U<<6U,storage=1U<<7U };
constexpr BufferUsage operator|(BufferUsage a,BufferUsage b) noexcept { return static_cast<BufferUsage>(static_cast<std::uint32_t>(a)|static_cast<std::uint32_t>(b)); }
constexpr BufferUsage operator&(BufferUsage a,BufferUsage b) noexcept { return static_cast<BufferUsage>(static_cast<std::uint32_t>(a)&static_cast<std::uint32_t>(b)); }
constexpr bool has_usage(BufferUsage value,BufferUsage flag) noexcept { return (value&flag)!=BufferUsage::none; }
struct BufferDesc { std::uint64_t size{0}; BufferUsage usage{BufferUsage::none}; bool host_visible{false}; std::string label; };
}
