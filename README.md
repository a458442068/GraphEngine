# GraphEngine

GraphEngine is a C++26 graph-oriented engine architecture based on the design in
`doc/starengine-article/article.md`. The implementation uses GCC reflection for
schema/component infrastructure and NVIDIA stdexec for structured asynchronous
work.

## Implemented foundation

- Stable index/generation vertex and edge handles
- Independent ownership, reference, dependency and transfer relations
- Name, path and UUID lookup with subtree reindexing
- Reflection-generated schemas, binary serialization and field-wise SoA pools
- Boost.Graph views for algorithms over an individual relation
- stdexec CPU/I/O schedulers and dynamic dependency task graphs
- stdexec GPU completion senders with structured stop and drain behavior
- Executor, Resource and offline Render Graph models
- Render pass culling, hazard dependencies, lifetimes, alias slots and barriers
- Asset/Content graphs, UUID hard links and path soft links
- Versioned, aligned and zstd-compressed cooked packages
- yyjson-backed reflected JSON serialization
- USD-style prefab sublayers, references and property overrides
- Shader module auto-wiring and root-signature descriptor layout
- Vulkan descriptor/pipeline layouts and synchronization2 barrier recording
- Vulkan descriptor pools, frequency sets and typed resource writes
- Vulkan timeline semaphore submission and Resource Graph timeline tracking
- Graphics/compute/transfer queue selection with cross-queue timeline waits
- Split queue-family ownership barriers and typed seven-pass PBR command plans
- Vendored Slang-to-SPIR-V compilation
- Vulkan compute and dynamic-rendering graphics pipelines from Slang SPIR-V
- Command recording for compute dispatch, indexed glTF draws and depth-only passes
- fastgltf scene import
- glTF vertex/index/image extraction with aligned staging upload batches
- VMA staging uploads for Vulkan vertex/index buffers and sampled images
- stb_image PNG/JPEG decoding
- Vulkan physical-device/queue enumeration
- Opt-in Khronos Validation Layer capture with lifecycle error assertions
- Vulkan Memory Allocator device allocator integration
- Compiled Render Graph lifetime realization with VMA alias-slot allocations
- SDL3 + Vulkan + Dear ImGui runtime target
- Engine editor panels for scene, asset, content, executor, render/resource and shader graphs
- Async file watching and incremental Cook dependency closure planning
- stdexec hot-reload execution for Cook, Shader and Graph handlers
- Transactional production Cook/Slang reload with immutable revision snapshots
- Reload diagnostics exposed through live editor snapshots
- Live editor snapshots sourced from engine domain graph instances
- Catch2 dependency integration tests

## Requirements

- GCC 16.1 or newer
- CMake 3.25 or newer and Ninja
- Vulkan SDK 1.4; MoltenVK on macOS
- Git submodules initialized recursively

stdexec, Boost, SDL3, Dear ImGui, Slang, VMA, fastgltf, simdjson, stb,
yyjson, zstd and Catch2 are built from the pinned Git submodules. Vulkan SDK,
Validation Layers and MoltenVK remain environment prerequisites.

The engine intentionally fails configuration without GCC C++26 reflection
revision `202603` and the `-freflection` flag.

## Build

```sh
git submodule update --init --recursive

cmake -S . -B build-gcc16 -G Ninja \
  -DCMAKE_CXX_COMPILER=g++-16 \
  -DCMAKE_BUILD_TYPE=Debug
cmake --build build-gcc16
ctest --test-dir build-gcc16 --output-on-failure
```

Build the SDL3/Vulkan/ImGui runtime:

```sh
cmake -S . -B build-runtime -G Ninja \
  -DCMAKE_CXX_COMPILER=g++-16 \
  -DGRAPH_ENGINE_BUILD_RUNTIME=ON
cmake --build build-runtime
./build-runtime/graph_engine_editor
```

On macOS, the runtime requires a graphical session with Metal available. The
Vulkan upload smoke target can be run independently with
`./build/graph_engine_vulkan_upload_smoke`; both Vulkan smoke executables require
the Khronos Validation Layer and fail on any validation error.

## Current boundary

The architecture/compiler foundation and dependency-backed platform integration
are in place. The editor target runs the vendored SDL3 + Vulkan + ImGui path and
replaces the upstream demo with GraphEngine inspection panels. Physical Render
Graph resources, Vulkan upload/descriptor/pipeline commands, typed PBR pass
orchestration, file-change driven production Cook/Slang reload execution and
live domain-graph editor snapshots are implemented. Complete PBR pass bodies,
format-specific graph reload compilers and language plugins remain subsequent
increments.
