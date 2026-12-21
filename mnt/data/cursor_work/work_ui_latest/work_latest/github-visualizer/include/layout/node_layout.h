
#pragma once

#include "graph/node.h"

#include <vector>

struct LayoutPoint {
    float x = 0.0f;
    float y = 0.0f;
};

struct EdgeRoutePoint {
    // Position expressed in the coordinate frame of the parent-child edge.
    // This keeps routed edges attached while endpoint nodes are animated.
    float along = 0.0f;
    float offset = 0.0f;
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

    // Optional perpendicular offset for routing this node's parent edge.
    // The renderer uses it as the bend of a quadratic Bezier curve.
    LayoutPoint edgeBend;
    bool hasEdgeBend = false;
    std::vector<EdgeRoutePoint> edgeRoute;

    // Distance from the repository generation.
    int depth = 0;

    bool visible = false;
};
