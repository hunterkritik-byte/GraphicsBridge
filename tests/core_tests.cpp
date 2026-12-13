#include "graphicsbridge/graphicsbridge.hpp"
#include <cstdlib>
#include <iostream>
int main() {
 const auto usage=gb::BufferUsage::copy_source|gb::BufferUsage::vertex;
 if(!gb::has_usage(usage,gb::BufferUsage::copy_source)) return EXIT_FAILURE;
 if(gb::has_usage(usage,gb::BufferUsage::uniform)) return EXIT_FAILURE;
 auto good=gb::Result<int>::success(42);
 if(!good || good.value()!=42) return EXIT_FAILURE;
 auto bad=gb::Result<void>::failure(gb::Status::invalid_argument,"expected");
 if(bad || bad.error().status()!=gb::Status::invalid_argument) return EXIT_FAILURE;
#ifdef GB_HAS_DAWN
 auto dawn=gb::enumerate_adapters(gb::Backend::dawn);
 if(!dawn) { std::cerr<<"Dawn adapter enumeration failed: "<<dawn.error().message()<<'\n'; return EXIT_FAILURE; }
 if(!dawn.value().empty()) {
  auto dawn_device=gb::create_device(gb::Backend::dawn,dawn.value().front());
  if(!dawn_device) { std::cerr<<"Dawn device creation failed: "<<dawn_device.error().message()<<'\n'; return EXIT_FAILURE; }
  gb::BufferDesc gpu_desc; gpu_desc.size=256; gpu_desc.usage=gb::BufferUsage::copy_source|gb::BufferUsage::copy_destination;
  auto dawn_src=dawn_device.value()->create_buffer(gpu_desc);
  auto dawn_dst=dawn_device.value()->create_buffer(gpu_desc);
  if(!dawn_src || !dawn_dst) return EXIT_FAILURE;
  gb::TextureDesc dawn_texture_desc; dawn_texture_desc.width=64; dawn_texture_desc.height=64;
  dawn_texture_desc.usage=gb::TextureUsage::sampled|gb::TextureUsage::render_attachment;
  auto dawn_texture=dawn_device.value()->create_texture(dawn_texture_desc);
  if(!dawn_texture || dawn_texture.value()->width()!=64 || dawn_texture.value()->height()!=64) return EXIT_FAILURE;
  auto dawn_encoder=dawn_device.value()->create_command_encoder();
  if(!dawn_encoder || !dawn_encoder.value()->clear_buffer(dawn_dst.value(),0,256)) return EXIT_FAILURE;
  if(!dawn_encoder.value()->copy_buffer(dawn_src.value(),dawn_dst.value(),256)) return EXIT_FAILURE;
  auto dawn_commands=dawn_encoder.value()->finish();
  if(!dawn_commands || !dawn_device.value()->submit(dawn_commands.value())) return EXIT_FAILURE;
 }
#else
 auto dawn=gb::enumerate_adapters(gb::Backend::dawn);
 if(dawn || dawn.error().status()!=gb::Status::unsupported_feature) return EXIT_FAILURE;
#endif
#ifndef GB_HAS_VULKAN
 auto unavailable_vulkan=gb::enumerate_adapters(gb::Backend::vulkan);
 if(unavailable_vulkan || unavailable_vulkan.error().status()!=gb::Status::unsupported_feature) return EXIT_FAILURE;
#endif
#ifdef GB_HAS_VULKAN
 auto adapters=gb::enumerate_adapters(gb::Backend::vulkan);
 if(!adapters) { std::cerr<<"Vulkan adapter enumeration failed: "<<adapters.error().message()<<'\n'; return EXIT_FAILURE; }
 if(adapters.value().empty()) { std::cerr<<"No Vulkan 1.3 adapters available\n"; return EXIT_FAILURE; }
 auto device=gb::create_device(gb::Backend::vulkan,adapters.value().front());
 if(!device) { std::cerr<<"Vulkan device creation failed: "<<device.error().message()<<'\n'; return EXIT_FAILURE; }
 gb::BufferDesc invalid_desc;
 auto zero_size=device.value()->create_buffer(invalid_desc);
 if(zero_size || zero_size.error().status()!=gb::Status::invalid_argument) return EXIT_FAILURE;
 gb::BufferDesc desc; desc.size=4096; desc.usage=gb::BufferUsage::copy_source|gb::BufferUsage::copy_destination; desc.host_visible=true;
 auto buffer=device.value()->create_buffer(desc);
 if(!buffer) { std::cerr<<"Vulkan buffer creation failed: "<<buffer.error().message()<<'\n'; return EXIT_FAILURE; }
 auto mapped=buffer.value()->map();
 if(!mapped || mapped.value().size()!=4096) return EXIT_FAILURE;
 mapped.value()[0]=std::byte{0x2A};
 auto duplicate_map=buffer.value()->map();
 if(duplicate_map || duplicate_map.error().status()!=gb::Status::invalid_argument) return EXIT_FAILURE;
 if(!buffer.value()->unmap()) return EXIT_FAILURE;
 auto duplicate_unmap=buffer.value()->unmap();
 if(duplicate_unmap || duplicate_unmap.error().status()!=gb::Status::invalid_argument) return EXIT_FAILURE;
 gb::BufferDesc fill_desc; fill_desc.size=256; fill_desc.usage=gb::BufferUsage::copy_destination; fill_desc.host_visible=true;
 auto fill_buffer=device.value()->create_buffer(fill_desc);
 gb::TextureDesc texture_desc; texture_desc.width=128; texture_desc.height=96;
 texture_desc.usage=gb::TextureUsage::sampled|gb::TextureUsage::render_attachment|gb::TextureUsage::copy_destination;
 auto texture=device.value()->create_texture(texture_desc);
 if(!texture || texture.value()->width()!=128 || texture.value()->height()!=96) return EXIT_FAILURE;
 gb::TextureDesc depth_desc; depth_desc.width=128; depth_desc.height=96;
 depth_desc.format=gb::TextureFormat::depth24_stencil8; depth_desc.usage=gb::TextureUsage::render_attachment;
 auto depth_texture=device.value()->create_texture(depth_desc);
 if(!depth_texture || depth_texture.value()->format()!=gb::TextureFormat::depth24_stencil8) return EXIT_FAILURE;
 if(!fill_buffer) return EXIT_FAILURE;
 auto fill_encoder=device.value()->create_command_encoder();
 if(!fill_encoder || !fill_encoder.value()->clear_buffer(fill_buffer.value(),0x2AU,256)) return EXIT_FAILURE;
 auto fill_commands=fill_encoder.value()->finish();
 if(!fill_commands || !device.value()->submit(fill_commands.value())) return EXIT_FAILURE;
 auto fill_mapped=fill_buffer.value()->map();
 if(!fill_mapped || fill_mapped.value()[0]!=std::byte{0x2A}) return EXIT_FAILURE;
 if(!fill_buffer.value()->unmap()) return EXIT_FAILURE;
 auto destination=device.value()->create_buffer(desc);
 if(!destination) return EXIT_FAILURE;
 auto encoder=device.value()->create_command_encoder();
 if(!encoder) { std::cerr<<encoder.error().message()<<'\n'; return EXIT_FAILURE; }
 auto recorded=encoder.value()->copy_buffer(buffer.value(),destination.value(),4096);
 if(!recorded) { std::cerr<<recorded.error().message()<<'\n'; return EXIT_FAILURE; }
 auto commands=encoder.value()->finish();
 if(!commands) { std::cerr<<commands.error().message()<<'\n'; return EXIT_FAILURE; }
 auto submitted=device.value()->submit(commands.value());
 if(!submitted) { std::cerr<<submitted.error().message()<<'\n'; return EXIT_FAILURE; }
 auto duplicate_submit=device.value()->submit(commands.value());
 if(duplicate_submit || duplicate_submit.error().status()!=gb::Status::invalid_argument) return EXIT_FAILURE;
 auto copied=destination.value()->map();
 if(!copied || copied.value()[0]!=std::byte{0x2A}) return EXIT_FAILURE;
 if(!destination.value()->unmap()) return EXIT_FAILURE;
 if(!device.value()->wait_idle()) return EXIT_FAILURE;
#endif
 std::cout<<"GraphicsBridge tests passed\n";
 return EXIT_SUCCESS;
}
