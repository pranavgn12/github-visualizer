#pragma once

#include "graph/node.h"

#include <memory>
#include <vector>

struct SpatialBounds {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

struct SpatialEntry {
    NodeId id = 0;
    SpatialBounds bounds;
};

class Quadtree {
public:
    void Build(const std::vector<SpatialEntry>& entries);
    std::vector<NodeId> QueryPoint(float x, float y) const;
    std::vector<NodeId> QueryRect(const SpatialBounds& area) const;
    void Clear();

private:
    struct TreeNode {
        SpatialBounds bounds;
        std::vector<SpatialEntry> entries;
        std::unique_ptr<TreeNode> children[4];
        int depth = 0;
    };

    std::unique_ptr<TreeNode> root;
    static constexpr std::size_t CAPACITY = 8;
    static constexpr int MAX_DEPTH = 9;

    void Insert(TreeNode& node, const SpatialEntry& entry);
    void Subdivide(TreeNode& node);
    void Query(const TreeNode& node, float x, float y,
               std::vector<NodeId>& results) const;
    void QueryRect(const TreeNode& node, const SpatialBounds& area,
                   std::vector<NodeId>& results) const;
    static bool Intersects(const SpatialBounds& a, const SpatialBounds& b);
    static bool Contains(const SpatialBounds& bounds, float x, float y);
    static int FittingChild(const TreeNode& node, const SpatialBounds& bounds);
};
