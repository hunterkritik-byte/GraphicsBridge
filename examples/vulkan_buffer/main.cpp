#include "graphicsbridge/graphicsbridge.hpp"
#include <iostream>
int main() {
 auto adapters=gb::enumerate_adapters(gb::Backend::vulkan);
 if(!adapters) { std::cerr<<adapters.error().message()<<'\n'; return 1; }
 if(adapters.value().empty()) { std::cerr<<"No Vulkan 1.3 adapter found.\n"; return 1; }
 for(const auto& adapter:adapters.value()) std::cout<<adapter.name<<" (Vulkan "<<adapter.api_major<<'.'<<adapter.api_minor<<'.'<<adapter.api_patch<<")\n";
 auto device=gb::create_device(gb::Backend::vulkan,adapters.value().front());
 if(!device) { std::cerr<<device.error().message()<<'\n'; return 1; }
 gb::BufferDesc desc;
 desc.size=1024U*1024U;
 desc.usage=gb::BufferUsage::copy_source|gb::BufferUsage::copy_destination;
 desc.host_visible=true;
 desc.label="GraphicsBridge example buffer";
 auto buffer=device.value()->create_buffer(desc);
 if(!buffer) { std::cerr<<buffer.error().message()<<'\n'; return 1; }
 auto mapped=buffer.value()->map();
 if(!mapped) { std::cerr<<mapped.error().message()<<'\n'; return 1; }
 mapped.value()[0]=std::byte{0x47};
 mapped.value()[1]=std::byte{0x42};
 if(auto result=buffer.value()->unmap(); !result) { std::cerr<<result.error().message()<<'\n'; return 1; }
 if(auto result=device.value()->wait_idle(); !result) { std::cerr<<result.error().message()<<'\n'; return 1; }
 std::cout<<"Created and mapped a real "<<buffer.value()->size()<<"-byte Vulkan buffer on "<<device.value()->adapter_info().name<<".\n";
 return 0;
}
