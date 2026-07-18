# Implementation status

## Complete and tested

- GCC 16.1 C++26 reflection toolchain enforcement
- Stable graph handles, independent relation types, UUID/path indexes and reflected SoA pools
- Boost.Graph relation views
- Reflection schema and version-checked binary serialization
- stdexec CPU/I/O schedulers and dependency task graph execution
- stdexec structured GPU completion service with stop/drain semantics
- Executor, Resource and Render Graph models
- Render Graph culling, hazards, lifetimes, alias slots, state and queue barriers
- Standard Shadow/Depth/Forward/Sky/ToneMapping/ImGui/Present graph template
- Asset and Content graphs
- Versioned, aligned, zstd-compressed Cook package
- yyjson-backed reflected JSON serialization
- Prefab sublayer/reference/override composition
- Shader module auto-wiring and root-signature binding allocation
- Vulkan descriptor set/pipeline layout generation from Root Signature Graph output
- Vulkan descriptor pool/set allocation and typed buffer/image/sampler writes
- Vulkan synchronization2 buffer/image barrier recording from compiled Render Graph barriers
- Vulkan timeline semaphore submit/wait adapter and explicit Resource Graph timeline updates
- Dedicated graphics/compute/transfer selection with shared queue synchronization
- Cross-queue timeline semaphore waits/signals and Render Graph final-state recording
- Queue-family ownership release/acquire barriers and typed seven-pass PBR command planning
- Real Slang to SPIR-V compilation from the pinned submodule
- Vulkan compute and dynamic-rendering graphics pipeline creation from Slang SPIR-V
- Real compute dispatch, indexed offscreen draw and depth-only pass recording/submission
- Real fastgltf parsing using a GCC-built simdjson submodule
- glTF mesh accessor conversion, image decoding and aligned CPU staging batches
- Vulkan VMA staging, buffer/image copy recording and timeline-backed submission
- stb_image PNG/JPEG decoding
- Vulkan device/queue enumeration implementation
- Validation Layer/debug messenger capture with zero-error device-lifecycle smoke checks
- Vulkan Memory Allocator device allocator wrapper
- Render Graph physical resource planning and VMA alias-slot realization
- SDL3 + Vulkan + Dear ImGui runtime target compilation
- Engine ImGui panels replacing the upstream demo window
- Async file snapshot watcher and incremental Cook dependency closure
- stdexec I/O-to-CPU hot-reload execution with Cook/Shader/Graph handlers
- Transactional Cook package and Slang SPIR-V hot reload from one source revision
- Failed reload retention of previous immutable artifacts with editor diagnostics
- Live editor snapshots sourced from Asset/Content/Executor/Render/Resource/Shader/RSG graphs
- macOS SDL3/MoltenVK/ImGui editor window and frame-loop smoke validation
- Catch2 tests covering the vendored dependency integrations

All non-system dependencies are now present and built from Git submodules. The
Vulkan SDK, Validation Layers and MoltenVK are the only platform-installed
dependencies.

## Remaining for the visual vertical slice

- Vulkan pass bodies for forward PBR lighting, sky, tone mapping, ImGui and present
- Format-specific Shader/Render/Root Signature Graph reload compilers
- Linux Vulkan runtime validation

The Vulkan probe and upload/render/compute smoke executables have been validated
outside the sandbox on macOS MoltenVK/Metal with zero Khronos Validation Layer
errors. The upload completed through real graphics and compute queue timeline
semaphores. The windowed editor has also completed a graphical-session smoke;
its upstream SDL Vulkan bootstrap is not yet connected to this validation collector.
