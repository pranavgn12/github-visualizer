
#pragma once

#include "graph/graph.h"
#include "layout/node_layout.h"

#include <unordered_map>

struct RadialLayoutConfig {
    float ringSpacing = 240.0f;

    float rootSize = 100.0f;

    float directoryWidth = 110.0f;
    float directoryHeight = 42.0f;

    float fileWidth = 90.0f;
    float fileHeight = 34.0f;

    float angularPadding = 0.035f;

    // World-space clearances used by the collision-aware ring optimizer.
    float nodeClearance = 22.0f;
    float edgeClearance = 7.0f;

    // Per-child adjustments are deliberately bounded so the tree stays compact.
    float maxEdgeLengthAdjustment = 72.0f;
    float maxEdgeAngularAdjustment = 0.48f;
};

class RadialLayout {
private:
    RadialLayoutConfig config;

    std::unordered_map<NodeId, NodeLayout> layouts;


public:
    explicit RadialLayout(
        const RadialLayoutConfig& config = {}
    );

    void Calculate(const Graph& graph);

    const NodeLayout* GetLayout(NodeId id) const;

    const std::unordered_map<NodeId, NodeLayout>&
    GetLayouts() const;

    void Clear();
};
