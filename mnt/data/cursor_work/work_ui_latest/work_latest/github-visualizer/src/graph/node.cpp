
#include "graph/node.h"

GraphNode::GraphNode(
    NodeId id,
    NodeId parentId,
    NodeType type,
    const std::string& name,
    const std::string& path,
    const std::string& url
)
    : id(id),
      parentId(parentId),
      type(type),
      name(name),
      path(path),
      url(url) {
}

bool GraphNode::IsDirectory() const {
    return type == NodeType::Directory;
}

bool GraphNode::IsFile() const {
    return type == NodeType::File;
}

bool GraphNode::IsRepository() const {
    return type == NodeType::Repository;
}

bool GraphNode::HasChildren() const {
    return !children.empty();
}
