
#include "layout/radial_layout.h"

#include <cmath>
#include <numbers>

RadialLayout::RadialLayout(const RadialLayoutConfig& config)
: config(config) {
}

void RadialLayout::Calculate(const Graph& graph) {
    layouts.clear();

    const GraphNode* root = graph.GetRoot();

    if (!root) {
        return;
    }

    // Repository is always positioned at the origin.
    NodeLayout rootLayout;

    rootLayout.nodeId = root->id;
    rootLayout.center = {0.0f, 0.0f};
    rootLayout.width = config.rootSize;
    rootLayout.height = config.rootSize;
    rootLayout.angleStart = 0.0f;
    rootLayout.angleEnd = 2.0f * std::numbers::pi_v<float>;
    rootLayout.depth = 0;
    rootLayout.visible = true;

    layouts[root->id] = rootLayout;

    // Position the repository's visible children.
    PositionChildren(
        graph,
        root->id,
        rootLayout.angleStart,
        rootLayout.angleEnd,
        1
    );
}

void RadialLayout::PositionChildren(
    const Graph& graph,
    NodeId parentId,
    float angleStart,
    float angleEnd,
    int depth
) {
    const GraphNode* parent = graph.GetNode(parentId);

    if (!parent || !parent->isExpanded) {
        return;
    }

    // Distance of this generation from the repository.
    const float radius =
    config.ringSpacing * static_cast<float>(depth);

    // Allocate angular sectors while accounting for
    // the dimensions of the nodes at this depth.
    auto sectors = angularAllocator.Allocate(
        graph,
        parentId,
        angleStart,
        angleEnd,
        config.angularPadding
    );

    for (const AngularSector& sector : sectors) {
        const GraphNode* node = graph.GetNode(sector.nodeId);

        if (!node) {
            continue;
        }

        const float centerAngle =
        (sector.start + sector.end) * 0.5f;

        NodeLayout layout;

        layout.nodeId = node->id;

        layout.center.x =
        radius * std::cos(centerAngle);

        layout.center.y =
        radius * std::sin(centerAngle);

        layout.angleStart = sector.start;
        layout.angleEnd = sector.end;

        layout.depth = depth;
        layout.visible = true;

        if (node->IsDirectory()) {
            layout.width = config.directoryWidth;
            layout.height = config.directoryHeight;
        }
        else {
            layout.width = config.fileWidth;
            layout.height = config.fileHeight;
        }

        layouts[node->id] = layout;

        // Recursively position children only when
        // their parent directory is expanded.
        if (node->IsDirectory() && node->isExpanded) {
            PositionChildren(
                graph,
                node->id,
                sector.start,
                sector.end,
                depth + 1
            );
        }
    }
}

const NodeLayout* RadialLayout::GetLayout(NodeId id) const {
    auto it = layouts.find(id);

    if (it == layouts.end()) {
        return nullptr;
    }

    return &it->second;
}

const std::unordered_map<NodeId, NodeLayout>&
RadialLayout::GetLayouts() const {
    return layouts;
}

void RadialLayout::Clear() {
    layouts.clear();
}
