# GraphEngine architecture

This document maps the diagrams in the StarEngine article to concrete engine
subsystems. A box named "Graph" in the article is a domain model with its own
vertex, edge and compilation rules; it is not merely an instance of one generic
DAG container.

## Graph concepts

The reusable graph layer supplies orthogonal capabilities:

- adjacency and bidirectional incidence
- named vertices
- ownership trees
- path and UUID indexes
- component-oriented property storage
- runtime-polymorphic vertex properties where a domain needs heterogeneous nodes

Domain graphs select and constrain these capabilities. For example, ownership
edges and reference edges are different relations and must not be conflated.

## Runtime composition

```text
Executor Graph (hardware topology and transfer/synchronization network)
    |
    +-- Content Graph (cooked objects and executor residency)
            |
            +-- Resource Graph (persistent resource state across submissions)
            +-- Value Graph (addressable GPU values)
            +-- Render Dependency Graph (offline pipeline template)
            +-- Render Queue Graph (scene ordering and RSG binding)
            +-- Render Graph (bound instance of the above)

Task Graph (dynamic, coarse per-frame orchestration)
    +-- Render Graph: shadows
    +-- Render Graph: scene
    +-- Render Graph: post-process
    +-- CPU tasks
```

`ExecutorGraph` and `ContentGraph` are implemented. `RenderGraph` currently
compiles pass/resource declarations into hazard dependencies, a schedule,
resource lifetimes and state barriers. Cross-graph state belongs in the future
`ResourceGraph`, not inside an individual render graph.

## Offline asset pipeline

```text
Shader Modules -> Shader Graph
                       |
Root Signature Graph <-+-> Shader Programs
        ^                      |
Render Queue Graph <-> Pipeline <- Material

Scene -> Prefab -> Material / Mesh -> Buffer / Texture
```

The arrows in the article distinguish hard links (UUID identity) from soft links
(path lookup). `ContentGraph` models both. The asset-side versions and cooking
from source assets into runtime content are not implemented yet.

Shader compilation is a separate compiler pipeline:

1. Shader modules declare typed inputs, outputs, attributes and source fragments.
2. Shader graph connects ports, including deterministic name-based auto-wiring.
3. Root signature graph groups programs by descriptor update frequency.
4. The compiler collects attributes, lays out constant buffers and descriptors,
   allocates registers and emits complete shader programs.

This pipeline must retain port types, stages, update frequencies and generated
source. Representing it as untyped dependency vertices would lose the design.

## Scene composition

Prefab composition follows a small USD-like layer model. Ownership paths live
inside each layer, while `sublayer` composes weaker layers and `reference` mounts
another layer below a prim. A future implementation needs deterministic opinion
strength and composition semantics; a parent pointer alone is insufficient.

## Implementation sequence

1. Cross-render-graph `ResourceGraph` and executor queue mapping.
2. Asset graph, content cooking and UUID/path reference validation.
3. Shader module/graph/RSG compiler pipeline.
4. USD-like prefab layers and scene composition.
5. Sender/receiver structured concurrency around task and I/O operations.
6. Rendering backend, editor inspection and scripting integration.
