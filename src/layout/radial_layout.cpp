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
    // Angular half-width reserved for this node and its expanded descendants.
    // This makes ancestor-ring packing aware of the footprint of whole branches.
    float subtreeHalfArc = 0.0f;
    float subtreeHalfAngle = 0.0f; // converted at the current ring radius
    float localOffset = 0.0f;
};

struct ExpandedParent {
    NodeId id = 0;
    float targetCenterAngle = 0.0f;
    std::vector<ChildSpec> children;
    float leftExtent = 0.0f;
    float rightExtent = 0.0f;
    float packedCenterAngle = 0.0f;
};

struct RingObstacle {
    NodeId id = 0;
    LayoutPoint center;
    float boundRadius = 0.0f;
};

struct ChildPlacement {
    NodeId id = 0;
    NodeId parentId = 0;
    float width = 0.0f;
    float height = 0.0f;
    float boundRadius = 0.0f;
    float baseAngle = 0.0f;
    float baseRadius = 0.0f;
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
    const float radius = std::max(80.0f, config.ringSpacing * static_cast<float>(std::max(1, depth)));
    const float ownHalfArc = HalfAngularExtent(
        GetNodeBoundRadius(*node, width, height), radius
    ) * radius;

    if (!node->isExpanded || node->children.empty() || recursionDepth > 128) {
        memo[nodeId] = ownHalfArc;
        return ownHalfArc;
    }

