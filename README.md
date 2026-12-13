# GraphicsBridge

**One API. Multiple graphics backends. Cross-platform GPU infrastructure.**

GraphicsBridge is a C++20 graphics hardware abstraction library built on real graphics implementations. It is an early-stage project, not a complete renderer.

> **Current status:** Vulkan 1.3 supports adapter/device creation, GPU buffer allocation, host-visible mapping, buffer copies, 32-bit buffer fills, explicit transfer-to-consumer barriers, queue submission, and fence completion. The optional Dawn/WebGPU backend supports native adapter/device creation, GPU-only buffers, buffer copies, zero fills, queue submission, and queue completion waits. Dawn host-visible staging/readback and graphics/compute pipelines are not implemented yet.

## Implemented

- C++20 public API with typed result/error values.
- Native Vulkan 1.3 adapter enumeration and logical-device creation.
- Vulkan buffer allocation, host-visible mapping, and explicit unmapping.
- One-time command recording for buffer copies and fills.
- Vulkan transfer-write visibility barriers for subsequent transfer reads and host reads.
- Real Vulkan queue submission and fence-based completion.
- Optional native Dawn/WebGPU backend (`-DGB_ENABLE_DAWN=ON`) using an installed Dawn CMake package.
- Dawn GPU-only buffer allocation, buffer-copy commands, zero-fill commands, native 2D texture allocation, and queue completion waits.
- Native Vulkan 2D image allocation with device-local memory for color and depth/stencil formats.
- Native Dawn/WebGPU 2D texture allocation for RGBA8, BGRA8, and Depth24PlusStencil8 formats.
- Explicit errors for unsupported backends and features.
- CMake build/install package, tests, Vulkan example, and Windows/Linux CI definitions.

## Requirements

- CMake 3.24+
- C++20 compiler (MSVC, GCC, or Clang)
- Vulkan 1.3 SDK/loader for Vulkan
- An installed Dawn CMake package for the optional WebGPU backend

## Build without Dawn

Build with Vulkan:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=ON -DGB_ENABLE_DAWN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Build core without Vulkan:
```sh
cmake -S . -B build-core -DGB_ENABLE_VULKAN=OFF -DGB_ENABLE_DAWN=OFF
cmake --build build-core --config Release
ctest --test-dir build-core -C Release --output-on-failure
```

## Build with Dawn

Build and install Dawn using its official CMake instructions, with its install option enabled. Then point CMake at the Dawn install prefix:
```sh
cmake -S . -B build-dawn -DGB_ENABLE_VULKAN=ON -DGB_ENABLE_DAWN=ON -DCMAKE_PREFIX_PATH=/path/to/dawn/install
cmake --build build-dawn --config Release
ctest --test-dir build-dawn -C Release --output-on-failure
```

The Dawn package must export `dawn::webgpu_dawn`. See the [Dawn CMake quickstart](https://dawn.googlesource.com/dawn.git/+/refs/heads/main/docs/quickstart-cmake.md) for building and installing Dawn.

## Run the Vulkan example

```sh
./build/gb-vulkan-buffer
```

On multi-configuration generators, the executable may be under the Release configuration directory.

## Engineering guarantees and limitations

- No fake adapters or simulated GPU operations.
- Unsupported backends/features return explicit errors.
- Public headers do not require Vulkan or Dawn headers.
- Buffer and device resources use RAII ownership.
- Vulkan host-visible buffers currently require compatible host-visible, host-coherent memory.
- Dawn host-visible mapping and staging buffers are explicitly unsupported in this iteration. Use GPU-only Dawn buffers.
- Dawn `clearBuffer` supports zero fill only. Non-zero fill is reported as unsupported rather than silently emulated.
- Command submission currently waits for completion and supports buffer copy/fill operations only.
- Texture views, texture copy/clear commands, surfaces/swapchains, render/compute pipelines, shader modules, asynchronous queue APIs, and backend conformance testing remain future work.

## Roadmap

1. Add Dawn staging buffers, asynchronous map/readback, and upload helpers.
2. Add texture resources and render/compute pipelines with WGSL/SPIR-V shader paths.
3. Add render passes, surfaces/swapchains, and backend-specific presentation.
4. Add asynchronous submission and richer synchronization primitives.
5. Add backend conformance, stress, and performance tests.
6. Stabilize the public API and publish package documentation.

## License

Apache-2.0. See LICENSE.
