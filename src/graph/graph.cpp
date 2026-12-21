
#include "graph/graph.h"
#include <algorithm>
#include <utility>

NodeId Graph::AddNode(
    NodeId parentId,
    NodeType type,
    const std::string& name,
    const std::string& path,
    const std::string& url
) {
    if (type == NodeType::Repository) {
        if (rootId != 0 || parentId != 0) {
            return 0;
        }
    } else {
        if (!Contains(parentId)) {
            return 0;
        }

        const GraphNode* parent = GetNode(parentId);

        if (parent->IsFile()) {
            return 0;
        }
    }

    NodeId id = nextId++;

    GraphNode node(
        id,
        parentId,
        type,
        name,
        path,
        url
    );

    nodes.emplace(id, std::move(node));

    if (type == NodeType::Repository) {
        rootId = id;
    } else {
        nodes.at(parentId).children.push_back(id);
    }

    return id;
}

GraphNode* Graph::GetNode(NodeId id) {
    auto it = nodes.find(id);

    if (it == nodes.end()) {
        return nullptr;
    }

    return &it->second;
}

const GraphNode* Graph::GetNode(NodeId id) const {
    auto it = nodes.find(id);

    if (it == nodes.end()) {
        return nullptr;
    }

    return &it->second;
}

GraphNode* Graph::GetRoot() {
    return GetNode(rootId);
}

const GraphNode* Graph::GetRoot() const {
    return GetNode(rootId);
}

bool Graph::SetExpanded(NodeId id, bool expanded) {
    GraphNode* node = GetNode(id);

    if (!node || node->IsFile()) {
        return false;
    }

    node->isExpanded = expanded;
    return true;
}

bool Graph::RemoveSubtree(NodeId id) {
    GraphNode* node = GetNode(id);

    if (!node || node->IsRepository()) {
        return false;
    }

    NodeId parentId = node->parentId;

    std::vector<NodeId> toRemove;
    std::vector<NodeId> stack = {id};

    while (!stack.empty()) {
        NodeId currentId = stack.back();
        stack.pop_back();

        const GraphNode* current = GetNode(currentId);

        if (!current) {
            continue;
        }

        for (NodeId childId : current->children) {
            stack.push_back(childId);
        }

        toRemove.push_back(currentId);
    }

    for (NodeId removeId : toRemove) {
        nodes.erase(removeId);
    }

    GraphNode* parent = GetNode(parentId);

    if (parent) {
        auto& children = parent->children;

        children.erase(
            std::remove(children.begin(), children.end(), id),
            children.end()
        );
    }

    return true;
}

std::vector<NodeId> Graph::GetChildren(NodeId id) const {
    const GraphNode* node = GetNode(id);

    if (!node) {
        return {};
    }

    return node->children;
}

bool Graph::Contains(NodeId id) const {
    return nodes.find(id) != nodes.end();
}

std::size_t Graph::Size() const {
    return nodes.size();
}

void Graph::Clear() {
    nodes.clear();
    nextId = 1;
    rootId = 0;
}
