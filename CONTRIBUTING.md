# Contributing

Thanks for helping improve GraphicsBridge.

## Development setup
- Use a C++20 compiler and CMake 3.24 or newer.
- Build the core with Vulkan disabled for a dependency-light compile check.
- Install the Vulkan 1.3 SDK/loader and a Vulkan-capable driver to exercise the native backend.
- Run CTest before submitting changes.

## Contribution expectations
- Keep public headers independent of backend headers.
- Return explicit errors for invalid inputs and unsupported capabilities.
- Use RAII for every Vulkan handle and ensure child resources keep their device context alive.
- Add tests for new behavior and failure paths.
- Do not describe a backend feature as supported until it has a real implementation and test coverage.
- Keep changes focused and document platform-specific requirements.

## Suggested checks
```sh
cmake -S . -B build -DGB_ENABLE_VULKAN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
