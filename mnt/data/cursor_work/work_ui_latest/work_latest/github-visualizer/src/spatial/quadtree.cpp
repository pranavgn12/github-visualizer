#include "spatial/quadtree.h"

#include <algorithm>
#include <cmath>

bool Quadtree::Contains(const SpatialBounds& b, float x, float y)
{
    return x >= b.x && x <= b.x + b.width &&
           y >= b.y && y <= b.y + b.height;
}

int Quadtree::FittingChild(const TreeNode& node, const SpatialBounds& b)
{
    const float midX = node.bounds.x + node.bounds.width * 0.5f;
    const float midY = node.bounds.y + node.bounds.height * 0.5f;
    const bool left = b.x + b.width <= midX;
    const bool right = b.x >= midX;
    const bool top = b.y + b.height <= midY;
    const bool bottom = b.y >= midY;

    if (left && top) return 0;
    if (right && top) return 1;
    if (left && bottom) return 2;
    if (right && bottom) return 3;
    return -1;
}

void Quadtree::Subdivide(TreeNode& node)
{
    const float halfW = node.bounds.width * 0.5f;
    const float halfH = node.bounds.height * 0.5f;
    const float x = node.bounds.x;
    const float y = node.bounds.y;

    const SpatialBounds bounds[4] = {
        {x, y, halfW, halfH},
        {x + halfW, y, halfW, halfH},
        {x, y + halfH, halfW, halfH},
        {x + halfW, y + halfH, halfW, halfH}
    };

    for (int i = 0; i < 4; ++i) {
        node.children[i] = std::make_unique<TreeNode>();
        node.children[i]->bounds = bounds[i];
        node.children[i]->depth = node.depth + 1;
    }
}

void Quadtree::Insert(TreeNode& node, const SpatialEntry& entry)
{
    if (node.children[0]) {
        const int child = FittingChild(node, entry.bounds);
        if (child >= 0) {
            Insert(*node.children[child], entry);
            return;
        }
    }

    node.entries.push_back(entry);
    if (node.entries.size() <= CAPACITY || node.depth >= MAX_DEPTH)
        return;

    if (!node.children[0])
        Subdivide(node);

    std::vector<SpatialEntry> retained;
    retained.reserve(node.entries.size());
    for (const SpatialEntry& item : node.entries) {
        const int child = FittingChild(node, item.bounds);
        if (child >= 0)
            Insert(*node.children[child], item);
        else
            retained.push_back(item);
    }
    node.entries = std::move(retained);
}

void Quadtree::Build(const std::vector<SpatialEntry>& entries)
{
    Clear();
    if (entries.empty()) return;

    float minX = entries.front().bounds.x;
    float minY = entries.front().bounds.y;
    float maxX = minX + entries.front().bounds.width;
    float maxY = minY + entries.front().bounds.height;

    for (const auto& entry : entries) {
        minX = std::min(minX, entry.bounds.x);
        minY = std::min(minY, entry.bounds.y);
        maxX = std::max(maxX, entry.bounds.x + entry.bounds.width);
        maxY = std::max(maxY, entry.bounds.y + entry.bounds.height);
    }

    float width = std::max(maxX - minX, 1.0f);
    float height = std::max(maxY - minY, 1.0f);
    const float side = std::max(width, height) + 2.0f;

    root = std::make_unique<TreeNode>();
    root->bounds = {minX - 1.0f, minY - 1.0f, side, side};

    for (const auto& entry : entries)
        Insert(*root, entry);
}

void Quadtree::Query(const TreeNode& node, float x, float y,
                     std::vector<NodeId>& results) const
{
    if (!Contains(node.bounds, x, y)) return;

    for (const auto& entry : node.entries) {
        if (Contains(entry.bounds, x, y))
            results.push_back(entry.id);
    }

    for (const auto& child : node.children) {
        if (child && Contains(child->bounds, x, y))
            Query(*child, x, y, results);
    }
}

std::vector<NodeId> Quadtree::QueryPoint(float x, float y) const
{
    std::vector<NodeId> results;
    if (root) Query(*root, x, y, results);
    return results;
}

bool Quadtree::Intersects(const SpatialBounds& a, const SpatialBounds& b)
{
    return a.x <= b.x + b.width && a.x + a.width >= b.x &&
           a.y <= b.y + b.height && a.y + a.height >= b.y;
}

void Quadtree::QueryRect(const TreeNode& node, const SpatialBounds& area,
                         std::vector<NodeId>& results) const
{
    if (!Intersects(node.bounds, area)) return;

    for (const SpatialEntry& entry : node.entries) {
        if (Intersects(entry.bounds, area)) results.push_back(entry.id);
    }
    for (const auto& child : node.children) {
        if (child) QueryRect(*child, area, results);
    }
}

std::vector<NodeId> Quadtree::QueryRect(const SpatialBounds& area) const
{
    std::vector<NodeId> results;
    if (root) QueryRect(*root, area, results);
    return results;
}

void Quadtree::Clear()
{
    root.reset();
}
