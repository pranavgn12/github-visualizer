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
    if (!parent || parent->children.empty()) return sectors;

    const std::size_t count = parent->children.size();
    const float totalAngle = std::max(0.0f, angleEnd - angleStart);
    const float gap = count > 1
        ? std::min(angularPadding, totalAngle * 0.2f / static_cast<float>(count - 1))
        : 0.0f;
    const float sectorWidth = (totalAngle - gap * static_cast<float>(count - 1)) /
        static_cast<float>(count);

    float cursor = angleStart;
    for (NodeId childId : parent->children) {
        sectors.push_back({childId, cursor, cursor + sectorWidth});
        cursor += sectorWidth + gap;
    }
    return sectors;
}
