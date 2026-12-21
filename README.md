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

## Loading a GitHub repository

When the app starts, it automatically preloads
`https://github.com/pranavgn12/github-visualizer` as the default repository.
The Add Repository popup shows that URL while it is loading. When adding another
repository, entering a public GitHub URL loads that repository; leaving the URL
field empty loads the default repository. The visualizer loads public
repositories without requiring a GitHub login. It reads the repository's
default branch and fetches its Git tree through the GitHub REST API, then
creates the graph locally in WebAssembly.

- Repository metadata: `GET /repos/{owner}/{repo}`
- File tree: `GET /repos/{owner}/{repo}/git/trees/{branch}?recursive=1`
- If GitHub marks a recursive tree as truncated, the client falls back to
  fetching individual tree objects with a request ceiling.
- Private repositories are not supported without authentication.
- Unauthenticated GitHub REST API requests are limited to 60 per hour per
  originating IP address. Large repositories may require additional requests.

The app does not embed or request a personal access token. The graph reflects
the repository's default branch at the time it is loaded; reload it to fetch
new changes from GitHub.
