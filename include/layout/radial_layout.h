
#pragma once

#include "graph/graph.h"
#include "layout/node_layout.h"

#include <unordered_map>

struct RadialLayoutConfig {
    // Nominal radial scale used by local edge adjustment and curve limits.
    // Actual ring radii are calculated from node dimensions and occupancy.
    float ringSpacing = 240.0f;
    float minimumRingRadius = 80.0f;

    float rootSize = 100.0f;

    float directoryWidth = 110.0f;
    float directoryHeight = 42.0f;

    float fileWidth = 90.0f;
    float fileHeight = 34.0f;

    float angularPadding = 0.035f;

    // World-space clearances used by the collision-aware ring optimizer.
    float nodeClearance = 22.0f;
    float edgeClearance = 7.0f;

    // Local obstacle-avoidance adjustments remain small.
    float maxEdgeLengthAdjustment = 120.0f;
    float maxEdgeAngularAdjustment = 0.16f;

    // An expanded directory may lengthen only its own incoming branch edge.
    // The limit is relative to that edge's unexpanded/base length.
    float maxBranchEdgeStretchRatio = 1.6f;

    // Target half-angle used when estimating how far an expanded branch root
    // should move outward to give its descendants a useful working region.
    float targetBranchSubtreeHalfAngle = 0.62f;

    // Maximum correction allowed when neighbouring expanded branches need
    // more angular room than their current parent directions provide.
    float maxBranchGroupAngularShift = 0.15f;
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
