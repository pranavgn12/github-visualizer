#include "layout/angular_allocator.h"

#include <algorithm>

std::vector<AngularSector> AngularAllocator::Allocate(
    const Graph& graph,
    NodeId parentId,
    float angleStart,
    float angleEnd,
    float angularPadding
) const {
    std::vector<AngularSector> sectors;

    const GraphNode* parent = graph.GetNode(parentId);

    if (!parent || parent->children.empty()) {
        return sectors;
    }

    const auto& children = parent->children;

    const float totalAngle = angleEnd - angleStart;
    const std::size_t count = children.size();

    const float gap = count > 1
    ? std::min(
        angularPadding,
        totalAngle * 0.2f / static_cast<float>(count - 1)
    )
    : 0.0f;

    const float usableAngle =
    totalAngle - gap * static_cast<float>(count - 1);

    const float sectorWidth =
    usableAngle / static_cast<float>(count);

    float cursor = angleStart;

    for (NodeId childId : children) {
        sectors.push_back({
            childId,
            cursor,
            cursor + sectorWidth
        });

        cursor += sectorWidth + gap;
    }

    return sectors;
}
