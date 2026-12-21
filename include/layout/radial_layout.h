
#pragma once

#include "graph/graph.h"
#include "layout/node_layout.h"
#include "layout/angular_allocator.h"

#include <unordered_map>

struct RadialLayoutConfig {
    float ringSpacing = 240.0f;

    float rootSize = 100.0f;

    float directoryWidth = 110.0f;
    float directoryHeight = 42.0f;

    float fileWidth = 90.0f;
    float fileHeight = 34.0f;

    float angularPadding = 0.035f;
};

class RadialLayout {
private:
    RadialLayoutConfig config;

    AngularAllocator angularAllocator;

    std::unordered_map<NodeId, NodeLayout> layouts;

    void PositionChildren(
        const Graph& graph,
        NodeId parentId,
        float angleStart,
        float angleEnd,
        int depth
    );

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
