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
#ifdef GB_HAS_VULKAN
 auto adapters=gb::enumerate_adapters(gb::Backend::vulkan);
 if(!adapters) { std::cerr<<"Vulkan adapter enumeration failed: "<<adapters.error().message()<<'\n'; return EXIT_FAILURE; }
 if(adapters.value().empty()) { std::cerr<<"No Vulkan 1.3 adapters available\n"; return EXIT_FAILURE; }
 auto device=gb::create_device(gb::Backend::vulkan,adapters.value().front());
 if(!device) { std::cerr<<"Vulkan device creation failed: "<<device.error().message()<<'\n'; return EXIT_FAILURE; }
 gb::BufferDesc invalid_desc;
 auto zero_size=device.value()->create_buffer(invalid_desc);
 if(zero_size || zero_size.error().status()!=gb::Status::invalid_argument) return EXIT_FAILURE;
 gb::BufferDesc desc; desc.size=4096; desc.usage=gb::BufferUsage::copy_source|gb::BufferUsage::copy_destination; desc.host_visible=true; desc.label="core-test-buffer";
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
 if(!device.value()->wait_idle()) return EXIT_FAILURE;
#endif
 std::cout<<"GraphicsBridge tests passed\n";
 return EXIT_SUCCESS;
}
