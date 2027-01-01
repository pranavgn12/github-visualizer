# GitHub Repository Visualizer

An interactive, WebAssembly-powered visualizer for exploring the directory and file structure of public GitHub repositories.

Instead of browsing a repository as a conventional file tree, the project presents its structure as an interactive radial graph. Repository, directory, and file nodes are arranged spatially, making it possible to explore large hierarchies by zooming, panning, and expanding branches.

https://github.com/user-attachments/assets/8d4047e4-131a-49e6-b321-be395cbcce09


## Features

- **Radial repository layout** — directory and file nodes are arranged around their parent nodes in a hierarchical, radial layout.
- **Interactive expansion** — click a directory to expand or collapse its contents.
- **Smooth motion** — animated layout transitions and spring-based node movement make navigation feel fluid.
- **Infinite canvas navigation** — pan around the graph and zoom in or out to explore different levels of detail.
- **Repository management** — add public GitHub repositories by URL and switch between loaded repositories.
- **Direct GitHub navigation** — middle-click a node to open its corresponding repository, directory, or file page on GitHub in a new tab.
- **Touch support** — use touch gestures to pan, zoom, and interact with the graph.
- **WebAssembly build** — the C++ application is compiled to WebAssembly and runs in the browser.

## Tech Stack

- **C++20** — graph data structures, layout, interaction, and application logic.
- **[raylib](https://github.com/raysan5/raylib)** — rendering and input handling.
- **Emscripten** — compiles the C++ application to WebAssembly for the browser.
- **GitHub REST API** — retrieves public repository metadata and its Git tree.
- **HTML / JavaScript** — browser integration, GitHub API requests, and the WebAssembly runtime.

<img width="1536" height="1024" alt="GitHub Visualizer Build Pipeline" src="https://github.com/user-attachments/assets/666dfe20-d250-4c72-87ab-e8615c3adfef" />


## Getting Started

### Prerequisites

You need:

1. Git
2. The [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
3. A modern browser with WebAssembly and WebGL support
4. Python 3 (or another local HTTP server) to serve the generated files

The project already includes a **precompiled raylib WebAssembly static library** at:

```text
external/raylib/src/libraylib.web.a
```

It also includes raylib's `minshell.html` and the required `raylib.h` header. You do **not** need to compile raylib separately.

### 1. Clone the repository

```bash
git clone https://github.com/pranavgn12/github-visualizer.git
cd github-visualizer
```

### 2. Activate Emscripten

If you installed Emscripten using the official SDK, activate the environment before building.

For example, from the Emscripten SDK directory:

```bash
source ./emsdk_env.sh
```

If the SDK is installed elsewhere, use the corresponding path to `emsdk_env.sh`.

Verify that the compiler is available:

```bash
em++ --version
```

### 3. Build

Run the build script from the project root:

```bash
chmod +x build.sh
./build.sh
```

The script compiles the C++ source files with Emscripten, links the bundled raylib WebAssembly library, and packages the assets.

The generated browser application is placed in the `build/` directory:

```text
build/
├── index.html
├── index.js
├── index.wasm
└── index.data
```

### 4. Run locally

Serve the generated files over HTTP. From the project root, run:

```bash
python3 -m http.server 8000 --directory build
```

Then open:

```text
http://localhost:8000
```

Keep the server running while using the visualizer. Do not open `build/index.html` directly with a `file://` URL; the browser needs to load the WebAssembly and packaged asset files through HTTP.

## How to Use

| Action | Interaction |
| --- | --- |
| Expand or collapse a directory | Left-click the directory node |
| Collapse or expand the repository's top-level contents | Left-click the repository node |
| Pan the canvas | Left-click and drag an empty area |
| Move a repository graph | Left-click and drag a node |
| Zoom in or out | Scroll the mouse wheel |
| Open a node on GitHub | Middle-click the node |
| Add a repository | Use the **Add** control and enter a public GitHub repository URL |
| Switch repositories | Open the repository list and select a loaded repository |
| Remove a repository | Open the repository list and use its remove control |

On touch devices, drag to pan or move nodes, and use a two-finger gesture to pan and pinch-zoom.

## Loading GitHub Repositories

Enter a repository URL such as:

```text
https://github.com/owner/repository
```

The scheme and hostname are case-insensitive. URLs using `www.github.com`, `http://`, or the `github.com/owner/repository` shorthand are also accepted.

The visualizer uses the GitHub REST API to retrieve the repository's default branch and Git tree. It currently loads **public repositories**; authentication and private repository access are not implemented.

GitHub applies rate limits to unauthenticated API requests. If the limit is reached, wait until GitHub resets it and try again. Very large repository trees may also exceed the application's current request or entry limits.

## Project Structure

```text
github-visualizer/
├── assets/
│   └── fonts/                 # Quicksand font files used by the visualizer
├── build/                     # Generated browser build output
├── external/
│   └── raylib/
│       └── src/
│           ├── libraylib.web.a
│           ├── minshell.html
│           └── raylib.h
├── include/
│   ├── graph/                 # Graph, node, and repository declarations
│   ├── layout/                # Radial layout and node layout declarations
│   └── spatial/               # Quadtree declarations
├── src/
│   ├── graph/                 # Graph and repository data implementation
│   ├── layout/                # Radial layout implementation
│   ├── spatial/               # Spatial indexing implementation
│   └── main.cpp               # Application, rendering, browser and input integration
├── build.sh                   # Emscripten build script
└── generate_fonts.py          # Optional font-weight generation utility
```

## Notes

- The build script expects `em++` to be available in the current shell.
- The bundled raylib archive is already compiled for the WebAssembly target. The build script links it directly.
- The generated `build/` output can be recreated at any time by running `./build.sh`.
- Repository data is fetched in the browser from GitHub; an internet connection is required to load repositories.

## Acknowledgements

- [raylib](https://github.com/raysan5/raylib) for the graphics library.
- [Emscripten](https://emscripten.org/) for the C++ to WebAssembly toolchain.
- **Built with the help of ChatGPT.**