    const float childRingRadius = std::max(
        80.0f, config.ringSpacing * static_cast<float>(std::max(1, depth + 1))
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

float CalculateRequiredGroupAngle(ExpandedParent& group,
                                  float ringRadius,
                                  float nodeClearance,
                                  float groupClearance) {
    if (group.children.empty()) {
        group.leftExtent = group.rightExtent = 0.0f;
        return 0.0f;
    }

    const float gapAngle = 2.0f * std::asin(std::clamp(
        groupClearance / (2.0f * ringRadius), 0.0f, 0.995f
    ));
    for (ChildSpec& child : group.children) {
        child.halfAngle = HalfAngularExtent(child.boundRadius, ringRadius);
        const float subtreeAngle = std::asin(std::clamp(
            child.subtreeHalfArc / std::max(ringRadius, Epsilon), 0.0f, 0.995f
        ));
        child.subtreeHalfAngle = std::max(subtreeAngle, child.halfAngle);
    }

    group.children.front().localOffset = 0.0f;
    for (std::size_t i = 1; i < group.children.size(); ++i) {
        const ChildSpec& previous = group.children[i - 1];
        ChildSpec& current = group.children[i];
        const float physicalGap = RequiredPairAngle(
            previous.boundRadius, current.boundRadius, nodeClearance, ringRadius
        );
        const float branchGap = previous.subtreeHalfAngle +
            current.subtreeHalfAngle + gapAngle;
        current.localOffset = previous.localOffset + std::max(physicalGap, branchGap);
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

float CalculateTotalRequiredAngle(std::vector<ExpandedParent>& groups,
                                  float ringRadius,
                                  float nodeClearance,
                                  float groupClearance) {
    float total = 0.0f;
    for (ExpandedParent& group : groups)
        total += CalculateRequiredGroupAngle(group, ringRadius, nodeClearance, groupClearance);

    if (groups.size() > 1) {
        const float groupGapAngle = 2.0f * std::asin(std::clamp(
            groupClearance / (2.0f * ringRadius), 0.0f, 0.995f
        ));
        total += groupGapAngle * static_cast<float>(groups.size());
    }
    return total;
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

    // Precompute a radial growth envelope from the currently expanded tree.
    // Dense deep rings can therefore request extra room from their ancestors
    // before positions are committed, instead of forcing the deepest edges to
    // become excessively long or the edge router to create large bends.
    std::vector<float> radialDemand(1, 0.0f);
    std::vector<NodeId> demandParents{root->id};
    int demandDepth = 1;
    const float demandGap = std::max(0.0f, config.nodeClearance);
    while (!demandParents.empty()) {
        float occupiedCircumference = 0.0f;
        std::vector<NodeId> nextDemandParents;

        for (NodeId parentId : demandParents) {
            const GraphNode* parent = graph.GetNode(parentId);
            if (!parent || !parent->isExpanded) continue;

            for (NodeId childId : parent->children) {
                const GraphNode* child = graph.GetNode(childId);
                if (!child) continue;

                float width = 0.0f;
                float height = 0.0f;
                GetNodeDimensions(*child, config, width, height);
                const float bound = GetNodeBoundRadius(*child, width, height);
                occupiedCircumference += 2.0f * bound + demandGap;

                if (child->IsDirectory() && child->isExpanded && !child->children.empty())
                    nextDemandParents.push_back(childId);
            }
        }

        if (occupiedCircumference > 0.0f) {
            if (radialDemand.size() <= static_cast<std::size_t>(demandDepth))
                radialDemand.resize(static_cast<std::size_t>(demandDepth) + 1, 0.0f);
            // A small reserve accounts for angular packing inefficiency and
            // keeps the final ring from sitting exactly at the collision limit.
            radialDemand[demandDepth] = occupiedCircumference / TwoPi * 1.20f;
        }

        demandParents = std::move(nextDemandParents);
        ++demandDepth;
    }

    // Propagate deep-ring demand outward. Each ancestor absorbs part of the
    // required radial growth, producing longer, straighter parent-child edges
    // over several generations instead of one abrupt jump near the leaves.
    for (std::size_t d = radialDemand.size(); d-- > 2;) {
        const float preferredRadialStep = std::max(48.0f, config.ringSpacing * 0.82f);
        radialDemand[d - 1] = std::max(
            radialDemand[d - 1], radialDemand[d] - preferredRadialStep
        );
    }

    // Compute branch footprints once for this expansion state. These values
    // let each ancestor reserve room for the full descendant branch, so sibling
    // subtrees on the same ring are arranged together instead of colliding later.
    std::unordered_map<NodeId, float> subtreeHalfAngleMemo;
    subtreeHalfAngleMemo.reserve(256);

    std::vector<NodeId> parents{root->id};
    int depth = 1;

    while (!parents.empty()) {
        // All visible nodes on the current parent ring are obstacles, including
        // collapsed directories that are not participating as expanded parents.
        std::vector<RingObstacle> previousRing;
        previousRing.reserve(parents.size() * 2 + 1);
        float maxParentRadius = 0.0f;
        float maxParentBound = 0.0f;

        for (const auto& [id, layout] : layouts) {
            if (!layout.visible || layout.depth != depth - 1) continue;
            const GraphNode* node = graph.GetNode(id);
            if (!node) continue;
            const float bound = GetNodeBoundRadius(*node, layout.width, layout.height);
            previousRing.push_back({id, layout.center, bound});
            maxParentRadius = std::max(maxParentRadius,
                std::hypot(layout.center.x, layout.center.y));
            maxParentBound = std::max(maxParentBound, bound);
        }

        std::vector<ExpandedParent> groups;
        groups.reserve(parents.size());
        std::size_t totalChildren = 0;
        float maxChildBound = 0.0f;

        for (NodeId parentId : parents) {
            const GraphNode* parent = graph.GetNode(parentId);
            const NodeLayout* parentLayout = GetLayout(parentId);
            if (!parent || !parentLayout || !parent->isExpanded || parent->children.empty())
                continue;

            ExpandedParent group;
            group.id = parentId;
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
                spec.subtreeHalfArc = EstimateSubtreeHalfArc(
                    graph, childId, depth, config, config.nodeClearance, subtreeHalfAngleMemo
                );
                maxChildBound = std::max(maxChildBound, spec.boundRadius);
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

        const float nodeGap = std::max(0.0f, config.nodeClearance);
        const float groupGap = std::max(nodeGap, 28.0f);
        const float minimumRadialClearance = maxParentBound + maxChildBound + nodeGap;
        const float minimumChildRadius = maxParentRadius + minimumRadialClearance;
        const float propagatedDemand = depth < static_cast<int>(radialDemand.size())
            ? radialDemand[static_cast<std::size_t>(depth)]
            : 0.0f;
        float ringRadius = std::max({
            config.ringSpacing * static_cast<float>(depth),
            minimumChildRadius,
            propagatedDemand
        });

        // Find the smallest ring radius that can contain every child group.
        // A binary search is more predictable than repeatedly inflating the ring.
        if (groups.size() > 1 || totalChildren > 1) {
            float high = ringRadius;
            while (CalculateTotalRequiredAngle(groups, high, nodeGap, groupGap) > TwoPi && high < 1.0e7f)
                high *= 1.25f;

            float low = ringRadius;
            for (int iteration = 0; iteration < 48; ++iteration) {
                const float middle = 0.5f * (low + high);
                if (CalculateTotalRequiredAngle(groups, middle, nodeGap, groupGap) > TwoPi)
                    low = middle;
                else
                    high = middle;
            }
            ringRadius = high;
        }

        // Recalculate group extents at the final radius before packing them.
        CalculateTotalRequiredAngle(groups, ringRadius, nodeGap, groupGap);

        const std::size_t groupCount = groups.size();
        std::vector<float> minimumGaps(groupCount, 0.0f);
        std::vector<float> naturalGaps(groupCount, 0.0f);
        std::vector<float> gapWeights(groupCount, 0.0f);
        float minimumGapTotal = 0.0f;

        const float groupGapAngle = groupCount > 1
            ? 2.0f * std::asin(std::clamp(groupGap / (2.0f * ringRadius), 0.0f, 0.995f))
            : 0.0f;

        for (std::size_t i = 0; i < groupCount; ++i) {
            const std::size_t next = (i + 1) % groupCount;
            minimumGaps[i] = groups[i].rightExtent + groups[next].leftExtent + groupGapAngle;
            naturalGaps[i] = NormalizeAngle(
                groups[next].targetCenterAngle - groups[i].targetCenterAngle
            );
            gapWeights[i] = std::max(0.0f, naturalGaps[i] - minimumGaps[i]);
            minimumGapTotal += minimumGaps[i];
        }

        const float availableSlack = std::max(0.0f, TwoPi - minimumGapTotal);
        float totalWeight = 0.0f;
        for (float weight : gapWeights) totalWeight += weight;
        if (totalWeight <= Epsilon) {
            std::fill(gapWeights.begin(), gapWeights.end(), 1.0f);
            totalWeight = static_cast<float>(groupCount);
        }

        std::vector<float> actualGaps(groupCount, 0.0f);
        for (std::size_t i = 0; i < groupCount; ++i) {
            actualGaps[i] = minimumGaps[i] + availableSlack * gapWeights[i] / totalWeight;
        }

        // Keep the original circular ordering. Only consume the free angular
        // slack needed to separate groups, rather than spreading them uniformly.
        groups.front().packedCenterAngle = groups.front().targetCenterAngle;
        for (std::size_t i = 1; i < groupCount; ++i) {
            groups[i].packedCenterAngle = groups[i - 1].packedCenterAngle + actualGaps[i - 1];
        }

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
                placement.baseRadius = ringRadius;
                placement.angle = placement.baseAngle;
                placement.radius = ringRadius;
                placement.center = PolarPoint(ringRadius, placement.baseAngle);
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
            const float parentRadius = std::hypot(parentCenter.x, parentCenter.y);
            const float parentAngle = parentRadius > Epsilon
                ? std::atan2(parentCenter.y, parentCenter.x)
                : placement.baseAngle;
            const float targetEdgeLength = std::max(
                config.ringSpacing,
                ringRadius - parentRadius
            );
            const float angularDifference = WrapSignedAngle(placement.baseAngle - parentAngle);

            // Solve the circle-intersection equation for a radius that gives
            // the preferred edge length while retaining the assigned angle.
            float preferredRadius = ringRadius;
            const float sine = std::sin(angularDifference);
            const float discriminant = targetEdgeLength * targetEdgeLength -
                parentRadius * parentRadius * sine * sine;
            if (discriminant >= 0.0f && parentRadius > Epsilon) {
                const float solved = parentRadius * std::cos(angularDifference) +
                    std::sqrt(discriminant);
                if (std::isfinite(solved)) preferredRadius = solved;
            }
            preferredRadius = std::clamp(
                preferredRadius,
                minimumChildRadius,
                ringRadius + maxRadialAdjustment
            );

            auto countEdgeHits = [&](LayoutPoint candidate,
                                     std::size_t peerLimit,
                                     bool useChosenPeers) {
                int hits = 0;
                for (const RingObstacle& obstacle : previousRing) {
                    if (obstacle.id == placement.parentId) continue;
                    if (SegmentHitsCircle(parentCenter, candidate, obstacle.center,
                                          obstacle.boundRadius, config.edgeClearance)) {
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
                for (const RingObstacle& obstacle : previousRing) {
                    if (obstacle.id == placement.parentId) continue;
                    if (CirclesOverlap(candidate, placement.boundRadius,
                                       obstacle.center, obstacle.boundRadius, nodeGap)) {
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
                candidate.radius = std::max(minimumChildRadius, radius);
                candidate.center = PolarPoint(candidate.radius, candidate.angle);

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
            if (!best.valid || best.edgeHits > 0) {
                for (float angleOffset : angleOffsets) {
                    if (std::fabs(angleOffset) > config.maxEdgeAngularAdjustment + Epsilon)
                        continue;
                    for (float radiusOffset : radiusOffsets) {
                        const float candidateAngle = placement.baseAngle + angleOffset;
                        const float candidateRadius = std::clamp(
                            preferredRadius + radiusOffset,
                            minimumChildRadius,
                            ringRadius + maxRadialAdjustment
                        );
                        Candidate candidate = evaluateCandidate(candidateAngle, candidateRadius);
                        if (!candidate.valid) continue;
                        if (!best.valid || candidate.cost < best.cost) best = candidate;
                    }
                }
            }

            // The base ring position is a guaranteed fallback because the
            // angular packer already reserved enough room for every node.
            if (!best.valid) {
                best.angle = placement.baseAngle;
                best.radius = ringRadius;
                best.center = PolarPoint(ringRadius, placement.baseAngle);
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
            childLayout->hasEdgeBend =
                std::fabs(childLayout->edgeBend.x) +
                std::fabs(childLayout->edgeBend.y) > 0.5f;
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
