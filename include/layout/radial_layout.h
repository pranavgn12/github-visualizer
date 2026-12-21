#pragma once

#include "graph/graph.h"
#include "layout/node_layout.h"

#include <unordered_map>

// Configuration for the recursive Balloon Tree layout. Each visible subtree
// is enclosed by a convex hull and packed into a wedge around its parent.
struct RadialLayoutConfig {
    float rootSize = 100.0f;
    float directoryWidth = 110.0f;
    float directoryHeight = 42.0f;
    float fileWidth = 90.0f;
    float fileHeight = 34.0f;

    // Children of the repository can use the full circle. Nested directories
    // reserve a rear corridor for their incoming edge and fan forward.
    float rootChildWedgeDegrees = 360.0f;
    float nestedChildWedgeDegrees = 300.0f;
    float wedgePaddingRadians = 0.025f;
    float nodeClearance = 22.0f;
};

class RadialLayout {
private:
    RadialLayoutConfig config;
    std::unordered_map<NodeId, NodeLayout> layouts;

public:
    explicit RadialLayout(const RadialLayoutConfig& config = {});
    void Calculate(const Graph& graph);
    const NodeLayout* GetLayout(NodeId id) const;
    const std::unordered_map<NodeId, NodeLayout>& GetLayouts() const;
    void Clear();
};
