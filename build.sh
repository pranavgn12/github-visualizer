
#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"



RAYLIB_DIR="$ROOT_DIR/external/raylib"
RAYLIB_LIB="$RAYLIB_DIR/src/libraylib.web.a"
RAYLIB_INCLUDE="$RAYLIB_DIR/src"

OUTPUT_DIR="$ROOT_DIR/build"

# Source files
SOURCES=(
    "$ROOT_DIR/src/main.cpp"

    "$ROOT_DIR/src/graph/node.cpp"
    "$ROOT_DIR/src/graph/graph.cpp"
    "$ROOT_DIR/src/graph/repository.cpp"
    "$ROOT_DIR/src/layout/radial_layout.cpp"
    "$ROOT_DIR/src/layout/angular_allocator.cpp"
    "$ROOT_DIR/src/spatial/quadtree.cpp"
)

mkdir -p "$OUTPUT_DIR"

# Verify dependencies
if ! command -v em++ &> /dev/null; then
    echo "Error: em++ not found. Activate your Emscripten environment."
    exit 1
fi

if [[ ! -f "$RAYLIB_LIB" ]]; then
    echo "Error: raylib library not found:"
    echo "$RAYLIB_LIB"
    exit 1
fi

if [[ ! -f "$RAYLIB_DIR/src/minshell.html" ]]; then
    echo "Error: raylib minshell.html not found."
    exit 1
fi

echo "Building GitHub Visualizer for WebAssembly..."

em++ \
    "${SOURCES[@]}" \
    "$RAYLIB_LIB" \
    -I"$ROOT_DIR/include" \
    -I"$RAYLIB_INCLUDE" \
    -DPLATFORM_WEB \
    -std=c++20 \
    -O2 \
    -s USE_GLFW=3 \
    -s ALLOW_MEMORY_GROWTH=1 \
    -s ASSERTIONS=1 \
    --shell-file "$RAYLIB_DIR/src/minshell.html" \
    --preload-file "$ROOT_DIR/assets@/assets" \
    -o "$OUTPUT_DIR/index.html"

echo
echo "Build successful!"
echo "Output directory: $OUTPUT_DIR"
