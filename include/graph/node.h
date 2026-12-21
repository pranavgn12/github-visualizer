
#pragma once

#include <cstdint>
#include <string>
#include <vector>

using NodeId = std::uint32_t;

enum class NodeType {
    Repository,
    Directory,
    File
};

class GraphNode {
public:
    NodeId id;
    NodeId parentId;

    NodeType type;

    std::string name;
    std::string path;
    std::string url;

    std::vector<NodeId> children;

    bool isExpanded = false;

    GraphNode(
        NodeId id,
        NodeId parentId,
        NodeType type,
        const std::string& name,
        const std::string& path,
        const std::string& url
    );

    bool IsDirectory() const;
    bool IsFile() const;
    bool IsRepository() const;

    bool HasChildren() const;
};
