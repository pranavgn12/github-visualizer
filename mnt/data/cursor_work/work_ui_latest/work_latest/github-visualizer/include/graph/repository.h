#pragma once

#include "graph/graph.h"
#include <string>

Graph CreateDummyRepository(
    const std::string& owner = "demo-user",
    const std::string& repo = "project-atlas"
);
