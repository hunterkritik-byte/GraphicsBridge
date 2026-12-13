# GraphicsBridge
**One API. Multiple graphics backends. Cross-platform GPU infrastructure.**

GraphicsBridge is a C++20 graphics hardware abstraction library. The project is intended to provide a small, explicit resource and device API over real graphics implementations.

> **Development status:** early MVP. The native Vulkan path discovers Vulkan 1.3 adapters, creates a logical device, allocates GPU buffers, maps host-visible memory, records buffer-copy and fill commands, submits them to a graphics queue, and uses explicit transfer-to-consumer barriers plus fence completion. An optional native Dawn/WebGPU backend is implemented for adapter/device creation, GPU-only buffers, buffer copies, zero fills, queue submission, and completion waits. Render/compute pipelines and Dawn host-visible staging/readback are not implemented yet. This is not a complete renderer.

## Implemented
- C++20 public API with typed result/error values.
- Native Vulkan 1.3 adapter enumeration and logical-device creation.
- Vulkan buffer allocation, host-visible mapping, and explicit unmapping.
- One-time command recording for buffer copies, real queue submission, and fence-based completion.
- Explicit unsupported-feature errors for backends not built into the library.
- Optional native Dawn/WebGPU backend (`-DGB_ENABLE_DAWN=ON`) using an installed Dawn CMake package.
- GPU buffer clear commands: arbitrary 32-bit fill values on Vulkan and zero-fill on Dawn.
- Fence-based Vulkan submission and Dawn queue-work completion waits.
- Optional native Dawn/WebGPU backend (`-DGB_ENABLE_DAWN=ON`) using an installed Dawn CMake package.
- GPU buffer clear commands: arbitrary 32-bit fill values on Vulkan and zero-fill on Dawn.
- Fence-based Vulkan submission and Dawn queue-work completion waits.
- CMake build and installable package export.
- Core tests, a Vulkan buffer example, and Windows/Linux CI definitions.

## Build

Requirements:
- CMake 3.24+
- C++20 compiler (MSVC, GCC, or Clang)
- Vulkan 1.3 SDK/loader for the native backend; an installed Dawn CMake package for the optional WebGPU backend; an installed Dawn CMake package for the optional WebGPU backend

Build core without Vulkan:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Build with Vulkan:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=ON -DGB_ENABLE_DAWN=OFF -DGB_ENABLE_DAWN=OFF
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
- A host-visible Vulkan buffer requires a compatible host-visible, host-coherent memory type. Dawn host-visible mapping is currently reported as unsupported; use GPU-only Dawn buffers for now.
- Command submission currently waits for completion and supports buffer copy/fill operations only; general-purpose asynchronous queues, textures, render/compute pipelines, and swapchains are not implemented.

## Roadmap
1. Harden Vulkan memory selection and validation behavior.
2. Harden Vulkan memory selection, resource validation, and diagnostics.
3. Implement Dawn/WebGPU as a real second backend.
4. Add render/compute pipelines, shader modules, and asynchronous submission.
5. Add backend conformance, stress, and performance tests.
6. Stabilize the public API and publish package documentation.

## License
Apache-2.0. See LICENSE.
