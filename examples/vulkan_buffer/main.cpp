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
 auto source=device.value()->create_buffer(desc);
 auto destination=device.value()->create_buffer(desc);
 if(!source || !destination) { std::cerr<<"Failed to allocate Vulkan buffers.\n"; return 1; }
 auto mapped=source.value()->map();
 if(!mapped) { std::cerr<<mapped.error().message()<<'\n'; return 1; }
 mapped.value()[0]=std::byte{0x47};
 mapped.value()[1]=std::byte{0x42};
 if(auto result=source.value()->unmap(); !result) { std::cerr<<result.error().message()<<'\n'; return 1; }
 auto encoder=device.value()->create_command_encoder();
 if(!encoder) { std::cerr<<encoder.error().message()<<'\n'; return 1; }
 if(auto result=encoder.value()->copy_buffer(source.value(),destination.value(),desc.size); !result) { std::cerr<<result.error().message()<<'\n'; return 1; }
 auto commands=encoder.value()->finish();
 if(!commands) { std::cerr<<commands.error().message()<<'\n'; return 1; }
 if(auto result=device.value()->submit(commands.value()); !result) { std::cerr<<result.error().message()<<'\n'; return 1; }
 auto copied=destination.value()->map();
 if(!copied) { std::cerr<<copied.error().message()<<'\n'; return 1; }
 const bool valid=copied.value()[0]==std::byte{0x47} && copied.value()[1]==std::byte{0x42};
 if(auto result=destination.value()->unmap(); !result) { std::cerr<<result.error().message()<<'\n'; return 1; }
 if(!valid) { std::cerr<<"GPU buffer copy verification failed.\n"; return 1; }
 std::cout<<"Copied and verified "<<desc.size<<" bytes through a real Vulkan queue on "<<device.value()->adapter_info().name<<".\n";
 return 0;
}
