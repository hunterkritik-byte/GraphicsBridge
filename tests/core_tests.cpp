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
 std::cout<<"GraphicsBridge core tests passed\n";
 return EXIT_SUCCESS;
}
