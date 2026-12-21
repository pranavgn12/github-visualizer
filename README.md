# GitHub Visualizer

A C++ / raylib WebAssembly application for exploring repository trees.

## Layout engine

The graph uses a recursive **Balloon Tree** layout rather than Sunburst or
concentric depth rings. The visible tree is laid out bottom-up using convex hulls
for each subtree, then the complete subtrees are packed into angular wedges around
their parents. Individual parent-to-child distances are calculated from the actual
subtree hull and its available wedge.

- Collapsed directories do not reserve space for hidden descendants.
- Expanded subtrees receive space according to their complete visible geometry.
- Top-level branches can use the full circle; nested branches reserve a rear
  corridor for their incoming edge.
- Sibling subtrees are ordered by size and interleaved to balance the overall shape.
- Parent-child edges remain straight.
- Expanding or collapsing a directory recalculates the visible-tree layout.

The layout engine is in `src/layout/radial_layout.cpp`; its main geometry settings
are in `include/layout/radial_layout.h`.

## Build

Run `./build.sh` with Emscripten and the bundled raylib WebAssembly library available.
