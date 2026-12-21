
#pragma once

#include "graph/node.h"

#include <map>
#include <vector>

class Graph {
private:
    std::map<NodeId, GraphNode> nodes;

    NodeId nextId = 1;
    NodeId rootId = 0;

public:
    NodeId AddNode(
        NodeId parentId,
        NodeType type,
        const std::string& name,
        const std::string& path,
        const std::string& url
    );

    GraphNode* GetNode(NodeId id);
    const GraphNode* GetNode(NodeId id) const;

    GraphNode* GetRoot();
    const GraphNode* GetRoot() const;

    bool SetExpanded(NodeId id, bool expanded);

    bool RemoveSubtree(NodeId id);

    std::vector<NodeId> GetChildren(NodeId id) const;

    bool Contains(NodeId id) const;
    std::size_t Size() const;
    void Clear();
};
