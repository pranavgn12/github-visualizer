
#pragma once

#include "graph/node.h"

struct LayoutPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct NodeLayout {
    NodeId nodeId = 0;

    // Centre position in world coordinates.
    LayoutPoint center;

    // Node dimensions.
    float width = 0.0f;
    float height = 0.0f;

    // Angular sector owned by this node, in radians.
    float angleStart = 0.0f;
    float angleEnd = 0.0f;

    // Distance from the repository generation.
    int depth = 0;

    bool visible = false;
};
