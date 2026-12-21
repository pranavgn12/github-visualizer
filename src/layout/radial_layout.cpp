#include "layout/radial_layout.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace {
constexpr float TwoPi = 2.0f * std::numbers::pi_v<float>;

float NormalizeAngle(float angle) {
    while (angle < 0.0f) angle += TwoPi;
    while (angle >= TwoPi) angle -= TwoPi;
    return angle;
}

float WrapSignedAngle(float angle) {
    while (angle <= -std::numbers::pi_v<float>) angle += TwoPi;
    while (angle > std::numbers::pi_v<float>) angle -= TwoPi;
    return angle;
}

struct ExpandedParent {
    NodeId id;
    float targetCenterAngle;
    std::size_t childCount;
    float span = 0.0f;
    float packedCenterAngle = 0.0f;
};
}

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

    // Layout one ring at a time. Parent positions are never changed here;
    // only their children are jointly packed around the next ring.
    std::vector<NodeId> parents{root->id};
    float previousRingRadius = 0.0f;
    int depth = 1;

    while (!parents.empty()) {
        std::vector<ExpandedParent> expanded;
        expanded.reserve(parents.size());
        std::size_t totalChildren = 0;

        for (NodeId parentId : parents) {
            const GraphNode* parent = graph.GetNode(parentId);
            const NodeLayout* parentLayout = GetLayout(parentId);
            if (!parent || !parentLayout || !parent->isExpanded || parent->children.empty()) {
                continue;
            }

            const float centerAngle = parentId == root->id
                ? 0.0f
                : NormalizeAngle(std::atan2(parentLayout->center.y, parentLayout->center.x));

            expanded.push_back({parentId, centerAngle, parent->children.size()});
            totalChildren += parent->children.size();
        }

        if (expanded.empty()) break;

        std::sort(expanded.begin(), expanded.end(), [](const auto& a, const auto& b) {
            return a.targetCenterAngle < b.targetCenterAngle;
        });

        const float baseRadius = std::max(
            config.ringSpacing * static_cast<float>(depth),
            previousRingRadius + config.ringSpacing
        );
        const float nodeDiagonal = std::max(
            std::hypot(config.directoryWidth, config.directoryHeight),
            std::hypot(config.fileWidth, config.fileHeight)
        );
        const float clearance = nodeDiagonal + 14.0f;
        const float groupGap = std::max(config.angularPadding * 2.0f, 0.055f);
        const std::size_t internalGaps = totalChildren > expanded.size()
            ? totalChildren - expanded.size() : 0;
        const float totalGapAngle = config.angularPadding * static_cast<float>(internalGaps) +
            groupGap * static_cast<float>(expanded.size());

        // Increase this ring's radius only when the number of visible children
        // cannot fit around the configured circumference without touching.
        const float availableForNodes = std::max(0.1f, TwoPi - totalGapAngle);
        const float pitch = availableForNodes / static_cast<float>(std::max<std::size_t>(1, totalChildren));
        const float safePitch = std::min(pitch, std::numbers::pi_v<float> * 0.9f);
        const float requiredRadius = clearance / (2.0f * std::sin(safePitch * 0.5f));
        const float childRingRadius = std::max(baseRadius, requiredRadius);
        const float angularPitch = 2.0f * std::asin(std::min(
            0.99f, clearance / (2.0f * childRingRadius)
        ));

        // Reserve a contiguous arc for each expanded parent. Arc size is based
        // on child count, and all groups are packed together, so two parents
        // can never independently claim the same angular space.
        for (ExpandedParent& group : expanded) {
            const float internalGap = group.childCount > 1
                ? config.angularPadding * static_cast<float>(group.childCount - 1)
                : 0.0f;
            group.span = angularPitch * static_cast<float>(group.childCount) + internalGap;
        }

        // Choose the circular rotation that keeps the packed child groups as
        // close as possible to their respective parent directions.
        float cursor = 0.0f;
        float sinOffset = 0.0f;
        float cosOffset = 0.0f;
        for (ExpandedParent& group : expanded) {
            group.packedCenterAngle = cursor + group.span * 0.5f;
            const float offset = WrapSignedAngle(group.targetCenterAngle - group.packedCenterAngle);
            sinOffset += std::sin(offset);
            cosOffset += std::cos(offset);
            cursor += group.span + groupGap;
        }
        const float rotation = (expanded.size() == 1)
            ? expanded.front().targetCenterAngle - expanded.front().packedCenterAngle
            : std::atan2(sinOffset, cosOffset);

        std::vector<NodeId> nextParents;
        cursor = rotation;

        for (const ExpandedParent& group : expanded) {
            const GraphNode* parent = graph.GetNode(group.id);
            if (!parent) continue;

            const float groupStart = cursor + groupGap * 0.5f;
            const float childGap = group.childCount > 1 ? config.angularPadding : 0.0f;
            const float firstCenter = groupStart + angularPitch * 0.5f;

            for (std::size_t i = 0; i < group.childCount; ++i) {
                const NodeId childId = parent->children[i];
                const GraphNode* child = graph.GetNode(childId);
                if (!child) continue;

                const float centerAngle = firstCenter + static_cast<float>(i) * (angularPitch + childGap);
                const float sectorStart = centerAngle - angularPitch * 0.5f;
                const float sectorEnd = centerAngle + angularPitch * 0.5f;

                NodeLayout layout;
                layout.nodeId = child->id;
                layout.center.x = childRingRadius * std::cos(centerAngle);
                layout.center.y = childRingRadius * std::sin(centerAngle);
                layout.angleStart = sectorStart;
                layout.angleEnd = sectorEnd;
                layout.depth = depth;
                layout.visible = true;

                if (child->IsDirectory()) {
                    layout.width = config.directoryWidth;
                    layout.height = config.directoryHeight;
                } else {
                    layout.width = config.fileWidth;
                    layout.height = config.fileHeight;
                }

                layouts[child->id] = layout;
                if (child->IsDirectory() && child->isExpanded && !child->children.empty()) {
                    nextParents.push_back(child->id);
                }
            }

            cursor += group.span + groupGap;
        }

        previousRingRadius = childRingRadius;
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
