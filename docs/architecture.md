# Architecture and backend contract

## Public API
The public namespace is `gb`. Public types describe backend-neutral concepts and do not include Vulkan or Dawn headers. Backend selection is explicit.

## Native Vulkan path
The current Vulkan implementation:
1. Creates a Vulkan 1.3 instance.
2. Enumerates physical devices and reports adapter metadata.
3. Selects the requested adapter and a graphics-capable queue family.
4. Creates a logical device.
5. Creates buffers, selects a compatible memory type, allocates and binds memory.
6. Maps/unmaps host-visible coherent allocations.
7. Waits for the logical device to become idle.

The implementation also creates transient command pools, records validated buffer-copy operations, submits one-time command buffers to the graphics queue, and waits on a fence before returning. Command buffers retain referenced buffers so their resources remain alive until the command object is released. Submission is currently synchronous. Render/compute pipelines, shader modules, and general asynchronous queue management are not implemented. A created device, buffer, command buffer, and queue submission are real Vulkan objects, but this is not yet a complete rendering abstraction.

## Resource lifetime
A shared internal Vulkan context owns the instance and logical device. Device and buffer wrappers retain the context, so the Vulkan device outlives resources that depend on it. Buffer destruction releases the VkBuffer before freeing its bound VkDeviceMemory.

## Backend parity
Dawn is a planned backend, not a working implementation. The API must not pretend that Vulkan and WebGPU have identical capabilities or synchronization semantics. Capability differences will be explicit, and unsupported operations must return an error instead of being silently emulated.
