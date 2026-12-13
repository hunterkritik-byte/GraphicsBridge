# GraphicsBridge
**One API. Multiple graphics backends. Cross-platform GPU infrastructure.**

GraphicsBridge is a C++20 graphics hardware abstraction library. It provides an explicit API for GPU adapter discovery, device creation, and resource management.

> **Status:** early development. The core API is being established. Native Vulkan support is under active implementation; Dawn/WebGPU is planned and is not currently available. This is not yet a production-ready renderer.

## Current implementation
- C++20 public API and typed error results.
- Explicit Vulkan and Dawn backend identifiers.
- Optional native Vulkan 1.3 target, enabled when a compatible SDK is found.
- Core unit tests.
- Unsupported backends return an explicit unsupported-feature error. No simulated GPU or fake adapter is substituted.

## Build
Requirements: CMake 3.24+, C++20 compiler. Vulkan 1.3 SDK/loader is required for the Vulkan target.

Core build without Vulkan:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Build with Vulkan when the SDK is installed:
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Engineering rules
- No silent feature emulation.
- Backend-specific details stay out of public headers.
- Resource ownership uses RAII.
- Feature and usage validation occurs before backend calls.
- CI claims reflect actual test results; hardware-specific behavior is not claimed without verification.

## Roadmap
1. Core API and CI.
2. Native Vulkan adapter/device and buffer lifecycle.
3. Real Dawn/WebGPU adapter/device and resource lifecycle.
4. Command recording and submission.
5. Cross-backend conformance and examples.
6. Diagnostics, packaging, API stability, and production hardening.

## License
Apache-2.0. See LICENSE.
