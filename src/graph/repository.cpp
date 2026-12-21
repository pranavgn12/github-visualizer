
#include "graph/repository.h"

Graph CreateDummyRepository() {
    Graph graph;

    const std::string owner = "demo-user";
    const std::string repo = "project-atlas";

    const std::string baseUrl =
        "https://github.com/" + owner + "/" + repo;

    // Create the repository root.
    NodeId root = graph.AddNode(
        0,
        NodeType::Repository,
        repo,
        "",
        baseUrl
    );

    // The repository's immediate children should be visible.
    graph.SetExpanded(root, true);

    // Helper functions for creating directories and files.
    auto addDirectory = [&](NodeId parent,
                            const std::string& name,
                            const std::string& parentPath) {
        std::string path = parentPath.empty()
            ? name
            : parentPath + "/" + name;

        return graph.AddNode(
            parent,
            NodeType::Directory,
            name,
            path,
            baseUrl + "/tree/main/" + path
        );
    };

    auto addFile = [&](NodeId parent,
                       const std::string& name,
                       const std::string& parentPath) {
        std::string path = parentPath.empty()
            ? name
            : parentPath + "/" + name;

        return graph.AddNode(
            parent,
            NodeType::File,
            name,
            path,
            baseUrl + "/blob/main/" + path
        );
    };

    // --------------------------------------------------
    // src/
    // --------------------------------------------------

    NodeId src = addDirectory(root, "src", "");

    NodeId core = addDirectory(src, "core", "src");
    addFile(core, "application.cpp", "src/core");
    addFile(core, "config.cpp", "src/core");
    addFile(core, "logger.cpp", "src/core");
    addFile(core, "state.cpp", "src/core");

    NodeId graphDir = addDirectory(src, "graph", "src");
    addFile(graphDir, "graph.cpp", "src/graph");
    addFile(graphDir, "node.cpp", "src/graph");
    addFile(graphDir, "edge.cpp", "src/graph");
    addFile(graphDir, "repository.cpp", "src/graph");

    NodeId rendering = addDirectory(src, "rendering", "src");
    addFile(rendering, "renderer.cpp", "src/rendering");
    addFile(rendering, "node_renderer.cpp", "src/rendering");
    addFile(rendering, "edge_renderer.cpp", "src/rendering");
    addFile(rendering, "text_renderer.cpp", "src/rendering");
    addFile(rendering, "background.cpp", "src/rendering");

    NodeId interaction = addDirectory(src, "interaction", "src");
    addFile(interaction, "mouse.cpp", "src/interaction");
    addFile(interaction, "keyboard.cpp", "src/interaction");
    addFile(interaction, "selection.cpp", "src/interaction");

    NodeId navigation = addDirectory(src, "navigation", "src");
    addFile(navigation, "camera.cpp", "src/navigation");
    addFile(navigation, "focus.cpp", "src/navigation");
    addFile(navigation, "lod.cpp", "src/navigation");

    addFile(src, "main.cpp", "src");

    // --------------------------------------------------
    // include/
    // --------------------------------------------------

    NodeId includeDir = addDirectory(root, "include", "");

    NodeId includeCore = addDirectory(
        includeDir, "core", "include"
    );
    addFile(includeCore, "application.h", "include/core");
    addFile(includeCore, "config.h", "include/core");
    addFile(includeCore, "state.h", "include/core");

    NodeId includeGraph = addDirectory(
        includeDir, "graph", "include"
    );
    addFile(includeGraph, "graph.h", "include/graph");
    addFile(includeGraph, "node.h", "include/graph");
    addFile(includeGraph, "repository.h", "include/graph");

    NodeId includeRendering = addDirectory(
        includeDir, "rendering", "include"
    );
    addFile(includeRendering, "renderer.h", "include/rendering");
    addFile(includeRendering, "node_renderer.h", "include/rendering");

    // --------------------------------------------------
    // web/
    // --------------------------------------------------

    NodeId web = addDirectory(root, "web", "");

    NodeId js = addDirectory(web, "js", "web");

    NodeId github = addDirectory(js, "github", "web/js");
    addFile(github, "api.js", "web/js/github");
    addFile(github, "contents.js", "web/js/github");
    addFile(github, "commits.js", "web/js/github");
    addFile(github, "contributors.js", "web/js/github");
    addFile(github, "pull-request.js", "web/js/github");

    NodeId webNavigation = addDirectory(
        js, "navigation", "web/js"
    );
    addFile(webNavigation, "history.js", "web/js/navigation");
    addFile(webNavigation, "url.js", "web/js/navigation");

    addFile(js, "main.js", "web/js");

    NodeId css = addDirectory(web, "css", "web");
    addFile(css, "style.css", "web/css");
    addFile(css, "theme.css", "web/css");

    // --------------------------------------------------
    // tests/
    // --------------------------------------------------

    NodeId tests = addDirectory(root, "tests", "");

    NodeId unitTests = addDirectory(tests, "unit", "tests");
    addFile(unitTests, "graph_test.cpp", "tests/unit");
    addFile(unitTests, "node_test.cpp", "tests/unit");
    addFile(unitTests, "layout_test.cpp", "tests/unit");

    NodeId integrationTests = addDirectory(
        tests, "integration", "tests"
    );
    addFile(integrationTests, "repository_test.cpp",
            "tests/integration");
    addFile(integrationTests, "navigation_test.cpp",
            "tests/integration");

    // --------------------------------------------------
    // assets/
    // --------------------------------------------------

    NodeId assets = addDirectory(root, "assets", "");

    NodeId fonts = addDirectory(assets, "fonts", "assets");
    addFile(fonts, "Quicksand-400.ttf", "assets/fonts");
    addFile(fonts, "Quicksand-500.ttf", "assets/fonts");
    addFile(fonts, "Quicksand-600.ttf", "assets/fonts");
    addFile(fonts, "Quicksand-700.ttf", "assets/fonts");

    NodeId icons = addDirectory(assets, "icons", "assets");
    addFile(icons, "folder.svg", "assets/icons");
    addFile(icons, "file.svg", "assets/icons");
    addFile(icons, "github.svg", "assets/icons");

    NodeId textures = addDirectory(
        assets, "textures", "assets"
    );
    addFile(textures, "noise.png", "assets/textures");
    addFile(textures, "background.png", "assets/textures");

    // --------------------------------------------------
    // Configuration and root-level files
    // --------------------------------------------------

    NodeId config = addDirectory(root, "config", "");
    addFile(config, "development.json", "config");
    addFile(config, "production.json", "config");
    addFile(config, "keybindings.json", "config");

    addFile(root, "README.md", "");
    addFile(root, "LICENSE", "");
    addFile(root, ".gitignore", "");
    addFile(root, "build.sh", "");
    addFile(root, "package.json", "");
    addFile(root, "package-lock.json", "");

    return graph;
}
