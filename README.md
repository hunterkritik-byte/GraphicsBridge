# GraphicsBridge
**One API. Multiple graphics backends. Cross-platform GPU infrastructure.**

GraphicsBridge is a C++20 graphics hardware abstraction library. The project is intended to provide a small, explicit resource and device API over real graphics implementations.

> **Development status:** early MVP. The native Vulkan path currently discovers Vulkan 1.3 adapters, creates a logical device, allocates GPU buffers, maps host-visible memory, records buffer-copy commands, submits them to a graphics queue, and waits for completion. Render/compute pipelines and the Dawn/WebGPU backend are not implemented yet. Do not use this version as a complete renderer.

## Implemented
- C++20 public API with typed result/error values.
- Native Vulkan 1.3 adapter enumeration and logical-device creation.
- Vulkan buffer allocation, host-visible mapping, and explicit unmapping.
- One-time command recording for buffer copies, real queue submission, and fence-based completion.
- Explicit unsupported-feature errors for backends not built into the library.
- CMake build and installable package export.
- Core tests, a Vulkan buffer example, and Windows/Linux CI definitions.

## Build

Requirements:
- CMake 3.24+
- C++20 compiler (MSVC, GCC, or Clang)
- Vulkan 1.3 SDK/loader for the native backend

Build core without Vulkan:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Build with Vulkan:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Run the real Vulkan buffer example:
```sh
./build/gb-vulkan-buffer
```
On multi-configuration generators, the executable may be under the Release configuration directory.

## Minimal API example

```cpp
#include <graphicsbridge/graphicsbridge.hpp>

auto adapters = gb::enumerate_adapters(gb::Backend::vulkan);
if (!adapters || adapters.value().empty()) {
    // Handle the reported error or absence of a Vulkan 1.3 adapter.
    return;
}

auto device = gb::create_device(gb::Backend::vulkan, adapters.value().front());
if (!device) {
    // Handle device creation failure.
    return;
}

gb::BufferDesc desc;
desc.size = 4096;
desc.usage = gb::BufferUsage::copy_source | gb::BufferUsage::copy_destination;
desc.host_visible = true;

auto buffer = device.value()->create_buffer(desc);
if (!buffer) {
    // Handle allocation failure.
    return;
}
```

## Engineering guarantees and limits
- No fake adapters or simulated rendering paths.
- Unsupported backends/features return explicit errors.
- Public headers do not require Vulkan headers.
- Buffer and device resources use RAII ownership.
- A host-visible buffer requires a compatible host-visible, host-coherent Vulkan memory type in this MVP.
- Command submission is currently synchronous and limited to buffer-copy operations; general-purpose asynchronous queues and render/compute pipelines are not implemented.

## Roadmap
1. Harden Vulkan memory selection and validation behavior.
2. Harden Vulkan memory selection, resource validation, and diagnostics.
3. Implement Dawn/WebGPU as a real second backend.
4. Add render/compute pipelines, shader modules, and asynchronous submission.
5. Add backend conformance, stress, and performance tests.
6. Stabilize the public API and publish package documentation.

## License
Apache-2.0. See LICENSE.
