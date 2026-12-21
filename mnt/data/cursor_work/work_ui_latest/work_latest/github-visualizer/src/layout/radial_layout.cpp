#include "layout/radial_layout.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

namespace {
constexpr float Pi = std::numbers::pi_v<float>;
constexpr float TwoPi = 2.0f * Pi;
constexpr float Epsilon = 1.0e-4f;
constexpr int HullCircleSamples = 24;

LayoutPoint Add(LayoutPoint a, LayoutPoint b) {
    return {a.x + b.x, a.y + b.y};
}

LayoutPoint Subtract(LayoutPoint a, LayoutPoint b) {
    return {a.x - b.x, a.y - b.y};
}

LayoutPoint Rotate(LayoutPoint point, float angle) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return {point.x * c - point.y * s, point.x * s + point.y * c};
}

LayoutPoint Polar(float radius, float angle) {
    return {radius * std::cos(angle), radius * std::sin(angle)};
}

float Distance(LayoutPoint a, LayoutPoint b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

float NodeBound(float width, float height) {
    // Bounding circles are used for the convex hull, so every rendered rounded
    // rectangle is conservatively enclosed regardless of its branch rotation.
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

float Cross(LayoutPoint origin, LayoutPoint a, LayoutPoint b) {
    return (a.x - origin.x) * (b.y - origin.y) -
           (a.y - origin.y) * (b.x - origin.x);
}

std::vector<LayoutPoint> ConvexHull(std::vector<LayoutPoint> points) {
    if (points.size() <= 2) return points;
    std::sort(points.begin(), points.end(), [](LayoutPoint a, LayoutPoint b) {
        if (a.x == b.x) return a.y < b.y;
        return a.x < b.x;
    });
    points.erase(std::unique(points.begin(), points.end(), [](LayoutPoint a, LayoutPoint b) {
        return std::fabs(a.x - b.x) < Epsilon && std::fabs(a.y - b.y) < Epsilon;
    }), points.end());
    if (points.size() <= 2) return points;

    std::vector<LayoutPoint> hull;
    hull.reserve(points.size() * 2);
    for (LayoutPoint point : points) {
        while (hull.size() >= 2 &&
               Cross(hull[hull.size() - 2], hull.back(), point) <= Epsilon)
            hull.pop_back();
        hull.push_back(point);
    }

    const std::size_t lowerSize = hull.size();
    for (std::size_t i = points.size() - 1; i-- > 0;) {
        const LayoutPoint point = points[i];
        while (hull.size() > lowerSize &&
               Cross(hull[hull.size() - 2], hull.back(), point) <= Epsilon)
            hull.pop_back();
        hull.push_back(point);
    }
    if (!hull.empty()) hull.pop_back();
    return hull;
}

float PolygonArea(const std::vector<LayoutPoint>& polygon) {
    if (polygon.size() < 3) return 0.0f;
    double twiceArea = 0.0;
    for (std::size_t i = 0; i < polygon.size(); ++i) {
        const LayoutPoint a = polygon[i];
        const LayoutPoint b = polygon[(i + 1) % polygon.size()];
        twiceArea += static_cast<double>(a.x) * b.y -
                     static_cast<double>(a.y) * b.x;
    }
    return static_cast<float>(std::fabs(twiceArea) * 0.5);
}

void AddCircleToHullPoints(std::vector<LayoutPoint>& points,
                           LayoutPoint center,
                           float radius) {
    // A small safety margin compensates for polygonal circle approximation.
    radius *= 1.015f;
    for (int i = 0; i < HullCircleSamples; ++i) {
        const float angle = TwoPi * static_cast<float>(i) /
                            static_cast<float>(HullCircleSamples);
        points.push_back(Add(center, Polar(radius, angle)));
    }
}

struct PlannedNode {
    NodeId id = 0;
    NodeId parentId = 0;
    LayoutPoint center;
    float width = 0.0f;
    float height = 0.0f;
    float boundRadius = 0.0f;
    int depth = 0;
};

struct SubtreePlan {
    NodeId rootId = 0;
    std::vector<PlannedNode> nodes;
    std::vector<LayoutPoint> hull;
    float hullArea = 0.0f;
};

struct ChildPlan {
    SubtreePlan subtree;
    float weight = 1.0f;
    float wedgeAngle = 0.0f;
    float centerAngle = 0.0f;
    float distance = 0.0f;
};

float MaxAngularDeviation(const std::vector<LayoutPoint>& hull,
                          float translationDistance) {
    float maximum = 0.0f;
    for (LayoutPoint point : hull) {
        const float angle = std::atan2(point.y, translationDistance + point.x);
        maximum = std::max(maximum, std::fabs(angle));
    }
    return maximum;
}

float RequiredDistanceForWedge(const std::vector<LayoutPoint>& hull,
                               float usableHalfWedge,
                               float minimumDistance) {
    if (hull.empty() || usableHalfWedge >= Pi - 0.001f)
        return minimumDistance;

    usableHalfWedge = std::clamp(usableHalfWedge, 0.005f, Pi - 0.005f);
    const auto fits = [&](float distance) {
        return MaxAngularDeviation(hull, distance) <= usableHalfWedge;
    };

    float high = minimumDistance;
    if (fits(high)) return high;

    // No fixed edge-length limit: increase this node's individual distance
    // until its complete subtree hull fits inside its allotted wedge.
    for (int iteration = 0; iteration < 160 && !fits(high); ++iteration)
        high = std::max(high * 1.18f, high + 24.0f);

    if (!fits(high)) return high;

    float low = minimumDistance;
    for (int iteration = 0; iteration < 48; ++iteration) {
        const float middle = 0.5f * (low + high);
        if (fits(middle)) high = middle;
        else low = middle;
    }
    return high;
}

std::vector<std::size_t> CompactChildOrder(const std::vector<ChildPlan>& children) {
    std::vector<std::size_t> sorted(children.size());
    for (std::size_t i = 0; i < sorted.size(); ++i) sorted[i] = i;
    std::stable_sort(sorted.begin(), sorted.end(), [&](std::size_t a, std::size_t b) {
        if (children[a].weight == children[b].weight) return a < b;
        return children[a].weight > children[b].weight;
    });

    // Interleave large and small subtree balloons. This avoids collecting all
    // large branches on one side and improves the global aspect ratio.
    std::vector<std::size_t> ordered;
    ordered.reserve(sorted.size());
    std::size_t left = 0;
    std::size_t right = sorted.size();
    bool takeLargest = true;
    while (left < right) {
        if (takeLargest) ordered.push_back(sorted[left++]);
        else ordered.push_back(sorted[--right]);
        takeLargest = !takeLargest;
    }
    return ordered;
}

SubtreePlan BuildBalloonSubtree(const Graph& graph,
                                NodeId nodeId,
                                int depth,
                                const RadialLayoutConfig& config,
                                bool isGlobalRoot) {
    SubtreePlan plan;
    plan.rootId = nodeId;

    const GraphNode* node = graph.GetNode(nodeId);
    if (!node) return plan;

    float nodeWidth = 0.0f;
    float nodeHeight = 0.0f;
    GetNodeDimensions(*node, config, nodeWidth, nodeHeight);
    const float nodeBound = NodeBound(nodeWidth, nodeHeight);
    const float clearance = std::max(0.0f, config.nodeClearance) + 2.0f;

    plan.nodes.push_back({nodeId, node->parentId, {0.0f, 0.0f},
                          nodeWidth, nodeHeight, nodeBound, depth});
    std::vector<LayoutPoint> hullPoints;
    hullPoints.reserve(HullCircleSamples);
    AddCircleToHullPoints(hullPoints, {0.0f, 0.0f}, nodeBound + clearance * 0.5f);

    std::vector<ChildPlan> children;
    if (node->isExpanded && !node->children.empty()) {
        children.reserve(node->children.size());
        for (NodeId childId : node->children) {
            if (!graph.GetNode(childId)) continue;
            ChildPlan child;
            child.subtree = BuildBalloonSubtree(
                graph, childId, depth + 1, config, false
            );
            if (child.subtree.nodes.empty()) continue;

            const float areaWeight = std::sqrt(std::max(
                PolygonArea(child.subtree.hull),
                child.subtree.nodes.front().boundRadius *
                    child.subtree.nodes.front().boundRadius * Pi
            ));
            child.weight = std::max(
                child.subtree.nodes.front().boundRadius * 2.0f,
                areaWeight
            );
            children.push_back(std::move(child));
        }
    }

    if (!children.empty()) {
        // A global root uses a full 360-degree balloon. Every non-root node
        // reserves a 60-degree rear corridor for its incoming edge, so its
        // descendants fan into the open space in front of it instead of
        // crossing the edge that connects it to its own parent.
        const float preferredWedge = std::clamp(
            (isGlobalRoot ? config.rootChildWedgeDegrees : config.nestedChildWedgeDegrees) *
                Pi / 180.0f,
            30.0f * Pi / 180.0f,
            TwoPi
        );

        const std::vector<std::size_t> order = CompactChildOrder(children);
        float totalWeight = 0.0f;
        for (const ChildPlan& child : children) totalWeight += child.weight;

        float angleCursor = -preferredWedge * 0.5f;
        for (std::size_t orderedIndex : order) {
            ChildPlan& child = children[orderedIndex];
            child.wedgeAngle = preferredWedge * child.weight /
                               std::max(totalWeight, Epsilon);
            const float wedgeMargin = std::min(
                std::max(0.0f, config.wedgePaddingRadians),
                child.wedgeAngle * 0.10f
            );
            const float usableHalfWedge = std::max(
                0.003f, child.wedgeAngle * 0.5f - wedgeMargin
            );
            child.centerAngle = angleCursor + child.wedgeAngle * 0.5f;

            const float childBound = child.subtree.nodes.front().boundRadius;
            const float minimumDistance = nodeBound + childBound + clearance;
            child.distance = RequiredDistanceForWedge(
                child.subtree.hull, usableHalfWedge, minimumDistance
            );

            const LayoutPoint childOffset = Polar(child.distance, child.centerAngle);
            for (PlannedNode& planned : child.subtree.nodes) {
                planned.center = Add(
                    childOffset,
                    Rotate(planned.center, child.centerAngle)
                );
                plan.nodes.push_back(planned);
            }
            for (LayoutPoint point : child.subtree.hull) {
                hullPoints.push_back(Add(
                    childOffset,
                    Rotate(point, child.centerAngle)
                ));
            }
            angleCursor += child.wedgeAngle;
        }
    }

    // The convex hull represents the complete visible subtree, including node
    // dimensions and clearance. Parents use this exact geometric envelope when
    // assigning their children's wedge widths and edge lengths.
    plan.hull = ConvexHull(std::move(hullPoints));
    plan.hullArea = PolygonArea(plan.hull);
    return plan;
}

} // namespace

RadialLayout::RadialLayout(const RadialLayoutConfig& config)
: config(config) {
}

void RadialLayout::Calculate(const Graph& graph) {
    layouts.clear();
    const GraphNode* root = graph.GetRoot();
    if (!root) return;

    // True Balloon Tree construction:
    //   1. Bottom-up: recursively arrange child subtrees inside non-overlapping
    //      angular wedges using their convex hulls.
    //   2. Top-down: the recursive plan already contains local coordinates;
    //      merging the root plan assigns every node its final world position.
    // No depth rings, Sunburst sectors, global force simulation or curved edges.
    SubtreePlan plan = BuildBalloonSubtree(graph, root->id, 0, config, true);

    layouts.reserve(plan.nodes.size());
    for (const PlannedNode& planned : plan.nodes) {
        NodeLayout layout;
        layout.nodeId = planned.id;
        layout.center = planned.center;
        layout.width = planned.width;
        layout.height = planned.height;
        layout.depth = planned.depth;
        layout.visible = true;
        layout.edgeBend = {};
        layout.hasEdgeBend = false;
        layout.edgeRoute.clear();

        const float radius = std::hypot(layout.center.x, layout.center.y);
        if (radius > Epsilon) {
            const float angle = std::atan2(layout.center.y, layout.center.x);
            const float half = std::asin(std::clamp(
                planned.boundRadius / radius, 0.0f, 0.995f
            ));
            layout.angleStart = angle - half;
            layout.angleEnd = angle + half;
        } else {
            layout.angleStart = -Pi;
            layout.angleEnd = Pi;
        }
        layouts[planned.id] = layout;
    }
}

const NodeLayout* RadialLayout::GetLayout(NodeId id) const {
    const auto it = layouts.find(id);
    return it == layouts.end() ? nullptr : &it->second;
}

const std::unordered_map<NodeId, NodeLayout>& RadialLayout::GetLayouts() const {
    return layouts;
}

void RadialLayout::Clear() {
    layouts.clear();
}
