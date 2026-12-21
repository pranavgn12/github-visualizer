#include "layout/radial_layout.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

namespace {
constexpr float TwoPi = 2.0f * std::numbers::pi_v<float>;
constexpr float Epsilon = 1.0e-4f;

float NormalizeAngle(float angle) {
    angle = std::fmod(angle, TwoPi);
    if (angle < 0.0f) angle += TwoPi;
    return angle;
}

float WrapSignedAngle(float angle) {
    while (angle <= -std::numbers::pi_v<float>) angle += TwoPi;
    while (angle > std::numbers::pi_v<float>) angle -= TwoPi;
    return angle;
}

float Distance(LayoutPoint a, LayoutPoint b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

LayoutPoint PolarPoint(float radius, float angle) {
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

float GetNodeBoundRadius(const GraphNode& node, float width, float height) {
    // A circle enclosing the complete rendered shape gives a conservative,
    // inexpensive collision test for both rounded rectangles and the root.
    if (node.IsRepository()) return width * 0.5f;
    return 0.5f * std::hypot(width, height);
}

void GetNodeDimensions(const GraphNode& node,
                       const RadialLayoutConfig& config,
                       float& width,
                       float& height) {
    if (node.IsRepository()) {
        width = config.rootSize;
        height = config.rootSize;
    } else if (node.IsDirectory()) {
        width = config.directoryWidth;
        height = config.directoryHeight;
    } else {
        width = config.fileWidth;
        height = config.fileHeight;
    }
}

float HalfAngularExtent(float boundRadius, float ringRadius) {
    if (ringRadius <= Epsilon) return std::numbers::pi_v<float> * 0.5f;
    const float ratio = std::clamp(boundRadius / ringRadius, 0.0f, 0.995f);
    return std::asin(ratio);
}

float RequiredPairAngle(float firstRadius,
                        float secondRadius,
                        float clearance,
                        float ringRadius) {
    const float denominator = std::max(2.0f * ringRadius, Epsilon);
    const float ratio = std::clamp(
        (firstRadius + secondRadius + clearance) / denominator,
        0.0f,
        0.995f
    );
    return 2.0f * std::asin(ratio);
}

bool SegmentHitsCircle(LayoutPoint from,
                       LayoutPoint to,
                       LayoutPoint obstacle,
                       float obstacleRadius,
                       float clearance) {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float lengthSquared = dx * dx + dy * dy;
    if (lengthSquared <= Epsilon) return false;

    const float t = std::clamp(
        ((obstacle.x - from.x) * dx + (obstacle.y - from.y) * dy) / lengthSquared,
        0.0f,
        1.0f
    );

    // Ignore the tiny portions visually hidden by the source and destination
    // nodes themselves. The edge is drawn behind both endpoint shapes.
    if (t <= 0.025f || t >= 0.999f) return false;

    const LayoutPoint closest{from.x + t * dx, from.y + t * dy};
    return Distance(closest, obstacle) < obstacleRadius + clearance;
}

struct ChildSpec {
    NodeId id = 0;
    float width = 0.0f;
    float height = 0.0f;
    float boundRadius = 0.0f;
    float halfAngle = 0.0f;
    float subtreeHalfAngle = 0.0f;

    // The subtree footprint is used to decide whether this directory itself
    // should move outward. Descendants do not reserve angular space on this
    // ring; they are packed together on their own ring in the next pass.
    float subtreeHalfArc = 0.0f;
    bool hasExpandedSubtree = false;

    // Per-node radial placement. Collapsed nodes use baseRadius. Expanded
    // branch roots may use a longer, but strictly bounded, incoming edge.
    float baseRadius = 0.0f;
    float layoutRadius = 0.0f;
    float localOffset = 0.0f;
};

struct ExpandedParent {
    NodeId id = 0;
    LayoutPoint center;
    float radialDistance = 0.0f;
    float boundRadius = 0.0f;
    float targetCenterAngle = 0.0f;
    std::vector<ChildSpec> children;
    float leftExtent = 0.0f;
    float rightExtent = 0.0f;
    float packedCenterAngle = 0.0f;
};

struct ChildPlacement {
    NodeId id = 0;
    NodeId parentId = 0;
    float width = 0.0f;
    float height = 0.0f;
    float boundRadius = 0.0f;
    float baseAngle = 0.0f;
    float minimumRadius = 0.0f;
    float baseRadius = 0.0f;
    float defaultEdgeLength = 0.0f;
    float maxEdgeLength = 0.0f;
    bool hasExpandedSubtree = false;
    float angle = 0.0f;
    float radius = 0.0f;
    LayoutPoint center;
};

float EstimateSubtreeHalfArc(
    const Graph& graph,
    NodeId nodeId,
    int depth,
    const RadialLayoutConfig& config,
    float nodeClearance,
    std::unordered_map<NodeId, float>& memo,
    int recursionDepth = 0) {
    const auto cached = memo.find(nodeId);
    if (cached != memo.end()) return cached->second;

    const GraphNode* node = graph.GetNode(nodeId);
    if (!node) return 0.0f;

    float width = 0.0f;
    float height = 0.0f;
    GetNodeDimensions(*node, config, width, height);
    const float radius = std::max(
        config.minimumRingRadius,
        config.ringSpacing * static_cast<float>(std::max(1, depth))
    );
    const float ownHalfArc = HalfAngularExtent(
        GetNodeBoundRadius(*node, width, height), radius
    ) * radius;

    if (!node->isExpanded || node->children.empty() || recursionDepth > 128) {
        memo[nodeId] = ownHalfArc;
        return ownHalfArc;
    }

    const float childRingRadius = std::max(
        config.minimumRingRadius,
        config.ringSpacing * static_cast<float>(std::max(1, depth + 1))
    );
    // Recursive estimates are expressed as arc lengths on the child's ring.
    // Convert them back to this node's ring before combining sibling branches;
    // otherwise deep trees would accumulate linear distance across generations
    // and force the root ring to grow far more than necessary.
    const float childToParentScale = radius / childRingRadius;
    float childrenHalfArc = 0.0f;
    std::size_t validChildren = 0;
    for (NodeId childId : node->children) {
        if (!graph.GetNode(childId)) continue;
        childrenHalfArc += EstimateSubtreeHalfArc(
            graph, childId, depth + 1, config, nodeClearance, memo, recursionDepth + 1
        ) * childToParentScale;
        ++validChildren;
    }
    if (validChildren > 1)
        childrenHalfArc += std::max(nodeClearance, 18.0f) * childToParentScale *
            static_cast<float>(validChildren - 1) * 0.5f;

    // Store the footprint as world-space arc length, not a fixed angle. The
    // caller converts it at the actual ring radius, allowing larger rings to
    // naturally reduce the angular demand instead of exploding to huge radii.
    const float result = std::max(ownHalfArc, childrenHalfArc * 1.08f);
    memo[nodeId] = result;
    return result;
}

float MaximumRadiusOnRay(LayoutPoint parentCenter, float angle, float maxDistance) {
    if (maxDistance <= 0.0f) return 0.0f;

    const float ux = std::cos(angle);
    const float uy = std::sin(angle);
    const float projection = parentCenter.x * ux + parentCenter.y * uy;
    const float parentSquared = parentCenter.x * parentCenter.x +
        parentCenter.y * parentCenter.y;
    const float discriminant = projection * projection -
        (parentSquared - maxDistance * maxDistance);

    if (discriminant < 0.0f) return 0.0f;
    return std::max(0.0f, projection + std::sqrt(discriminant));
}

float CalculateRequiredGroupAngle(ExpandedParent& group,
                                  float ringRadius,
                                  float nodeClearance,
                                  float groupClearance,
                                  const RadialLayoutConfig& config) {
    if (group.children.empty()) {
        group.leftExtent = group.rightExtent = 0.0f;
        return 0.0f;
    }

    const float stretchRatio = std::max(1.0f, config.maxBranchEdgeStretchRatio);
    const float targetHalfAngle = std::clamp(
        config.targetBranchSubtreeHalfAngle, 0.20f, 1.10f
    );
    const float targetSin = std::max(std::sin(targetHalfAngle), 0.10f);

    // Iterate because moving an expanded child outward changes its own angular
    // footprint, which in turn changes the offset needed between its siblings.
    // IMPORTANT: rebuild offsets from zero on every pass. The previous version
    // reused the offsets from the preceding pass and added the same sibling gaps
    // again, multiplying the branch span on each iteration. That made a modest
    // six-child branch fan across most of the circle and scattered descendants
    // into unrelated branches.
    for (int pass = 0; pass < 3; ++pass) {
        for (ChildSpec& child : group.children) {
            child.baseRadius = std::max(
                ringRadius,
                group.radialDistance + group.boundRadius + child.boundRadius + nodeClearance
            );

            const float childAngle = group.targetCenterAngle + child.localOffset;
            const float defaultEdgeLength = Distance(
                group.center, PolarPoint(child.baseRadius, childAngle)
            );

            child.layoutRadius = child.baseRadius;
            if (child.hasExpandedSubtree) {
                const float edgeLimit = defaultEdgeLength * stretchRatio;
                const float maximumRadius = MaximumRadiusOnRay(
                    group.center, childAngle, edgeLimit
                );
                const float requiredRadius = child.subtreeHalfArc / targetSin;
                if (maximumRadius >= child.baseRadius) {
                    child.layoutRadius = std::clamp(
                        std::max(child.baseRadius, requiredRadius),
                        child.baseRadius,
                        maximumRadius
                    );
                }
            }

            child.halfAngle = HalfAngularExtent(
                child.boundRadius, std::max(child.layoutRadius, Epsilon)
            );
            // An expanded directory reserves a little angular room for its
            // complete descendant fan on this ring. Without this reservation,
            // an adjacent sibling (for example src/main.js beside
            // src/navigation/) can sit directly in the outgoing edge corridor
            // of the expanded branch. The multiplier compensates for the
            // conservative nominal-depth arc estimate and keeps the reserve
            // modest; the actual descendants are still packed on their ring.
            child.subtreeHalfAngle = child.halfAngle;
            if (child.hasExpandedSubtree) {
                const float estimatedHalfAngle = std::atan2(
                    child.subtreeHalfArc * 1.25f,
                    std::max(child.layoutRadius, Epsilon)
                );
                child.subtreeHalfAngle = std::max(
                    child.halfAngle, estimatedHalfAngle
                );
            }
        }

        // Reserve the estimated subtree envelope around expanded child nodes,
        // so an adjacent collapsed sibling cannot occupy the outgoing branch
        // corridor. The descendants themselves are still positioned on their
        // own ring in the next breadth-first pass.
        // Rebuild offsets from zero rather than accumulating them from the
        // previous pass. The radii above intentionally used the previous
        // pass's angles so expanded-node edge limits can converge with their
        // final fan positions.
        for (ChildSpec& child : group.children)
            child.localOffset = 0.0f;
        for (std::size_t i = 1; i < group.children.size(); ++i) {
            const ChildSpec& previous = group.children[i - 1];
            ChildSpec& current = group.children[i];
            const float conservativeRadius = std::max(
                Epsilon, std::min(previous.layoutRadius, current.layoutRadius)
            );
            const float physicalGap = RequiredPairAngle(
                previous.boundRadius,
                current.boundRadius,
                nodeClearance,
                conservativeRadius
            );
            const float extraGapAngle = 2.0f * std::asin(std::clamp(
                groupClearance / (2.0f * conservativeRadius), 0.0f, 0.995f
            ));
            current.localOffset = previous.localOffset + std::max(
                physicalGap,
                previous.subtreeHalfAngle + current.subtreeHalfAngle + extraGapAngle
            );
        }
    }

    const float centreSpread = group.children.back().localOffset;
    const float leftBoundary = -group.children.front().subtreeHalfAngle;
    const float rightBoundary = centreSpread + group.children.back().subtreeHalfAngle;
    const float centreShift = 0.5f * (leftBoundary + rightBoundary);

    for (ChildSpec& child : group.children)
        child.localOffset -= centreShift;

    group.leftExtent = group.children.front().subtreeHalfAngle + centreShift;
    group.rightExtent = group.children.back().subtreeHalfAngle + centreSpread - centreShift;
    return group.leftExtent + group.rightExtent;
}

float CalculateGroupBoundaryGap(const ExpandedParent& first,
                                const ExpandedParent& second,
                                float groupClearance) {
    if (first.children.empty() || second.children.empty()) return 0.0f;
    const ChildSpec& firstEdge = first.children.back();
    const ChildSpec& secondEdge = second.children.front();
    const float conservativeRadius = std::max(
        Epsilon, std::min(firstEdge.layoutRadius, secondEdge.layoutRadius)
    );
    return 2.0f * std::asin(std::clamp(
        groupClearance / (2.0f * conservativeRadius), 0.0f, 0.995f
    ));
}

float CalculateTotalRequiredAngle(std::vector<ExpandedParent>& groups,
                                  float ringRadius,
                                  float nodeClearance,
                                  float groupClearance,
                                  const RadialLayoutConfig& config) {
    float total = 0.0f;
    for (ExpandedParent& group : groups) {
        total += CalculateRequiredGroupAngle(
            group, ringRadius, nodeClearance, groupClearance, config
        );
    }

    if (!groups.empty()) {
        // Gaps are measured at the actual child-ring radius, not the small
        // global search floor. Using ringRadius here (often 80) made a 28-unit
        // clearance consume an enormous angle even when the children were 500+
        // units from the origin. That unnecessarily fanned branches across the
        // screen and was the source of the scattered layouts.
        for (std::size_t i = 0; i < groups.size(); ++i) {
            const std::size_t next = (i + 1) % groups.size();
            total += CalculateGroupBoundaryGap(
                groups[i], groups[next], groupClearance
            );
        }
    }
    return total;
}

struct GroupPackingResult {
    std::vector<float> centers;
    float maximumDeviation = 0.0f;
    float weightedSquaredDeviation = 0.0f;
};

GroupPackingResult CalculatePackedGroupAngles(
    const std::vector<ExpandedParent>& groups,
    float groupClearance) {
    GroupPackingResult result;
    const std::size_t count = groups.size();
    result.centers.resize(count, 0.0f);
    if (count == 0) return result;
    if (count == 1) {
        result.centers[0] = NormalizeAngle(groups[0].targetCenterAngle);
        return result;
    }

    std::vector<float> minimumGaps(count, 0.0f);
    std::vector<float> naturalGaps(count, 0.0f);
    float totalDeficit = 0.0f;
    float totalSurplus = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t next = (i + 1) % count;
        minimumGaps[i] = groups[i].rightExtent + groups[next].leftExtent +
            CalculateGroupBoundaryGap(groups[i], groups[next], groupClearance);
        naturalGaps[i] = NormalizeAngle(
            groups[next].targetCenterAngle - groups[i].targetCenterAngle
        );
        if (naturalGaps[i] < minimumGaps[i])
            totalDeficit += minimumGaps[i] - naturalGaps[i];
        else
            totalSurplus += naturalGaps[i] - minimumGaps[i];
    }

    // The caller grows the ring until the requested gaps fit. Keep this helper
    // numerically stable if it is called at a radius that is still too small.
    const float reduction = totalSurplus > Epsilon
        ? std::clamp(totalDeficit / totalSurplus, 0.0f, 1.0f)
        : 0.0f;

    std::vector<float> actualGaps(count, 0.0f);
    for (std::size_t i = 0; i < count; ++i) {
        actualGaps[i] = naturalGaps[i] < minimumGaps[i]
            ? minimumGaps[i]
            : naturalGaps[i] - (naturalGaps[i] - minimumGaps[i]) * reduction;
    }

    float bestCost = std::numeric_limits<float>::infinity();
    float bestMaximumDeviation = std::numeric_limits<float>::infinity();
    std::vector<float> bestCenters(count, 0.0f);

    // Try every circular anchor to avoid an arbitrary seam and select the
    // arrangement that moves the parent-centered child groups the least.
    for (std::size_t anchor = 0; anchor < count; ++anchor) {
        std::vector<float> candidate(count, 0.0f);
        candidate[anchor] = groups[anchor].targetCenterAngle;
        for (std::size_t step = 1; step < count; ++step) {
            const std::size_t previous = (anchor + step - 1) % count;
            const std::size_t current = (anchor + step) % count;
            candidate[current] = candidate[previous] + actualGaps[previous];
        }

        float cost = 0.0f;
        float maximumDeviation = 0.0f;
        for (std::size_t i = 0; i < count; ++i) {
            const float deviation = WrapSignedAngle(
                candidate[i] - groups[i].targetCenterAngle
            );
            const float absoluteDeviation = std::fabs(deviation);
            const float weight = 1.0f + std::sqrt(
                static_cast<float>(groups[i].children.size())
            );
            cost += deviation * deviation * weight;
            maximumDeviation = std::max(maximumDeviation, absoluteDeviation);
        }

        if (cost < bestCost) {
            bestCost = cost;
            bestMaximumDeviation = maximumDeviation;
            bestCenters = std::move(candidate);
        }
    }

    result.centers.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        result.centers[i] = NormalizeAngle(bestCenters[i]);
    result.maximumDeviation = bestMaximumDeviation;
    result.weightedSquaredDeviation = bestCost;
    return result;
}

bool CirclesOverlap(LayoutPoint first,
                    float firstRadius,
                    LayoutPoint second,
                    float secondRadius,
                    float clearance) {
    return Distance(first, second) < firstRadius + secondRadius + clearance;
}

LayoutPoint QuadraticPoint(LayoutPoint start, LayoutPoint control,
                           LayoutPoint end, float t) {
    const float inverse = 1.0f - t;
    const float a = inverse * inverse;
    const float b = 2.0f * inverse * t;
    const float c = t * t;
    return {a * start.x + b * control.x + c * end.x,
            a * start.y + b * control.y + c * end.y};
}

struct CurveScore {
    int hitCount = 0;
    float penetration = 0.0f;
};

CurveScore ScoreEdgeCurve(LayoutPoint start,
                          LayoutPoint end,
                          LayoutPoint control,
                          NodeId parentId,
                          NodeId childId,
                          const Graph& graph,
                          const std::unordered_map<NodeId, NodeLayout>& layouts,
                          float edgeClearance) {
    CurveScore score;
    const LayoutPoint midpoint{(start.x + end.x) * 0.5f,
                                (start.y + end.y) * 0.5f};
    const bool isStraight = Distance(control, midpoint) < 0.01f;
    const float dx = end.x - start.x;
    const float dy = end.y - start.y;
    const float lengthSquared = dx * dx + dy * dy;
    const float curveLengthEstimate = Distance(start, control) + Distance(control, end);
    const int steps = std::clamp(static_cast<int>(std::ceil(curveLengthEstimate / 6.0f)), 32, 192);

    for (const auto& [id, layout] : layouts) {
        if (id == parentId || id == childId || !layout.visible) continue;
        const GraphNode* obstacle = graph.GetNode(id);
        if (!obstacle) continue;
        const float obstacleRadius = GetNodeBoundRadius(*obstacle, layout.width, layout.height);
        const float requiredClearance = obstacleRadius + edgeClearance + 5.0f;
        bool hit = false;
        float deepestPenetration = 0.0f;

        if (isStraight) {
            const float t = lengthSquared > Epsilon
                ? std::clamp(((layout.center.x - start.x) * dx +
                              (layout.center.y - start.y) * dy) / lengthSquared, 0.025f, 0.999f)
                : 0.0f;
            const LayoutPoint closest{start.x + t * dx, start.y + t * dy};
            const float distance = Distance(closest, layout.center);
            if (t > 0.025f && t < 0.999f && distance < requiredClearance) {
                hit = true;
                deepestPenetration = requiredClearance - distance;
            }
        } else {
            // The endpoint node shapes cover the first and last few percent of
            // the edge. Everything else must pass outside every unrelated node.
            for (int sample = 2; sample < steps - 1; ++sample) {
                const float t = static_cast<float>(sample) / static_cast<float>(steps);
                const LayoutPoint point = QuadraticPoint(start, control, end, t);
                const float distance = Distance(point, layout.center);
                if (distance < requiredClearance) {
                    hit = true;
                    deepestPenetration = std::max(deepestPenetration, requiredClearance - distance);
                }
            }
        }

        if (hit) {
            ++score.hitCount;
            score.penetration += deepestPenetration;
        }
    }
    return score;
}

LayoutPoint FindEdgeBend(LayoutPoint start,
                         LayoutPoint end,
                         NodeId parentId,
                         NodeId childId,
                         const Graph& graph,
                         const std::unordered_map<NodeId, NodeLayout>& layouts,
                         float edgeClearance,
                         float ringSpacing) {
    const float dx = end.x - start.x;
    const float dy = end.y - start.y;
    const float length = std::hypot(dx, dy);
    if (length <= Epsilon) return {};

    const LayoutPoint normal{-dy / length, dx / length};
    const LayoutPoint midpoint{(start.x + end.x) * 0.5f,
                               (start.y + end.y) * 0.5f};
    const CurveScore straightScore = ScoreEdgeCurve(
        start, end, midpoint, parentId, childId, graph, layouts, edgeClearance
    );
    if (straightScore.hitCount == 0) return {};

    // Prefer a broad, outward-facing curve. Independent shortest-path waypoint
    // routes can zig-zag from obstacle to obstacle; one restrained quadratic
    // curve gives the whole branch a much more coherent visual direction.
    const float midpointRadius = std::hypot(midpoint.x, midpoint.y);
    const LayoutPoint outward = midpointRadius > Epsilon
        ? LayoutPoint{midpoint.x / midpointRadius, midpoint.y / midpointRadius}
        : LayoutPoint{0.0f, -1.0f};

    // Never allow a single edge to make an enormous detour. If more room is
    // needed, radial growth and ancestor spacing should provide it instead.
    const float maxBend = std::min({150.0f, ringSpacing * 0.55f, length * 0.24f});
    if (maxBend < 8.0f) return {};

    CurveScore bestScore = straightScore;
    LayoutPoint bestBend{};
    float bestCost = std::numeric_limits<float>::infinity();
    const float outwardSign =
        (normal.x * outward.x + normal.y * outward.y) >= 0.0f ? 1.0f : -1.0f;

    for (float magnitude = 12.0f; magnitude <= maxBend + Epsilon; magnitude += 12.0f) {
        for (float sign : {outwardSign, -outwardSign}) {
            const LayoutPoint bend{normal.x * magnitude * sign,
                                   normal.y * magnitude * sign};
            const LayoutPoint control{midpoint.x + bend.x, midpoint.y + bend.y};
            const CurveScore score = ScoreEdgeCurve(
                start, end, control, parentId, childId, graph, layouts, edgeClearance
            );

            // Outward curves are preferred to keep adjacent edges following a
            // common broad arc. A small bend is preferred over a dramatic one.
            const float outwardAlignment = bend.x * outward.x + bend.y * outward.y;
            const float inwardPenalty = outwardAlignment < 0.0f
                ? -outwardAlignment * 0.35f
                : 0.0f;
            const float cost = static_cast<float>(score.hitCount) * 1000000.0f +
                score.penetration * 10000.0f + magnitude * magnitude + inwardPenalty;

            if (cost < bestCost) {
                bestCost = cost;
                bestScore = score;
                bestBend = bend;
            }
            if (score.hitCount == 0) return bend;
        }
    }

    // Keep the least-obstructed modest curve if no completely clear quadratic
    // exists. Do not fall back to a long multi-waypoint polyline.
    return bestScore.hitCount < straightScore.hitCount ? bestBend : LayoutPoint{};
}

} // namespace

RadialLayout::RadialLayout(const RadialLayoutConfig& config)
: config(config) {
}

void RadialLayout::Calculate(const Graph& graph) {
    layouts.clear();

    const GraphNode* root = graph.GetRoot();
    if (!root) return;

    NodeLayout rootLayout;
    rootLayout.nodeId = root->id;
    rootLayout.center = {0.0f, 0.0f};
    rootLayout.width = config.rootSize;
    rootLayout.height = config.rootSize;
    rootLayout.angleStart = 0.0f;
    rootLayout.angleEnd = TwoPi;
    rootLayout.depth = 0;
    rootLayout.visible = true;
    layouts[root->id] = rootLayout;

    // Subtree footprints are used for local, branch-specific radial growth.
    // We intentionally do not build a global radial-demand envelope: one
    // expanded directory must not push every sibling onto a larger ring.
    // Compute branch footprints once for this expansion state. These values
    // let each ancestor reserve room for the full descendant branch, so sibling
    // subtrees on the same ring are arranged together instead of colliding later.
    std::unordered_map<NodeId, float> subtreeHalfAngleMemo;
    subtreeHalfAngleMemo.reserve(256);

    std::vector<NodeId> parents{root->id};
    int depth = 1;

    while (!parents.empty()) {
        // Every previously placed visible node is considered as an obstacle.
        // Branch-specific radial growth means different depths can occupy
        // overlapping radial bands, so restricting checks to depth-1 is unsafe.

        std::vector<ExpandedParent> groups;
        groups.reserve(parents.size());
        std::size_t totalChildren = 0;

        for (NodeId parentId : parents) {
            const GraphNode* parent = graph.GetNode(parentId);
            const NodeLayout* parentLayout = GetLayout(parentId);
            if (!parent || !parentLayout || !parent->isExpanded || parent->children.empty())
                continue;

            ExpandedParent group;
            group.id = parentId;
            group.center = parentLayout->center;
            group.radialDistance = std::hypot(
                parentLayout->center.x, parentLayout->center.y
            );
            group.boundRadius = GetNodeBoundRadius(
                *parent, parentLayout->width, parentLayout->height
            );
            group.targetCenterAngle = (parentId == root->id)
                ? 0.0f
                : NormalizeAngle(std::atan2(parentLayout->center.y, parentLayout->center.x));
            group.children.reserve(parent->children.size());

            for (NodeId childId : parent->children) {
                const GraphNode* child = graph.GetNode(childId);
                if (!child) continue;

                ChildSpec spec;
                spec.id = childId;
                GetNodeDimensions(*child, config, spec.width, spec.height);
                spec.boundRadius = GetNodeBoundRadius(*child, spec.width, spec.height);
                spec.hasExpandedSubtree = child->IsDirectory() &&
                    child->isExpanded && !child->children.empty();
                spec.subtreeHalfArc = spec.hasExpandedSubtree
                    ? EstimateSubtreeHalfArc(
                        graph, childId, depth, config, config.nodeClearance,
                        subtreeHalfAngleMemo
                    )
                    : 0.0f;
                group.children.push_back(spec);
            }

            if (!group.children.empty()) {
                totalChildren += group.children.size();
                groups.push_back(std::move(group));
            }
        }

        if (groups.empty()) break;

        std::sort(groups.begin(), groups.end(), [](const ExpandedParent& a, const ExpandedParent& b) {
            if (a.targetCenterAngle == b.targetCenterAngle) return a.id < b.id;
            return a.targetCenterAngle < b.targetCenterAngle;
        });

        // A small numerical guard avoids exact-tangent circles flickering into
        // overlaps after float rounding and animation interpolation.
        const float nodeGap = std::max(0.0f, config.nodeClearance) + 0.5f;
        const float groupGap = std::max(nodeGap, 28.0f);

        // Base rings remain compact and are sized from the visible nodes that
        // actually occupy them. Each expanded child can independently move
        // outward from its own parent; that local growth is handled per node.
        // Start from a compact geometric floor rather than multiplying a
        // fixed ringSpacing by depth. The actual radius is derived below from
        // node dimensions, clearances and the number of visible children.
        // Each parent-child pair also contributes its own minimum separation
        // in CalculateRequiredGroupAngle, so deeper rings remain collision-safe.
        float ringRadius = std::max(1.0f, config.minimumRingRadius);

        // Find the smallest ring radius that can contain every child group.
        // A binary search is more predictable than repeatedly inflating the ring.
        if (groups.size() > 1 || totalChildren > 1) {
            const float maximumGroupShift = std::max(
                0.0f, config.maxBranchGroupAngularShift
            );
            auto ringFits = [&](float candidateRadius) {
                const float required = CalculateTotalRequiredAngle(
                    groups, candidateRadius, nodeGap, groupGap, config
                );
                if (required > TwoPi) return false;
                const GroupPackingResult packed = CalculatePackedGroupAngles(
                    groups, groupGap
                );
                return packed.maximumDeviation <= maximumGroupShift + Epsilon;
            };

            float high = ringRadius;
            while (!ringFits(high) && high < 1.0e7f)
                high *= 1.20f;

            float low = ringRadius;
            for (int iteration = 0; iteration < 48; ++iteration) {
                const float middle = 0.5f * (low + high);
                if (!ringFits(middle))
                    low = middle;
                else
                    high = middle;
            }
            ringRadius = high;
        }

        // Recalculate group extents at the final radius before packing them.
        CalculateTotalRequiredAngle(groups, ringRadius, nodeGap, groupGap, config);

        const std::size_t groupCount = groups.size();
        const GroupPackingResult packedGroups = CalculatePackedGroupAngles(
            groups, groupGap
        );
        for (std::size_t i = 0; i < groupCount; ++i)
            groups[i].packedCenterAngle = packedGroups.centers[i];

        std::vector<ChildPlacement> placements;
        placements.reserve(totalChildren);
        std::vector<NodeId> nextParents;

        for (const ExpandedParent& group : groups) {
            const GraphNode* parent = graph.GetNode(group.id);
            const NodeLayout* parentLayout = GetLayout(group.id);
            if (!parent || !parentLayout) continue;

            for (const ChildSpec& child : group.children) {
                ChildPlacement placement;
                placement.id = child.id;
                placement.parentId = group.id;
                placement.width = child.width;
                placement.height = child.height;
                placement.boundRadius = child.boundRadius;
                placement.baseAngle = NormalizeAngle(group.packedCenterAngle + child.localOffset);
                placement.minimumRadius = child.baseRadius;
                placement.baseRadius = child.layoutRadius;
                placement.hasExpandedSubtree = child.hasExpandedSubtree;
                placement.angle = placement.baseAngle;
                placement.radius = placement.baseRadius;
                placement.center = PolarPoint(placement.baseRadius, placement.baseAngle);

                const NodeLayout* parentLayout = GetLayout(group.id);
                if (parentLayout) {
                    const float baseEdgeLength = Distance(
                        parentLayout->center,
                        PolarPoint(child.baseRadius, placement.baseAngle)
                    );
                    placement.defaultEdgeLength = baseEdgeLength;
                    placement.maxEdgeLength = child.hasExpandedSubtree
                        ? baseEdgeLength * std::max(1.0f, config.maxBranchEdgeStretchRatio)
                        : std::numeric_limits<float>::infinity();

                    // Reapply the exact edge cap using the final, packed angle.
                    // Group packing may rotate a branch slightly from its
                    // original direction, changing the maximum radial reach.
                    if (child.hasExpandedSubtree) {
                        const float maximumRadius = MaximumRadiusOnRay(
                            parentLayout->center,
                            placement.baseAngle,
                            placement.maxEdgeLength
                        );
                        if (maximumRadius >= placement.minimumRadius) {
                            placement.baseRadius = std::clamp(
                                placement.baseRadius,
                                placement.minimumRadius,
                                maximumRadius
                            );
                        } else {
                            placement.baseRadius = placement.minimumRadius;
                        }
                        placement.radius = placement.baseRadius;
                        placement.center = PolarPoint(placement.baseRadius, placement.baseAngle);
                    }
                }
                placements.push_back(placement);

                const GraphNode* childNode = graph.GetNode(child.id);
                if (childNode && childNode->IsDirectory() && childNode->isExpanded &&
                    !childNode->children.empty()) {
                    nextParents.push_back(child.id);
                }
            }
        }

        // Individual edge-length tuning. First try to make each edge close to
        // the natural radial ring spacing, then search small angular/radial
        // alternatives only when the straight edge would pass through a node.
        const float maxRadialAdjustment = std::max(
            24.0f,
            std::min(config.maxEdgeLengthAdjustment, config.ringSpacing * 0.35f)
        );
        const std::array<float, 21> angleOffsets = {
            0.0f,
            -0.03f, 0.03f, -0.06f, 0.06f,
            -0.10f, 0.10f, -0.15f, 0.15f,
            -0.20f, 0.20f, -0.27f, 0.27f,
            -0.35f, 0.35f, -0.42f, 0.42f,
            -0.48f, 0.48f, -0.55f, 0.55f
        };
        const std::array<float, 7> radiusOffsets = {
            0.0f, -24.0f, 24.0f, -48.0f, 48.0f, -72.0f, 72.0f
        };

        std::vector<LayoutPoint> chosenCenters(placements.size());
        std::vector<bool> chosen(placements.size(), false);

        for (std::size_t index = 0; index < placements.size(); ++index) {
            ChildPlacement& placement = placements[index];
            const NodeLayout* parentLayout = GetLayout(placement.parentId);
            const GraphNode* parentNode = graph.GetNode(placement.parentId);
            if (!parentLayout || !parentNode) continue;

            const LayoutPoint parentCenter = parentLayout->center;
            const float targetEdgeLength = Distance(parentCenter, placement.center);
            const float preferredRadius = placement.baseRadius;

            auto countEdgeHits = [&](LayoutPoint candidate,
                                     std::size_t peerLimit,
                                     bool useChosenPeers) {
                int hits = 0;
                // Any already placed visible node is an obstacle, not only
                // the immediately preceding ring. Branch-specific radial
                // growth means different depths can occupy overlapping radial
                // bands, so checking just depth-1 misses real edge crossings.
                for (const auto& [obstacleId, obstacleLayout] : layouts) {
                    if (obstacleId == placement.parentId || !obstacleLayout.visible)
                        continue;
                    const GraphNode* obstacleNode = graph.GetNode(obstacleId);
                    if (!obstacleNode) continue;
                    const float obstacleRadius = GetNodeBoundRadius(
                        *obstacleNode, obstacleLayout.width, obstacleLayout.height
                    );
                    if (SegmentHitsCircle(parentCenter, candidate, obstacleLayout.center,
                                          obstacleRadius, config.edgeClearance)) {
                        ++hits;
                    }
                }

                for (std::size_t peer = 0; peer < placements.size(); ++peer) {
                    if (peer == index) continue;
                    const LayoutPoint peerCenter = (useChosenPeers && peer < peerLimit && chosen[peer])
                        ? chosenCenters[peer]
                        : placements[peer].center;
                    if (SegmentHitsCircle(parentCenter, candidate, peerCenter,
                                          placements[peer].boundRadius, config.edgeClearance)) {
                        ++hits;
                    }
                }
                return hits;
            };

            auto overlapsAnyNode = [&](LayoutPoint candidate,
                                       std::size_t peerLimit,
                                       bool useChosenPeers) {
                // Compare against the complete visible ancestor scene. This
                // is important when a branch edge is lengthened independently:
                // a node can now collide with a grandparent ring, not just its
                // direct parent's ring.
                for (const auto& [obstacleId, obstacleLayout] : layouts) {
                    if (obstacleId == placement.parentId || !obstacleLayout.visible)
                        continue;
                    const GraphNode* obstacleNode = graph.GetNode(obstacleId);
                    if (!obstacleNode) continue;
                    const float obstacleRadius = GetNodeBoundRadius(
                        *obstacleNode, obstacleLayout.width, obstacleLayout.height
                    );
                    if (CirclesOverlap(candidate, placement.boundRadius,
                                       obstacleLayout.center, obstacleRadius, nodeGap)) {
                        return true;
                    }
                }
                for (std::size_t peer = 0; peer < placements.size(); ++peer) {
                    if (peer == index) continue;
                    const LayoutPoint peerCenter = (useChosenPeers && peer < peerLimit && chosen[peer])
                        ? chosenCenters[peer]
                        : placements[peer].center;
                    if (CirclesOverlap(candidate, placement.boundRadius,
                                       peerCenter, placements[peer].boundRadius, nodeGap)) {
                        return true;
                    }
                }
                return false;
            };

            struct Candidate {
                float angle = 0.0f;
                float radius = 0.0f;
                LayoutPoint center;
                float cost = std::numeric_limits<float>::infinity();
                int edgeHits = std::numeric_limits<int>::max();
                bool valid = false;
            };

            Candidate best;
            auto evaluateCandidate = [&](float angle, float radius) {
                Candidate candidate;
                candidate.angle = NormalizeAngle(angle);
                candidate.radius = std::clamp(
                    radius,
                    placement.minimumRadius,
                    placement.baseRadius + maxRadialAdjustment
                );
                candidate.center = PolarPoint(candidate.radius, candidate.angle);

                if (placement.hasExpandedSubtree &&
                    Distance(parentCenter, candidate.center) > placement.maxEdgeLength + 0.01f) {
                    return candidate;
                }
                if (overlapsAnyNode(candidate.center, index, true)) return candidate;

                candidate.edgeHits = countEdgeHits(candidate.center, index, true);
                const float angleChange = WrapSignedAngle(candidate.angle - placement.baseAngle);
                const float radialChange = candidate.radius - preferredRadius;
                const float edgeLength = Distance(parentCenter, candidate.center);
                const float edgeChange = edgeLength - targetEdgeLength;

                // Strongly prefer keeping children aligned with their parent.
                // Small radial changes are cheaper than large angular swings.
                candidate.cost = angleChange * angleChange * 1500.0f +
                    radialChange * radialChange * 0.0025f +
                    edgeChange * edgeChange * 0.0015f +
                    static_cast<float>(candidate.edgeHits) * 100000.0f;
                candidate.valid = true;
                return candidate;
            };

            best = evaluateCandidate(placement.baseAngle, preferredRadius);
            // Preserve the compact, evenly packed ring for collapsed nodes.
            // Only an expanded branch root is allowed to change its incoming
            // edge to improve a clear line; ordinary edges use the gentle curve
            // fallback instead of pushing unrelated collapsed nodes outward.
            if (!best.valid || best.edgeHits > 0) {
                for (float angleOffset : angleOffsets) {
                    if (std::fabs(angleOffset) > config.maxEdgeAngularAdjustment + Epsilon)
                        continue;
                    for (float radiusOffset : radiusOffsets) {
                        const float candidateAngle = placement.baseAngle + angleOffset;
                        const float candidateRadius = std::clamp(
                            preferredRadius + radiusOffset,
                            placement.minimumRadius,
                            placement.baseRadius + maxRadialAdjustment
                        );
                        Candidate candidate = evaluateCandidate(candidateAngle, candidateRadius);
                        if (!candidate.valid) continue;
                        if (!best.valid || candidate.cost < best.cost) best = candidate;
                    }
                }
            }

            // The precomputed branch-specific position is the deterministic
            // fallback. It already respects the incoming-edge stretch cap.
            if (!best.valid) {
                best.angle = placement.baseAngle;
                best.radius = placement.baseRadius;
                best.center = PolarPoint(placement.baseRadius, placement.baseAngle);
            }

            placement.angle = best.angle;
            placement.radius = best.radius;
            placement.center = best.center;
            chosenCenters[index] = placement.center;
            chosen[index] = true;
        }

        for (const ChildPlacement& placement : placements) {
            const GraphNode* child = graph.GetNode(placement.id);
            if (!child) continue;

            NodeLayout layout;
            layout.nodeId = child->id;
            layout.center = placement.center;
            layout.width = placement.width;
            layout.height = placement.height;
            layout.angleStart = placement.angle - HalfAngularExtent(
                placement.boundRadius, std::max(placement.radius, Epsilon)
            );
            layout.angleEnd = placement.angle + HalfAngularExtent(
                placement.boundRadius, std::max(placement.radius, Epsilon)
            );
            layout.depth = depth;
            layout.visible = true;
            layouts[child->id] = layout;
        }

        // Check the complete visible scene, not only the two adjacent rings.
        // If a straight connection crosses any unrelated node, store the
        // smallest quadratic bend that clears the obstruction.
        for (const ChildPlacement& placement : placements) {
            NodeLayout* childLayout = nullptr;
            auto childIt = layouts.find(placement.id);
            if (childIt != layouts.end()) childLayout = &childIt->second;
            const NodeLayout* parentLayout = GetLayout(placement.parentId);
            if (!childLayout || !parentLayout) continue;

            childLayout->edgeBend = FindEdgeBend(
                parentLayout->center,
                childLayout->center,
                placement.parentId,
                placement.id,
                graph,
                layouts,
                config.edgeClearance,
                config.ringSpacing
            );
            const LayoutPoint midpoint{
                (parentLayout->center.x + childLayout->center.x) * 0.5f,
                (parentLayout->center.y + childLayout->center.y) * 0.5f
            };
            const LayoutPoint control{
                midpoint.x + childLayout->edgeBend.x,
                midpoint.y + childLayout->edgeBend.y
            };
            const CurveScore bendScore = ScoreEdgeCurve(
                parentLayout->center, childLayout->center, control,
                placement.parentId, placement.id, graph, layouts, config.edgeClearance
            );
            childLayout->hasEdgeBend =
                std::fabs(childLayout->edgeBend.x) + std::fabs(childLayout->edgeBend.y) > 0.5f &&
                bendScore.hitCount == 0;

            // Keep edge geometry to a single smooth quadratic. Multi-waypoint
            // visibility routes tended to produce sharp direction changes and
            // visually strange bends. The layout's radial growth should make
            // room first; this curve is only a restrained local fallback.
            childLayout->edgeRoute.clear();
        }

        parents = std::move(nextParents);
        ++depth;
    }
}

const NodeLayout* RadialLayout::GetLayout(NodeId id) const {
    auto it = layouts.find(id);
    return it == layouts.end() ? nullptr : &it->second;
}

const std::unordered_map<NodeId, NodeLayout>& RadialLayout::GetLayouts() const {
    return layouts;
}

void RadialLayout::Clear() {
    layouts.clear();
}
