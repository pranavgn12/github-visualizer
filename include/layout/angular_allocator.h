#pragma once

#include "graph/graph.h"

#include <vector>

struct AngularSector {
    NodeId nodeId;
    float start;
    float end;
};

class AngularAllocator {
public:
    std::vector<AngularSector> Allocate(
        const Graph& graph,
        NodeId parentId,
        float angleStart,
        float angleEnd,
        float angularPadding
    ) const;
};
