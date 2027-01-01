
#include "raylib.h"

#include "graph/repository.h"
#include "layout/radial_layout.h"
#include "spatial/quadtree.h"

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
#include <memory>
#include <string>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <functional>

// ============================================================
// CAMERA
// ============================================================

Camera2D camera = { 0 };
bool needsRedraw = true;
struct RepositoryInstance;

// Smooth camera follow and subtree framing during directory toggles.
Vector2 autoCameraPanTarget{0, 0};
float autoCameraZoomTarget = 1.0f;
bool autoCameraPanActive = false;
bool autoCameraZoomActive = false;
void ScheduleDirectoryCamera(const RepositoryInstance& repo, NodeId directoryId,
                             const std::unordered_map<NodeId, NodeLayout>& layouts,
                             bool includeDescendants);
bool UpdateAutoCameraPan(float deltaTime);

// ============================================================
// GRAPH DATA
// ============================================================

Rectangle GetNodeRectangle(const NodeLayout& layout);

struct NodeAnimation {
    Vector2 start{0, 0};
    Vector2 target{0, 0};
    Vector2 current{0, 0};
    float startAlpha = 1.0f;
    float targetAlpha = 1.0f;
    float alpha = 1.0f;
    float startScale = 1.0f;
    float targetScale = 1.0f;
    float scale = 1.0f;
    float elapsed = 0.0f;
    float duration = 0.35f;
    float highlightElapsed = 0.0f;
    bool active = false;
    bool removing = false;
    bool highlightMovement = false;
    bool highlightActive = false;
};

struct NodePhysicsState {
    Vector2 offset{0, 0};
    Vector2 velocity{0, 0};
};

struct RepositoryInstance {
    Graph graph;
    RadialLayout layout;
    Quadtree spatialIndex;
    std::unordered_map<NodeId, NodeAnimation> animations;
    std::unordered_map<NodeId, NodePhysicsState> physics;
    bool physicsActive = false;
    std::vector<NodeId> visibleNodes; // Reused each frame; contains only viewport candidates.
    Vector2 origin;

    // The repository origin follows a spring target while a node is dragged.
    Vector2 dragTargetOrigin{0, 0};
    Vector2 dragVelocity{0, 0};
    bool dragSpringActive = false;

    RepositoryInstance(Graph value, Vector2 position)
    : graph(std::move(value)), origin(position) {
        layout.Calculate(graph);
        RebuildSpatialIndex();
    }

    void RebuildSpatialIndex() {
        std::vector<SpatialEntry> entries;
        entries.reserve(layout.GetLayouts().size());
        for (const auto& [id, nodeLayout] : layout.GetLayouts()) {
            if (!nodeLayout.visible) continue;
            Rectangle rect = GetNodeRectangle(nodeLayout);
            entries.push_back({id, {rect.x, rect.y, rect.width, rect.height}});
        }
        spatialIndex.Build(entries);
    }
};

struct NodeHandle {
    int repositoryIndex = -1;
    NodeId nodeId = 0;

    bool IsValid() const { return repositoryIndex >= 0 && nodeId != 0; }
    bool operator==(const NodeHandle& other) const {
        return repositoryIndex == other.repositoryIndex && nodeId == other.nodeId;
    }
    bool operator!=(const NodeHandle& other) const { return !(*this == other); }
};

std::vector<std::unique_ptr<RepositoryInstance>> repositories;
std::vector<std::string> repositoryOwners;
std::vector<std::string> repositoryNames;
int selectedRepositoryIndex = 0;

// This public repository is loaded automatically when the visualizer starts.
// It is also the fallback when the Add Repository URL field is submitted empty.
constexpr const char* DEFAULT_GITHUB_REPOSITORY_URL =
    "https://github.com/pranavgn12/github-visualizer";

enum class RepositoryPopup { None, Add, List, ConfirmRemove };
RepositoryPopup repositoryPopup = RepositoryPopup::Add; // Shows the initial loading state.
std::string repositoryUrlInput;
std::string repositoryInputError;
bool repositoryFetchInProgress = false;
int repositoryFetchRequestId = 0;
std::string pendingRepositoryOwner;
std::string pendingRepositoryName;
int pendingRemovalIndex = -1;
bool uiPointerCaptured = false;
bool uiPointerHoverClickable = false;
bool previousUiHoverState = false;
bool repositoryInputDomVisible = false;

NodeHandle hoveredNode;
NodeHandle pressedNode;
Vector2 nodePressPosition = { 0, 0 };
bool nodePressMoved = false;
bool previousLeftButtonHeld = false;
constexpr float CLICK_DRAG_THRESHOLD = 5.0f;

NodeHandle GetNodeAtPosition(Vector2 mouseWorld);

// Open a validated GitHub page from a graph interaction. Keep this bridge
// declared before the mouse handler functions that call it.
EM_JS(void, OpenGitHubUrl, (const char* urlPtr, int newTab), {
    const url = UTF8ToString(urlPtr);
    // Avoid regex literals here: the C preprocessor can interpret `//` in
    // JavaScript regex syntax as the start of a comment inside EM_JS.
    if (!url || url.toLowerCase().indexOf("https://github.com/") !== 0) return;
    if (newTab) {
        window.open(url, "_blank", "noopener,noreferrer");
    } else {
        window.location.assign(url);
    }
});

void InitializeGraph()
{
    // Start with an empty workspace. The startup Add popup asks the user for
    // a real public GitHub repository; no demo repositories are preloaded.
    repositories.clear();
    repositoryOwners.clear();
    repositoryNames.clear();
    selectedRepositoryIndex = -1;
    repositoryFetchInProgress = false;
    repositoryInputError.clear();
    // Show the default URL in the startup dialog while it is being preloaded.
    repositoryUrlInput = DEFAULT_GITHUB_REPOSITORY_URL;
    repositoryPopup = RepositoryPopup::Add;
}

// Ease-out cubic: fast at the beginning, gradually slowing near the target.
float EaseOutCubic(float t)
{
    const float inverse = 1.0f - t;
    return 1.0f - inverse * inverse * inverse;
}

Vector2 GetCurrentNodePosition(const RepositoryInstance& repo, NodeId id)
{
    Vector2 position{0, 0};
    auto animation = repo.animations.find(id);
    if (animation != repo.animations.end()) position = animation->second.current;
    else {
        const NodeLayout* layout = repo.layout.GetLayout(id);
        if (!layout) return position;
        position = {layout->center.x, layout->center.y};
    }

    auto physics = repo.physics.find(id);
    if (physics != repo.physics.end()) {
        position.x += physics->second.offset.x;
        position.y += physics->second.offset.y;
    }
    return position;
}

// A small mass-spring system lets every node move independently while
// preserving the radial layout as its resting configuration. Parent motion
// propagates through the hierarchy, while neighbouring siblings gently repel
// one another when their temporary displacement brings them too close.
bool UpdateRepositoryPhysics(RepositoryInstance& repo, float deltaTime, NodeId activelyDraggedNodeId = 0)
{
    constexpr float BASE_STIFFNESS = 34.0f;
    constexpr float BASE_DAMPING = 6.2f;
    constexpr float PARENT_COUPLING = 10.5f;
    constexpr float REPULSION_STRENGTH = 115.0f;
    constexpr float POSITION_EPSILON = 0.035f;
    constexpr float VELOCITY_EPSILON = 0.08f;
    constexpr float FIXED_STEP = 1.0f / 120.0f;

    // Clamp long frames and use fixed substeps so the spring remains stable
    // when the browser tab briefly stalls.
    float remaining = std::clamp(deltaTime, 0.0f, 1.0f / 20.0f);
    while (remaining > 0.0f) {
        const float dt = std::min(remaining, FIXED_STEP);
        remaining -= dt;

        std::unordered_map<NodeId, Vector2> forces;
        forces.reserve(repo.physics.size());

        // Individual spring-to-rest force plus a softer connection to the
        // parent's displacement/velocity. This creates motion propagation.
        for (const auto& [id, state] : repo.physics) {
            const NodeLayout* layout = repo.layout.GetLayout(id);
            const GraphNode* node = repo.graph.GetNode(id);
            if (!layout || !layout->visible || !node) continue;

            // The selected node is the drag anchor. Keep its physics offset
            // fixed while the repository origin tracks the pointer.
            if (id == activelyDraggedNodeId) {
                forces[id] = {0.0f, 0.0f};
                continue;
            }

            Vector2 parentOffset{0.0f, 0.0f};
            Vector2 parentVelocity{0.0f, 0.0f};
            auto parentState = repo.physics.find(node->parentId);
            if (parentState != repo.physics.end()) {
                parentOffset = parentState->second.offset;
                parentVelocity = parentState->second.velocity;
            }

            const float depth = static_cast<float>(layout->depth);
            const float stiffness = BASE_STIFFNESS /
            (1.0f + std::max(0.0f, depth - 1.0f) * 0.10f);
            const float parentInfluence = PARENT_COUPLING /
            (1.0f + std::max(0.0f, depth - 1.0f) * 0.18f);

            forces[id] = {
                -stiffness * state.offset.x + parentInfluence * (parentOffset.x - state.offset.x)
                + parentInfluence * 0.22f * parentVelocity.x,
                -stiffness * state.offset.y + parentInfluence * (parentOffset.y - state.offset.y)
                + parentInfluence * 0.22f * parentVelocity.y
            };
        }

        // Let motion travel upward as well as downward through the tree.
        // A child that is displaced by a drag gently pulls its parent after it;
        // that parent then influences its own parent on later frames. This is
        // what creates the delayed, cascading response through the hierarchy.
        constexpr float CHILD_TO_PARENT_COUPLING = 7.0f;
        struct ChildMotionAggregate {
            Vector2 offsetSum{0.0f, 0.0f};
            Vector2 velocitySum{0.0f, 0.0f};
            int count = 0;
        };
        std::unordered_map<NodeId, ChildMotionAggregate> childMotion;
        childMotion.reserve(repo.physics.size());
        for (const auto& [childId, childState] : repo.physics) {
            const GraphNode* child = repo.graph.GetNode(childId);
            const NodeLayout* childLayout = repo.layout.GetLayout(childId);
            if (!child || childId == activelyDraggedNodeId || child->parentId == 0 ||
                !childLayout || !childLayout->visible) continue;
            const float motionSq = childState.offset.x * childState.offset.x +
            childState.offset.y * childState.offset.y +
            childState.velocity.x * childState.velocity.x +
            childState.velocity.y * childState.velocity.y;
            if (motionSq < 0.000001f) continue;
            ChildMotionAggregate& aggregate = childMotion[child->parentId];
            aggregate.offsetSum.x += childState.offset.x;
            aggregate.offsetSum.y += childState.offset.y;
            aggregate.velocitySum.x += childState.velocity.x;
            aggregate.velocitySum.y += childState.velocity.y;
            ++aggregate.count;
        }
        for (const auto& [parentId, aggregate] : childMotion) {
            auto parentState = repo.physics.find(parentId);
            if (parentState == repo.physics.end() || aggregate.count == 0) continue;
            const float inverseCount = 1.0f / static_cast<float>(aggregate.count);
            const Vector2 averageChildOffset{
                aggregate.offsetSum.x * inverseCount,
                aggregate.offsetSum.y * inverseCount
            };
            const Vector2 averageChildVelocity{
                aggregate.velocitySum.x * inverseCount,
                aggregate.velocitySum.y * inverseCount
            };
            forces[parentId].x += CHILD_TO_PARENT_COUPLING *
                (averageChildOffset.x - parentState->second.offset.x) +
                CHILD_TO_PARENT_COUPLING * 0.16f * averageChildVelocity.x;
            forces[parentId].y += CHILD_TO_PARENT_COUPLING *
                (averageChildOffset.y - parentState->second.offset.y) +
                CHILD_TO_PARENT_COUPLING * 0.16f * averageChildVelocity.y;
        }

        // Apply gentle repulsion between adjacent siblings only. Their radial
        // ordering is preserved, and the work stays linear in child count.
        std::unordered_set<NodeId> affectedParents;
        affectedParents.reserve(repo.physics.size());
        for (const auto& [id, state] : repo.physics) {
            (void)state;
            const GraphNode* node = repo.graph.GetNode(id);
            if (node && node->parentId != 0) affectedParents.insert(node->parentId);
        }
        for (NodeId parentId : affectedParents) {
            const GraphNode* owner = repo.graph.GetNode(parentId);
            if (!owner) continue;
            const auto& siblings = owner->children;
            for (std::size_t i = 0; i + 1 < siblings.size(); ++i) {
                const NodeId id = siblings[i];
                const NodeId nextId = siblings[i + 1];
                auto state = repo.physics.find(id);
                auto nextState = repo.physics.find(nextId);
                const NodeLayout* aLayout = repo.layout.GetLayout(id);
                const NodeLayout* bLayout = repo.layout.GetLayout(nextId);
                if (state == repo.physics.end() || nextState == repo.physics.end() ||
                    !aLayout || !bLayout || !aLayout->visible || !bLayout->visible) continue;

                const Vector2 a{aLayout->center.x + state->second.offset.x,
                    aLayout->center.y + state->second.offset.y};
                    const Vector2 b{bLayout->center.x + nextState->second.offset.x,
                        bLayout->center.y + nextState->second.offset.y};
                        const float dx = b.x - a.x;
                        const float dy = b.y - a.y;
                        const float distanceSq = dx*dx + dy*dy;
                        const float minimum = 0.42f * (std::max(aLayout->width, aLayout->height) +
                        std::max(bLayout->width, bLayout->height));
                        if (distanceSq < minimum * minimum && distanceSq > 0.001f) {
                            const float distance = std::sqrt(distanceSq);
                            const float strength = REPULSION_STRENGTH * (minimum - distance) / minimum;
                            const Vector2 push{(dx / distance) * strength, (dy / distance) * strength};
                            forces[id].x -= push.x;
                            forces[id].y -= push.y;
                            forces[nextId].x += push.x;
                            forces[nextId].y += push.y;
                        }
            }
        }

        for (auto& [id, state] : repo.physics) {
            if (id == activelyDraggedNodeId) {
                state.offset = {0.0f, 0.0f};
                state.velocity = {0.0f, 0.0f};
                continue;
            }
            if (forces.find(id) == forces.end()) continue;
            const Vector2 force = forces[id];
            const NodeLayout* nodeLayout = repo.layout.GetLayout(id);
            if (!nodeLayout) continue;
            const float mass = 1.0f + std::max(0.0f,
                                               static_cast<float>(nodeLayout->depth - 1)) * 0.12f;
                                               state.velocity.x += (force.x / mass - BASE_DAMPING * state.velocity.x) * dt;
                                               state.velocity.y += (force.y / mass - BASE_DAMPING * state.velocity.y) * dt;
                                               state.offset.x += state.velocity.x * dt;
                                               state.offset.y += state.velocity.y * dt;
        }
    }

    bool active = false;
    for (auto it = repo.physics.begin(); it != repo.physics.end();) {
        const NodeLayout* layout = repo.layout.GetLayout(it->first);
        if (!layout || !layout->visible) {
            it = repo.physics.erase(it);
            continue;
        }
        const NodePhysicsState& state = it->second;
        if (std::fabs(state.offset.x) < POSITION_EPSILON &&
            std::fabs(state.offset.y) < POSITION_EPSILON &&
            std::fabs(state.velocity.x) < VELOCITY_EPSILON &&
            std::fabs(state.velocity.y) < VELOCITY_EPSILON) {
            it = repo.physics.erase(it);
            } else {
                active = true;
                ++it;
            }
    }
    repo.physicsActive = active || !repo.physics.empty();
    return repo.physicsActive;
}

void ApplyRepositoryDragDisplacement(RepositoryInstance& repo, Vector2 displacement, NodeId draggedNodeId)
{
    if (displacement.x == 0.0f && displacement.y == 0.0f) return;

    const GraphNode* draggedNode = repo.graph.GetNode(draggedNodeId);
    if (!draggedNode) return;

    // Keep an explicit zero-offset physics entry for the dragged anchor. Its
    // descendants can then read it as their moving parent during propagation.
    repo.physics.try_emplace(draggedNodeId);

    // The repository origin moves with the dragged node. Counter-offset every
    // other visible node so they do not all move immediately with the origin.
    // Their offsets are then relaxed by the parent/child spring system, which
    // creates the actual travelling wave through the hierarchy.
    for (const auto& [id, layout] : repo.layout.GetLayouts()) {
        if (!layout.visible || id == draggedNodeId) continue;

        NodePhysicsState& state = repo.physics[id];
        state.offset.x -= displacement.x;
        state.offset.y -= displacement.y;
    }

    // The dragged node's immediate parent is the first node in the chain to
    // follow. It receives only part of the counter-offset, so its net movement
    // is a fraction of the dragged node's movement. Its own parent follows it
    // through child-to-parent coupling on subsequent physics updates.
    constexpr float PARENT_FOLLOW = 0.42f;
    if (draggedNode->parentId != 0) {
        NodePhysicsState& parentState = repo.physics[draggedNode->parentId];
        parentState.offset.x += displacement.x * PARENT_FOLLOW;
        parentState.offset.y += displacement.y * PARENT_FOLLOW;
    }

    // When the root is dragged there is no parent to start the upward chain.
    // Its children are left counter-offset and naturally follow the root via
    // the existing parent-to-child spring coupling.
    repo.physicsActive = !repo.physics.empty();
}

// Spring the repository origin toward the mouse-driven target. The actual
// movement is applied to the rest of the graph as a displacement, so the
// hierarchy keeps its existing trailing/secondary spring motion.
bool UpdateRepositoryDragSpring(RepositoryInstance& repo, float deltaTime,
                                bool applyDragDisplacement, NodeId draggedNodeId)
{
    if (!repo.dragSpringActive) return false;

    // Exponential ease-out: large movement when far from the target,
    // progressively smaller movement as the repository approaches it.
    constexpr float DRAG_RESPONSE = 12.0f;
    constexpr float POSITION_EPSILON = 0.08f;

    const float dt = std::clamp(deltaTime, 0.0f, 1.0f / 20.0f);
    const float alpha = 1.0f - std::exp(-DRAG_RESPONSE * dt);

    const Vector2 displacement{
        repo.dragTargetOrigin.x - repo.origin.x,
        repo.dragTargetOrigin.y - repo.origin.y
    };

    const Vector2 movement{
        displacement.x * alpha,
        displacement.y * alpha
    };

    repo.origin.x += movement.x;
    repo.origin.y += movement.y;

    if (applyDragDisplacement)
        ApplyRepositoryDragDisplacement(repo, movement, draggedNodeId);

    const float dx = repo.dragTargetOrigin.x - repo.origin.x;
    const float dy = repo.dragTargetOrigin.y - repo.origin.y;
    if (std::fabs(dx) < POSITION_EPSILON &&
        std::fabs(dy) < POSITION_EPSILON) {
        repo.origin = repo.dragTargetOrigin;
    repo.dragVelocity = {0, 0};
    repo.dragSpringActive = false;
        }

        return repo.dragSpringActive;
}

void StartLayoutAnimation(RepositoryInstance& repo,
                          const std::unordered_map<NodeId, NodeLayout>& oldLayouts,
                          NodeId highlightedDirectory = NodeId{})
{
    constexpr float DURATION = 0.35f;

    // Animate nodes that are visible in the new layout.
    for (const auto& [id, targetLayout] : repo.layout.GetLayouts()) {
        if (!targetLayout.visible) continue;

        Vector2 start{};
        auto previousAnimation = repo.animations.find(id);
        auto previousLayout = oldLayouts.find(id);
        if (previousAnimation != repo.animations.end()) start = previousAnimation->second.current;
        else if (previousLayout != oldLayouts.end() && previousLayout->second.visible)
            start = {previousLayout->second.center.x, previousLayout->second.center.y};
        else {
            const GraphNode* node = repo.graph.GetNode(id);
            start = node ? GetCurrentNodePosition(repo, node->parentId) : Vector2{0, 0};
        }

        Vector2 target{targetLayout.center.x, targetLayout.center.y};
        NodeAnimation animation;
        animation.start = start;
        animation.target = target;
        animation.current = start;
        const bool wasVisible = previousLayout != oldLayouts.end() && previousLayout->second.visible;
        animation.startAlpha = (wasVisible || previousAnimation != repo.animations.end()) ? 1.0f : 0.0f;
        animation.targetAlpha = 1.0f;
        animation.alpha = animation.startAlpha;
        animation.startScale = previousAnimation != repo.animations.end()
        ? previousAnimation->second.scale : (wasVisible ? 1.0f : 0.0f);
        animation.targetScale = 1.0f;
        animation.scale = animation.startScale;
        animation.duration = DURATION;
        const float movementX = target.x - start.x;
        const float movementY = target.y - start.y;
        const float movementDistance = std::hypot(movementX, movementY);
        animation.active = (movementDistance > 0.1f || animation.startAlpha < 1.0f || animation.startScale < 1.0f);
        // Only the directory the user clicked is highlighted. Other nodes
        // retain their normal colours even when the layout moves them.
        animation.highlightMovement =
            highlightedDirectory != NodeId{} && id == highlightedDirectory &&
            wasVisible && movementDistance > 2.0f;
        animation.highlightActive = animation.highlightMovement;
        animation.highlightElapsed = 0.0f;
        animation.removing = false;
        if (!animation.active) { animation.current = target; animation.alpha = 1.0f; }
        repo.animations[id] = animation;
    }

    // Nodes removed by a collapse travel back to their parent's current position and fade out.
    for (const auto& [id, oldLayout] : oldLayouts) {
        if (!oldLayout.visible || repo.layout.GetLayout(id)) continue;
        const GraphNode* node = repo.graph.GetNode(id);
        if (!node) continue;

        Vector2 start{oldLayout.center.x, oldLayout.center.y};
        auto previousAnimation = repo.animations.find(id);
        if (previousAnimation != repo.animations.end()) start = previousAnimation->second.current;
        Vector2 target = GetCurrentNodePosition(repo, node->parentId);

        NodeAnimation animation;
        animation.start = start;
        animation.target = target;
        animation.current = start;
        animation.startAlpha = 1.0f;
        animation.targetAlpha = 0.0f;
        animation.alpha = 1.0f;
        animation.startScale = previousAnimation != repo.animations.end()
        ? previousAnimation->second.scale : 1.0f;
        animation.targetScale = 0.0f;
        animation.scale = animation.startScale;
        animation.duration = DURATION;
        animation.active = true;
        animation.removing = true;
        repo.animations[id] = animation;
    }
}

bool UpdateNodeAnimations(RepositoryInstance& repo, float deltaTime)
{
    bool anyActive = false;
    for (auto it = repo.animations.begin(); it != repo.animations.end();) {
        NodeAnimation& animation = it->second;
        if (animation.active) {
            animation.elapsed += deltaTime;
            const float t = std::clamp(animation.elapsed / animation.duration, 0.0f, 1.0f);
            const float eased = EaseOutCubic(t);
            animation.current = {
                animation.start.x + (animation.target.x - animation.start.x) * eased,
                animation.start.y + (animation.target.y - animation.start.y) * eased
            };
            animation.alpha = animation.startAlpha + (animation.targetAlpha - animation.startAlpha) * eased;
            animation.scale = animation.startScale + (animation.targetScale - animation.startScale) * eased;
            if (t >= 1.0f) {
                animation.current = animation.target;
                animation.alpha = animation.targetAlpha;
                animation.scale = animation.targetScale;
                animation.active = false;
            } else anyActive = true;
        }

        // Keep the movement glow visible briefly after the node has landed,
        // then fade it out while the node stays at its final position.
        if (animation.highlightActive && !animation.active && !animation.removing) {
            animation.highlightElapsed += deltaTime;
            constexpr float HIGHLIGHT_HOLD = 0.50f;
            constexpr float HIGHLIGHT_FADE = 0.65f;
            if (animation.highlightElapsed < HIGHLIGHT_HOLD + HIGHLIGHT_FADE)
                anyActive = true;
            else
                animation.highlightActive = false;
        }

        if (animation.removing && !animation.active) it = repo.animations.erase(it);
        else ++it;
    }
    return anyActive;
}

// ============================================================
// POINTER STATE
// ============================================================

enum class PointerState {
    Idle,
    HoveringNode,
    DraggingCanvas
};

enum class CursorStyle {
    Unknown,
    Grab,
    Grabbing,
    Default,
    Pointer
};

PointerState pointerState = PointerState::Idle;
CursorStyle currentCursor = CursorStyle::Unknown;

bool draggingCanvas = false;
bool draggingRepository = false;
Vector2 repositoryDragOffset = { 0, 0 };
Vector2 previousMousePosition = { 0, 0 };

constexpr int LEFT_BUTTON_MASK = 1;
constexpr int RIGHT_BUTTON_MASK = 2;
constexpr int MIDDLE_BUTTON_MASK = 4;

constexpr int PAN_BUTTON_MASK =
LEFT_BUTTON_MASK | MIDDLE_BUTTON_MASK;

// ============================================================
// FONT CONFIGURATION
// ============================================================

constexpr int MAX_CACHED_FONTS = 24;

const int FONT_WEIGHTS[] = {
    400, 500, 600, 700
};

const int FONT_SIZES[] = {
    1, 2, 3, 4, 5, 6, 7, 8,
    10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32,
    36, 40, 44, 48, 52, 56, 60, 64,
    72, 80, 88, 96, 104, 112, 120, 128,
    144, 160, 176, 192, 208, 224, 240, 256,
    288, 320, 352, 384, 416, 448, 480, 512
};

struct FontEntry {
    Font font;
    int weightIndex;
    int size;
    uint64_t lastUsed;
};

std::vector<FontEntry> fontCache;
uint64_t fontUsageCounter = 0;

// ============================================================
// FONT CACHE
// ============================================================

int GetWeightIndex(int weight)
{
    switch (weight) {
        case 500: return 1;
        case 600: return 2;
        case 700: return 3;
        default:  return 0;
    }
}

int GetAtlasSize(float screenFontSize)
{
    float requiredSize = screenFontSize * 1.25f;

    for (int size : FONT_SIZES) {
        if (size >= requiredSize)
            return size;
    }

    return 512;
}

Font* GetFont(int weight, float screenFontSize)
{
    int weightIndex = GetWeightIndex(weight);
    int atlasSize = GetAtlasSize(screenFontSize);

    fontUsageCounter++;

    for (auto& entry : fontCache) {
        if (entry.weightIndex == weightIndex &&
            entry.size == atlasSize) {

            entry.lastUsed = fontUsageCounter;
        return &entry.font;
            }
    }

    char path[128];

    snprintf(
        path,
        sizeof(path),
             "assets/fonts/Quicksand-%d.ttf",
             FONT_WEIGHTS[weightIndex]
    );

    Font newFont = LoadFontEx(
        path,
        atlasSize,
        nullptr,
        0
    );

    if (newFont.texture.id == 0) {
        TraceLog(
            LOG_ERROR,
            "Failed to load font: %s",
            path
        );

        return nullptr;
    }

    SetTextureFilter(
        newFont.texture,
        TEXTURE_FILTER_BILINEAR
    );

    if (fontCache.size() >= MAX_CACHED_FONTS) {
        auto oldest = std::min_element(
            fontCache.begin(),
                                       fontCache.end(),
                                       [](const FontEntry& a, const FontEntry& b) {
                                           return a.lastUsed < b.lastUsed;
                                       }
        );

        UnloadFont(oldest->font);
        fontCache.erase(oldest);
    }

    fontCache.push_back({
        newFont,
        weightIndex,
        atlasSize,
        fontUsageCounter
    });

    return &fontCache.back().font;
}

// ============================================================
// TEXT RENDERING
// ============================================================

Vector2 MeasureTextSize(
    Font* font,
    const char* text,
    float fontSize
)
{
    return MeasureTextEx(
        *font,
        text,
        fontSize,
        0.5f
    );
}

// Keep the requested font size. If a label is too wide, shorten its content
// and append three dots rather than shrinking the text to fit the node/button.
std::string TruncateTextWithEllipsis(
    Font* font,
    const char* text,
    float fontSize,
    float maxWidth
)
{
    const std::string original = text ? text : "";
    if (original.empty() || maxWidth <= 0.0f)
        return "";

    if (MeasureTextSize(font, original.c_str(), fontSize).x <= maxWidth)
        return original;

    constexpr const char* ELLIPSIS = "...";
    const float ellipsisWidth = MeasureTextSize(font, ELLIPSIS, fontSize).x;
    if (ellipsisWidth > maxWidth)
        return "";

    // Advance by UTF-8 code point so truncation never leaves a broken
    // multi-byte character at the end of a repository or file name.
    std::size_t bestLength = 0;
    std::size_t offset = 0;
    while (offset < original.size()) {
        const unsigned char lead = static_cast<unsigned char>(original[offset]);
        std::size_t charLength = 1;
        if ((lead & 0xE0u) == 0xC0u) charLength = 2;
        else if ((lead & 0xF0u) == 0xE0u) charLength = 3;
        else if ((lead & 0xF8u) == 0xF0u) charLength = 4;
        if (offset + charLength > original.size())
            charLength = 1;
        offset += charLength;

        const std::string candidate = original.substr(0, offset) + ELLIPSIS;
        if (MeasureTextSize(font, candidate.c_str(), fontSize).x > maxWidth)
            break;
        bestLength = offset;
    }

    return original.substr(0, bestLength) + ELLIPSIS;
}

void DrawTextCentered(
    const char* text,
    Rectangle screenRect,
    int weight,
    float desiredFontSize,
    Color color
)
{
    if (!text || text[0] == '\0')
        return;

    if (screenRect.width <= 0 ||
        screenRect.height <= 0 ||
        desiredFontSize < 1.0f) {
        return;
    }

    const float maxWidth = screenRect.width * 0.88f;
    const float fontSize = desiredFontSize;

    Font* font = GetFont(weight, fontSize);
    if (!font)
        return;

    const std::string displayedText = TruncateTextWithEllipsis(
        font,
        text,
        fontSize,
        maxWidth
    );
    if (displayedText.empty())
        return;

    const Vector2 textSize = MeasureTextSize(
        font,
        displayedText.c_str(),
        fontSize
    );

    const Vector2 position = {
        screenRect.x + (screenRect.width - textSize.x) / 2.0f,
        screenRect.y + (screenRect.height - textSize.y) / 2.0f
    };

    DrawTextEx(
        *font,
        displayedText.c_str(),
        position,
        fontSize,
        0.5f,
        color
    );
}

void DrawWorldText(
    const char* text,
    Rectangle worldRect,
    int weight,
    float desiredFontSize,
    Color color
)
{
    Vector2 topLeft = GetWorldToScreen2D(
        { worldRect.x, worldRect.y },
        camera
    );

    Vector2 bottomRight = GetWorldToScreen2D(
        {
            worldRect.x + worldRect.width,
            worldRect.y + worldRect.height
        },
        camera
    );

    Rectangle screenRect = {
        topLeft.x,
        topLeft.y,
        bottomRight.x - topLeft.x,
        bottomRight.y - topLeft.y
    };

    DrawTextCentered(
        text,
        screenRect,
        weight,
        desiredFontSize * camera.zoom,
        color
    );
}

void DrawScreenText(
    const char* text,
    Vector2 position,
    int weight,
    float fontSize,
    Color color
)
{
    Font* font = GetFont(weight, fontSize);

    if (!font)
        return;

    DrawTextEx(
        *font,
        text,
        position,
        fontSize,
        0.5f,
        color
    );
}

// ============================================================
// NODE GEOMETRY HELPERS
// ============================================================

Rectangle GetNodeRectangle(const NodeLayout& layout)
{
    return {
        layout.center.x - layout.width * 0.5f,
        layout.center.y - layout.height * 0.5f,
        layout.width,
        layout.height
    };
}
NodeHandle GetNodeAtPosition(Vector2 mouseWorld)
{
    NodeHandle best;
    int bestDepth = -1;
    float bestArea = INFINITY;

    for (std::size_t i = 0; i < repositories.size(); ++i) {
        RepositoryInstance& repo = *repositories[i];
        const Vector2 local{mouseWorld.x - repo.origin.x, mouseWorld.y - repo.origin.y};
        std::vector<NodeId> physicsCandidates;
        const std::vector<NodeId>* candidates = nullptr;
        if (repo.physicsActive) {
            physicsCandidates.reserve(repo.visibleNodes.size());
            for (NodeId id : repo.visibleNodes) physicsCandidates.push_back(id);
            candidates = &physicsCandidates;
        } else {
            physicsCandidates = repo.spatialIndex.QueryPoint(local.x, local.y);
            candidates = &physicsCandidates;
        }

        for (NodeId id : *candidates) {
            const NodeLayout* nodeLayout = repo.layout.GetLayout(id);
            const GraphNode* node = repo.graph.GetNode(id);
            if (!nodeLayout || !node || !nodeLayout->visible) continue;

            const Vector2 nodeCenter = GetCurrentNodePosition(repo, id);
            const Rectangle nodeRect{nodeCenter.x - nodeLayout->width * 0.5f,
                nodeCenter.y - nodeLayout->height * 0.5f,
                nodeLayout->width, nodeLayout->height};
                const bool hit = node->IsRepository()
                ? CheckCollisionPointCircle(local, nodeCenter, nodeLayout->width * 0.5f)
                : CheckCollisionPointRec(local, nodeRect);
                const float area = nodeLayout->width * nodeLayout->height;
                if (hit && (nodeLayout->depth > bestDepth ||
                    (nodeLayout->depth == bestDepth && area < bestArea))) {
                    best = {static_cast<int>(i), id};
                bestDepth = nodeLayout->depth;
                bestArea = area;
                    }
        }
    }
    return best;
}

// ============================================================
// BROWSER MOUSE INPUT
// ============================================================

struct BrowserMouseInput {
    int buttons = 0;
    int pressed = 0;
    int released = 0;
};

BrowserMouseInput frameMouseInput;

// ============================================================
// INSTALL BROWSER INPUT LISTENERS
// ============================================================

// ============================================================
// TOUCH INPUT (mobile)
// ============================================================

float previousPinchDistance = 0.0f;
Vector2 previousTouchMidpoint{0, 0};
bool multiTouchActive = false;

EM_BOOL OnBrowserTouch(int eventType, const EmscriptenTouchEvent* event, void*)
{
    if (eventType == EMSCRIPTEN_EVENT_TOUCHSTART ||
        eventType == EMSCRIPTEN_EVENT_TOUCHMOVE) {
        if (event->numTouches >= 2) {
            const auto& a = event->touches[0];
            const auto& b = event->touches[1];
            const Vector2 midpoint{
                (a.targetX + b.targetX) * 0.5f,
                (a.targetY + b.targetY) * 0.5f
            };
            const float dx = b.targetX - a.targetX;
            const float dy = b.targetY - a.targetY;
            const float distance = std::sqrt(dx * dx + dy * dy);

            if (eventType == EMSCRIPTEN_EVENT_TOUCHMOVE && multiTouchActive &&
                previousPinchDistance > 1.0f && distance > 1.0f) {
                autoCameraPanActive = false;
                autoCameraZoomActive = false;
                const Vector2 before = GetScreenToWorld2D(midpoint, camera);
            const float ratio = distance / previousPinchDistance;
            camera.zoom = std::clamp(camera.zoom * ratio, 0.2f, 4.0f);
            const Vector2 after = GetScreenToWorld2D(midpoint, camera);
            camera.target.x += before.x - after.x;
            camera.target.y += before.y - after.y;

            camera.target.x -= (midpoint.x - previousTouchMidpoint.x) / camera.zoom;
            camera.target.y -= (midpoint.y - previousTouchMidpoint.y) / camera.zoom;
            needsRedraw = true;
                }

                previousPinchDistance = distance;
                previousTouchMidpoint = midpoint;
                multiTouchActive = true;

                // Disable the one-finger mouse gesture while pinching.
                // Also cancel any pending tap so a pinch cannot expand a node.
                pressedNode = {};
                draggingCanvas = false;
                draggingRepository = false;
                previousLeftButtonHeld = false;
                SetMousePosition((int)midpoint.x, (int)midpoint.y);
                EM_ASM({
                    window.__graphButtons = 0;
                    window.__graphPressed = 0;
                    window.__graphReleased = 0;
                });
                return EM_TRUE;
        }

        if (event->numTouches == 1 && !multiTouchActive) {
            const auto& touch = event->touches[0];
            SetMousePosition((int)touch.targetX, (int)touch.targetY);
            if (eventType == EMSCRIPTEN_EVENT_TOUCHSTART) {
                EM_ASM({ window.__graphButtons = 1; window.__graphPressed |= 1; });
            }
            return EM_TRUE;
        }
        }

        if (eventType == EMSCRIPTEN_EVENT_TOUCHEND ||
            eventType == EMSCRIPTEN_EVENT_TOUCHCANCEL) {
            // Do not use event->numTouches here to decide whether a finger is
            // still down. Depending on the browser/Emscripten event, TOUCHEND
            // can still report the finger that has just ended. Treating that as
            // an active one-finger gesture leaves multiTouchActive stuck true,
            // which prevents every later tap/drag from starting.
            // Preserve the pending press edge on TOUCHEND and queue a release
            // edge. A quick tap can begin and end between two rendered frames.
            if (eventType == EMSCRIPTEN_EVENT_TOUCHCANCEL) {
                EM_ASM({
                    window.__graphButtons = 0;
                    window.__graphPressed = 0;
                    window.__graphReleased = 0;
                });
            } else {
                EM_ASM({
                    window.__graphButtons = 0;
                    window.__graphReleased |= 1;
                });
            }
            multiTouchActive = false;
            previousPinchDistance = 0.0f;
            previousTouchMidpoint = {0, 0};

            // A cancelled gesture must not be interpreted as a click on the
            // next frame. A normal TOUCHEND deliberately keeps pressedNode and
            // previousLeftButtonHeld intact so UpdateCamera can process the
            // ordinary release/click transition.
            if (eventType == EMSCRIPTEN_EVENT_TOUCHCANCEL) {
                pressedNode = {};
                draggingCanvas = false;
                draggingRepository = false;
                previousLeftButtonHeld = false;
            }
            return EM_TRUE;
            }

            return EM_FALSE;
}

void SetupPointerTracking()
{
    EM_ASM({

        const canvas = document.getElementById("canvas");

        if (!canvas) {
            console.error("Graph canvas not found.");
            return;
        }

        canvas.setAttribute("tabindex", "0");
        canvas.style.outline = "none";
        canvas.addEventListener("pointerdown", () => canvas.focus());
        if (window.__graphInputInstalled)
            return;

        window.__graphInputInstalled = true;

        window.__graphButtons = 0;
        window.__graphPressed = 0;
        window.__graphReleased = 0;

        const LEFT = 1;
        const MIDDLE = 4;
        const PAN_MASK = LEFT | MIDDLE;

        canvas.addEventListener("pointerdown", (e) => {
            if (e.pointerType === "mouse") {
                try {
                    canvas.setPointerCapture(e.pointerId);
                } catch (_) {}
            }
        });

        window.addEventListener("mousedown", (e) => {

            if (e.target !== canvas &&
                !canvas.contains(e.target)) {
                return;
                }

                let bit = 0;

            if (e.button === 0) {
                bit = LEFT;
            }
            else if (e.button === 1) {
                bit = MIDDLE;
            }

            if (bit === 0)
                return;

            window.__graphButtons = e.buttons & PAN_MASK;
            window.__graphPressed |= bit;

            if (e.button === 1)
                e.preventDefault();

        }, true);

        window.addEventListener("mouseup", (e) => {
            window.__graphButtons = e.buttons & PAN_MASK;
            if (e.button === 0) window.__graphReleased |= LEFT;
            else if (e.button === 1) window.__graphReleased |= MIDDLE;
        }, true);

            window.addEventListener("mousemove", (e) => {
                window.__graphButtons = e.buttons & PAN_MASK;
            }, true);

            const clearInput = () => {
                window.__graphButtons = 0;
                window.__graphPressed = 0;
                window.__graphReleased = 0;
            };

            window.addEventListener("blur", clearInput);
            window.addEventListener("pagehide", clearInput);

            document.addEventListener("visibilitychange", () => {
                if (document.hidden)
                    clearInput();
            });

            canvas.addEventListener("auxclick", (e) => {
                if (e.button === 1)
                    e.preventDefault();
            });

            canvas.addEventListener("contextmenu", (e) => {
                e.preventDefault();
            });

            canvas.style.touchAction = "none";
    });
}

// ============================================================
// READ BROWSER INPUT
// ============================================================

BrowserMouseInput ReadBrowserMouseInput()
{
    int packed = EM_ASM_INT({

        const buttons =
        (window.__graphButtons || 0) & 7;

        const pressed =
        (window.__graphPressed || 0) & 7;

        const released =
        (window.__graphReleased || 0) & 7;

        window.__graphPressed = 0;
        window.__graphReleased = 0;

        return buttons | (pressed << 8) | (released << 16);
    });

    BrowserMouseInput input;

    input.buttons = packed & 7;
    input.pressed = (packed >> 8) & 7;
    input.released = (packed >> 16) & 7;

    return input;
}

// ============================================================
// CURSOR CONTROLLER
// ============================================================

void SetCanvasCursor(CursorStyle style)
{
    // Re-apply the browser cursor every frame. Raylib/Emscripten can update
    // the canvas cursor independently, so a cached C++ state is not enough.
    const char* cssCursor = "default";

    switch (style) {
        case CursorStyle::Grab:
            cssCursor = "grab";
            break;

        case CursorStyle::Grabbing:
            cssCursor = "grabbing";
            break;

        case CursorStyle::Default:
            cssCursor = "default";
            break;

        case CursorStyle::Pointer:
            cssCursor = "pointer";
            break;

        default:
            break;
    }

    EM_ASM({
        const cursor = UTF8ToString($0);
        const canvas = document.getElementById("canvas");

        // Use important inline styles so stage/canvas styles from the
        // Emscripten shell cannot overwrite the UI cursor state.
        if (canvas)
            canvas.style.setProperty("cursor", cursor, "important");
        if (document.documentElement)
            document.documentElement.style.setProperty("cursor", cursor, "important");
        if (document.body)
            document.body.style.setProperty("cursor", cursor, "important");
    }, cssCursor);

    currentCursor = style;
}

// ============================================================
// UPDATE POINTER STATE
// ============================================================

void UpdatePointerState(Vector2 mouse)
{
    // Repository controls use the normal browser arrow cursor, not the canvas
    // grab/hand cursor. The native URL input keeps its own text I-beam cursor.
    if (uiPointerCaptured) {
        pointerState = PointerState::Idle;
        // Popup surfaces keep the normal arrow. Only actionable controls use
        // the pointing-hand cursor; the HTML URL input supplies its own I-beam.
        SetCanvasCursor(uiPointerHoverClickable ? CursorStyle::Pointer : CursorStyle::Default);
        return;
    }

    if (draggingCanvas || draggingRepository) {
        pointerState = PointerState::DraggingCanvas;
        SetCanvasCursor(CursorStyle::Grabbing);
        return;
    }
    NodeHandle next = GetNodeAtPosition(GetScreenToWorld2D(mouse, camera));
    if (next != hoveredNode) { hoveredNode = next; needsRedraw = true; }
    const GraphNode* node = hoveredNode.IsValid()
    ? repositories[hoveredNode.repositoryIndex]->graph.GetNode(hoveredNode.nodeId) : nullptr;
    if (node) {
        pointerState = PointerState::HoveringNode;
        SetCanvasCursor(node->IsDirectory() && node->HasChildren() ? CursorStyle::Pointer : CursorStyle::Default);
    } else { pointerState = PointerState::Idle; SetCanvasCursor(CursorStyle::Grab); }
}

// ============================================================
// CAMERA CONTROLLER
// ============================================================

void UpdateCamera()
{
    if (uiPointerCaptured) {
        pressedNode = {};
        draggingCanvas = false;
        draggingRepository = false;
        previousLeftButtonHeld = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        return;
    }
    BrowserMouseInput input = frameMouseInput;
    const Vector2 mouse = GetMousePosition();
    const bool leftPressed = (input.pressed & LEFT_BUTTON_MASK) != 0;
    const bool middlePressed = (input.pressed & MIDDLE_BUTTON_MASK) != 0;
    const bool leftHeld = (input.buttons & LEFT_BUTTON_MASK) != 0;
    const bool middleHeld = (input.buttons & MIDDLE_BUTTON_MASK) != 0;
    const bool leftReleased = (input.released & LEFT_BUTTON_MASK) != 0;
    const bool panButtonHeld = leftHeld || middleHeld;
    const Vector2 mouseWorld = GetScreenToWorld2D(mouse, camera);

    if (leftPressed) {
        pressedNode = GetNodeAtPosition(mouseWorld);
        nodePressPosition = mouse;
        nodePressMoved = false;
        if (pressedNode.IsValid()) {
            RepositoryInstance& repo = *repositories[pressedNode.repositoryIndex];
            const GraphNode* node = repo.graph.GetNode(pressedNode.nodeId);
            // Any node can be used as the drag anchor. Preserve the pointer's
            // offset from that node so the selected node, not the repo centre,
            // stays under the pointer while the rest of the hierarchy springs.
            if (node) {
                const Vector2 nodeLocal = GetCurrentNodePosition(repo, pressedNode.nodeId);
                repositoryDragOffset = {
                    mouseWorld.x - (repo.origin.x + nodeLocal.x),
                    mouseWorld.y - (repo.origin.y + nodeLocal.y)
                };
                repo.dragTargetOrigin = repo.origin;
                repo.dragVelocity = {0, 0};
                repo.dragSpringActive = false;
            }
            needsRedraw = true;
        } else {
            draggingCanvas = true;
            previousMousePosition = mouse;
        }
    }

    if (middlePressed && !draggingCanvas && !draggingRepository) {
        // Middle-clicking a graph node opens its corresponding GitHub page
        // in a new tab. Middle-clicking empty canvas retains the pan gesture.
        const NodeHandle middleNode = GetNodeAtPosition(mouseWorld);
        if (middleNode.IsValid()) {
            const GraphNode* node =
                repositories[middleNode.repositoryIndex]->graph.GetNode(middleNode.nodeId);
            if (node && !node->url.empty()) {
                OpenGitHubUrl(node->url.c_str(), 1);
            }
        } else {
            draggingCanvas = true;
            previousMousePosition = mouse;
        }
    }

    if (pressedNode.IsValid() && leftHeld) {
        const float dx = mouse.x - nodePressPosition.x;
        const float dy = mouse.y - nodePressPosition.y;
        if (dx*dx + dy*dy > CLICK_DRAG_THRESHOLD*CLICK_DRAG_THRESHOLD) {
            nodePressMoved = true;
            const GraphNode* node = repositories[pressedNode.repositoryIndex]->graph.GetNode(pressedNode.nodeId);
            if (node) draggingRepository = true;
        }
    }

    if (draggingRepository && leftHeld && pressedNode.IsValid()) {
        RepositoryInstance& repo = *repositories[pressedNode.repositoryIndex];
        const NodeLayout* draggedLayout = repo.layout.GetLayout(pressedNode.nodeId);
        if (draggedLayout) {
            // Move the repository origin to keep the selected node under the
            // pointer. Other nodes are counter-offset and then follow through
            // the hierarchy spring system, one connected level at a time.
            const Vector2 anchorLocal = GetCurrentNodePosition(repo, pressedNode.nodeId);
            repo.dragTargetOrigin = {
                mouseWorld.x - repositoryDragOffset.x - anchorLocal.x,
                mouseWorld.y - repositoryDragOffset.y - anchorLocal.y
            };
            repo.dragSpringActive = true;
            needsRedraw = true;
        }
    }

    if (draggingCanvas) {
        Vector2 delta{mouse.x-previousMousePosition.x, mouse.y-previousMousePosition.y};
        if (delta.x != 0 || delta.y != 0) {
            autoCameraPanActive = false;
            autoCameraZoomActive = false;
            camera.target.x -= delta.x/camera.zoom;
            camera.target.y -= delta.y/camera.zoom;
            needsRedraw = true;
        }
        previousMousePosition = mouse;
        if (!panButtonHeld) draggingCanvas = false;
    }

    if (((previousLeftButtonHeld && !leftHeld) || leftReleased) && pressedNode.IsValid()) {
        NodeHandle released = GetNodeAtPosition(GetScreenToWorld2D(mouse, camera));
        if (!nodePressMoved && released == pressedNode) {
            RepositoryInstance& repo = *repositories[pressedNode.repositoryIndex];
            GraphNode* node = repo.graph.GetNode(pressedNode.nodeId);
            NodeId highlightedDirectory{};
            if (node && node->IsRepository()) {
                bool wasExpanded = node->isExpanded;
                std::vector<NodeId> pending = node->children;
                while (!pending.empty()) {
                    NodeId id = pending.back(); pending.pop_back();
                    GraphNode* child = repo.graph.GetNode(id);
                    if (!child) continue;
                    if (child->IsDirectory()) repo.graph.SetExpanded(id, false);
                    for (NodeId childId : child->children) pending.push_back(childId);
                }
                repo.graph.SetExpanded(node->id, !wasExpanded);
            } else if (node && node->IsDirectory() && node->HasChildren()) {
                const bool expanding = !node->isExpanded;
                repo.graph.SetExpanded(node->id, expanding);
                highlightedDirectory = node->id;
            }
            const auto previousLayouts = repo.layout.GetLayouts();
            repo.layout.Calculate(repo.graph);
            StartLayoutAnimation(repo, previousLayouts, highlightedDirectory);

            // Frame the expanded subtree when opening. When closing, frame
            // the collapsed directory together with its visible siblings.
            if (highlightedDirectory != NodeId{}) {
                const bool nowExpanded = node && node->isExpanded;
                ScheduleDirectoryCamera(
                    repo, highlightedDirectory,
                    repo.layout.GetLayouts(), nowExpanded);
            }
            repo.RebuildSpatialIndex();
            needsRedraw = true;
        }
        pressedNode = {};
        draggingRepository = false;
        needsRedraw = true;
    }

    previousLeftButtonHeld = leftHeld;
    float wheel = GetMouseWheelMove();
    if (wheel != 0) {
        autoCameraPanActive = false;
        autoCameraZoomActive = false;
        Vector2 before = GetScreenToWorld2D(mouse, camera);
        camera.zoom = std::clamp(camera.zoom + wheel*0.1f, 0.2f, 4.0f);
        Vector2 after = GetScreenToWorld2D(mouse, camera);
        camera.target.x += before.x-after.x;
        camera.target.y += before.y-after.y;
        needsRedraw = true;
    }
    UpdatePointerState(mouse);
}

// ============================================================
// BROWSER RESIZE
// ============================================================

void HandleBrowserResize(int width, int height)
{
    if (width <= 0 || height <= 0)
        return;

    emscripten_set_canvas_element_size(
        "#canvas",
        width,
        height
    );

    SetWindowSize(width, height);

    camera.offset = {
        width / 2.0f,
        height / 2.0f
    };

    needsRedraw = true;
}

EM_BOOL OnBrowserResize(
    int eventType,
    const EmscriptenUiEvent* event,
    void* userData
)
{
    HandleBrowserResize(
        event->windowInnerWidth,
        event->windowInnerHeight
    );

    return EM_TRUE;
}

// ============================================================
// VIEWPORT VISIBILITY + LOD
// ============================================================

struct WorldViewport { float left, top, right, bottom; };

WorldViewport GetWorldViewport()
{
    const Vector2 a = GetScreenToWorld2D({0.0f, 0.0f}, camera);
    const Vector2 b = GetScreenToWorld2D(
        {(float)GetScreenWidth(), (float)GetScreenHeight()}, camera);
    return {std::min(a.x, b.x), std::min(a.y, b.y),
        std::max(a.x, b.x), std::max(a.y, b.y)};
}

void ScheduleDirectoryCamera(
    const RepositoryInstance& repo, NodeId directoryId,
    const std::unordered_map<NodeId, NodeLayout>& layouts,
    bool includeDescendants)
{
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float screenHeight = static_cast<float>(GetScreenHeight());
    if (screenWidth <= 0.0f || screenHeight <= 0.0f) return;

    float left = INFINITY, top = INFINITY;
    float right = -INFINITY, bottom = -INFINITY;
    std::vector<NodeId> pending{directoryId};

    // On collapse, include the directory's siblings so the camera returns
    // to a useful overview of the surrounding branch rather than zooming
    // tightly into the now-collapsed directory.
    if (!includeDescendants) {
        const GraphNode* directory = repo.graph.GetNode(directoryId);
        const GraphNode* parent = directory
            ? repo.graph.GetNode(directory->parentId) : nullptr;
        if (parent) {
            for (NodeId siblingId : parent->children) {
                if (siblingId != directoryId)
                    pending.push_back(siblingId);
            }
        }
    }

    while (!pending.empty()) {
        const NodeId id = pending.back();
        pending.pop_back();
        const auto it = layouts.find(id);
        if (it != layouts.end() && it->second.visible) {
            const NodeLayout& item = it->second;
            left = std::min(left, item.center.x - item.width * 0.5f);
            right = std::max(right, item.center.x + item.width * 0.5f);
            top = std::min(top, item.center.y - item.height * 0.5f);
            bottom = std::max(bottom, item.center.y + item.height * 0.5f);
        }
        if (includeDescendants) {
            const GraphNode* graphNode = repo.graph.GetNode(id);
            if (graphNode) {
                for (NodeId childId : graphNode->children)
                    pending.push_back(childId);
            }
        }
    }
    if (!std::isfinite(left) || !std::isfinite(top)) return;

    const float boundsWidth = std::max(1.0f, right - left);
    const float boundsHeight = std::max(1.0f, bottom - top);
    const Vector2 boundsCenter{
        (left + right) * 0.5f + repo.origin.x,
        (top + bottom) * 0.5f + repo.origin.y
    };

    // Leave breathing room around the framed content. Automatic framing may
    // zoom out as needed, but never zooms in beyond the normal 1x threshold;
    // users remain free to zoom in manually afterward.
    constexpr float framingMargin = 1.30f;
    constexpr float MAX_AUTOMATIC_ZOOM = 1.0f;
    const float fitX = screenWidth / (boundsWidth * framingMargin);
    const float fitY = screenHeight / (boundsHeight * framingMargin);
    autoCameraZoomTarget = std::clamp(
        std::min(fitX, fitY), 0.2f, MAX_AUTOMATIC_ZOOM);

    // Keep the framed content slightly left/up of dead center, matching the
    // existing camera-follow preference while ensuring the subtree fits.
    constexpr float targetFraction = 0.45f;
    const Vector2 desiredScreen{
        screenWidth * targetFraction, screenHeight * targetFraction
    };
    const Vector2 offsetCorrection{
        (desiredScreen.x - camera.offset.x) / autoCameraZoomTarget,
        (desiredScreen.y - camera.offset.y) / autoCameraZoomTarget
    };
    autoCameraPanTarget = {
        boundsCenter.x - offsetCorrection.x,
        boundsCenter.y - offsetCorrection.y
    };
    autoCameraPanActive = true;
    autoCameraZoomActive = true;
}

bool UpdateAutoCameraPan(float deltaTime)
{
    if (draggingCanvas || draggingRepository)
        return false;

    if (!autoCameraPanActive && !autoCameraZoomActive) return false;

    // Ease framing and camera movement together; graph layout animation remains
    // independent and untouched.
    const float blend = 1.0f - std::exp(-5.5f * deltaTime);
    if (autoCameraPanActive) {
        camera.target.x += (autoCameraPanTarget.x - camera.target.x) * blend;
        camera.target.y += (autoCameraPanTarget.y - camera.target.y) * blend;
        const float dx = autoCameraPanTarget.x - camera.target.x;
        const float dy = autoCameraPanTarget.y - camera.target.y;
        if (dx * dx + dy * dy < 0.25f) {
            camera.target = autoCameraPanTarget;
            autoCameraPanActive = false;
        }
    }
    if (autoCameraZoomActive) {
        camera.zoom += (autoCameraZoomTarget - camera.zoom) * blend;
        if (std::fabs(autoCameraZoomTarget - camera.zoom) < 0.001f) {
            camera.zoom = autoCameraZoomTarget;
            autoCameraZoomActive = false;
        }
    }
    return autoCameraPanActive || autoCameraZoomActive;
}

bool IntersectsViewport(float x, float y, float width, float height,
                        const WorldViewport& view)
{
    return x <= view.right && x + width >= view.left &&
    y <= view.bottom && y + height >= view.top;
}

void PrepareVisibleNodes()
{
    const WorldViewport view = GetWorldViewport();
    for (auto& repoPtr : repositories) {
        RepositoryInstance& repo = *repoPtr;
        repo.visibleNodes.clear();
        const SpatialBounds localView{
            view.left - repo.origin.x, view.top - repo.origin.y,
            view.right - view.left, view.bottom - view.top
        };
        repo.visibleNodes = repo.spatialIndex.QueryRect(localView);

        // Include spring-displaced nodes at their current positions, even when
        // their resting layout positions are outside the viewport.
        for (const auto& [id, physics] : repo.physics) {
            const NodeLayout* layout = repo.layout.GetLayout(id);
            if (!layout || !layout->visible) continue;
            const float x = layout->center.x + physics.offset.x + repo.origin.x;
            const float y = layout->center.y + physics.offset.y + repo.origin.y;
            if (IntersectsViewport(x - layout->width * 0.5f,
                y - layout->height * 0.5f,
                layout->width, layout->height, view))
                repo.visibleNodes.push_back(id);
        }

        // Include an animated node when its current position is visible, even
        // if its final layout position is outside the viewport.
        for (const auto& [id, animation] : repo.animations) {
            if (!animation.active) continue;
            const GraphNode* node = repo.graph.GetNode(id);
            const NodeLayout* layout = repo.layout.GetLayout(id);
            if (!node || !layout) continue;
            const float w = layout->width, h = layout->height;
            if (IntersectsViewport(animation.current.x + repo.origin.x - w*0.5f,
                animation.current.y + repo.origin.y - h*0.5f,
                w, h, view))
                repo.visibleNodes.push_back(id);
        }

        std::sort(repo.visibleNodes.begin(), repo.visibleNodes.end());
        repo.visibleNodes.erase(std::unique(repo.visibleNodes.begin(), repo.visibleNodes.end()),
                                repo.visibleNodes.end());
        std::sort(repo.visibleNodes.begin(), repo.visibleNodes.end(), [&](NodeId a, NodeId b) {
            const NodeLayout* la = repo.layout.GetLayout(a);
            const NodeLayout* lb = repo.layout.GetLayout(b);
            return la && lb ? la->depth > lb->depth : a < b;
        });
    }
}

int GetCircleSegments(float screenRadius)
{
    if (screenRadius < 12.0f) return 8;
    if (screenRadius < 28.0f) return 12;
    if (screenRadius < 64.0f) return 20;
    if (screenRadius < 120.0f) return 28;
    return 40;
}

int GetCornerSegments(float screenHeight)
{
    if (screenHeight < 18.0f) return 2;
    if (screenHeight < 36.0f) return 3;
    if (screenHeight < 72.0f) return 5;
    return 8;
}

// ============================================================
// BACKGROUND DOTS
// ============================================================

void DrawBackgroundDots()
{
    // Preserve the original world-space grid: both spacing and dot radius
    // scale naturally with camera zoom. Only iterate over dots that can be
    // visible in the current viewport.
    constexpr float spacing = 40.0f;
    constexpr float dotRadius = 1.2f;
    constexpr float minimumVisibleScreenRadius = 0.75f;

    // At extreme zoom-out, dots become sub-pixel and contribute little or
    // nothing visually. Skip the entire grid pass before calculating viewport
    // bounds or iterating over grid coordinates. The world-space grid itself
    // remains unchanged, so dots retain their natural camera scaling.
    if (dotRadius * camera.zoom < minimumVisibleScreenRadius)
        return;

    // Convert all four screen corners to world space so the bounds remain
    // correct even if camera rotation is introduced later.
    const Vector2 corners[] = {
        GetScreenToWorld2D({0.0f, 0.0f}, camera),
        GetScreenToWorld2D({(float)GetScreenWidth(), 0.0f}, camera),
        GetScreenToWorld2D({0.0f, (float)GetScreenHeight()}, camera),
        GetScreenToWorld2D({(float)GetScreenWidth(), (float)GetScreenHeight()}, camera)
    };

    float minX = corners[0].x;
    float maxX = corners[0].x;
    float minY = corners[0].y;
    float maxY = corners[0].y;

    for (const Vector2& corner : corners) {
        minX = std::min(minX, corner.x);
        maxX = std::max(maxX, corner.x);
        minY = std::min(minY, corner.y);
        maxY = std::max(maxY, corner.y);
    }

    // Include a radius-sized margin so dots whose centres are just outside
    // the viewport but whose edges are visible are still drawn.
    const int startX = (int)floorf((minX - dotRadius) / spacing);
    const int endX = (int)ceilf((maxX + dotRadius) / spacing);
    const int startY = (int)floorf((minY - dotRadius) / spacing);
    const int endY = (int)ceilf((maxY + dotRadius) / spacing);

    const Color dotColor = {65, 70, 82, 150};

    for (int x = startX; x <= endX; ++x) {
        for (int y = startY; y <= endY; ++y) {
            DrawCircleV({x * spacing, y * spacing}, dotRadius, dotColor);
        }
    }
}

// ============================================================
// GRAPH SHAPES
// ============================================================

void DrawLayoutEdge(Vector2 start, Vector2 end,
                    const NodeLayout& layout,
                    float thickness, Color color)
{
    const float dx = end.x - start.x;
    const float dy = end.y - start.y;
    const float length = std::hypot(dx, dy);
    const Vector2 normal = length > 0.001f
        ? Vector2{-dy / length, dx / length}
        : Vector2{0.0f, 0.0f};

    if (!layout.edgeRoute.empty()) {
        // Route points are stored relative to the edge's own coordinate frame,
        // so they follow the animated endpoints without recomputing the route.
        Vector2 previous = start;
        for (const EdgeRoutePoint& routePoint : layout.edgeRoute) {
            const Vector2 point{
                start.x + dx * routePoint.along + normal.x * routePoint.offset,
                start.y + dy * routePoint.along + normal.y * routePoint.offset
            };
            DrawLineEx(previous, point, thickness, color);
            previous = point;
        }
        DrawLineEx(previous, end, thickness, color);
        return;
    }

    if (!layout.hasEdgeBend) {
        DrawLineEx(start, end, thickness, color);
        return;
    }

    // The bend is stored relative to the edge midpoint, so it continues to
    // behave naturally while the two endpoint nodes are being animated.
    const Vector2 control{
        (start.x + end.x) * 0.5f + layout.edgeBend.x,
        (start.y + end.y) * 0.5f + layout.edgeBend.y
    };

    constexpr int segments = 20;
    Vector2 previous = start;
    for (int i = 1; i <= segments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(segments);
        const float inverse = 1.0f - t;
        const float a = inverse * inverse;
        const float b = 2.0f * inverse * t;
        const float c = t * t;
        const Vector2 point{
            a * start.x + b * control.x + c * end.x,
            a * start.y + b * control.y + c * end.y
        };
        DrawLineEx(previous, point, thickness, color);
        previous = point;
    }
}

// Top-level branches establish a colour family. Nested directories receive
// both a restrained hue shift and a depth-aware lightness variant; files inherit
// their containing directory's exact colour. The shifts stay modest and every
// result is constrained for readable white text.
Color GetBranchColor(const Graph& graph, const GraphNode* node)
{
    // Directories use a darker, subtly shifted version of their branch colour,
    // while files retain the brighter shade for clear hierarchy.
    auto styleDirectory = [](Color color) {
        const float r = color.r;
        const float g = color.g;
        const float b = color.b;
        color.r = static_cast<unsigned char>(std::clamp(
            (0.90f * r + 0.06f * g + 0.04f * b) * 0.72f, 0.0f, 255.0f));
        color.g = static_cast<unsigned char>(std::clamp(
            (0.04f * r + 0.91f * g + 0.05f * b) * 0.72f, 0.0f, 255.0f));
        color.b = static_cast<unsigned char>(std::clamp(
            (0.03f * r + 0.10f * g + 0.87f * b) * 0.72f, 0.0f, 255.0f));
        return color;
    };
    if (!node) return Color{65, 150, 110, 255};
    if (node->IsRepository()) return Color{75, 125, 220, 255};

    static constexpr Color branchPalette[] = {
        {48, 126, 103, 255},  // teal green
        {91, 111, 166, 255},  // muted blue
        {145, 91, 145, 255},  // muted purple
        {166, 105, 61, 255},  // amber
        {54, 126, 143, 255},  // cyan teal
        {151, 82, 105, 255},  // rose
        {111, 125, 62, 255},  // olive
        {105, 91, 157, 255},  // violet
        {157, 105, 119, 255}, // dusty pink
        {65, 126, 119, 255},  // sea green
        {145, 119, 57, 255},  // ochre
        {76, 105, 151, 255}   // slate blue
    };

    const GraphNode* root = graph.GetRoot();
    if (!root) return branchPalette[0];

    // Find the first node below the repository root: this selects the hue family.
    const GraphNode* branch = node;
    while (branch && branch->parentId != root->id && branch->parentId != 0)
        branch = graph.GetNode(branch->parentId);
    if (!branch) return branchPalette[0];

    std::size_t branchIndex = 0;
    for (; branchIndex < root->children.size(); ++branchIndex)
        if (root->children[branchIndex] == branch->id) break;
    if (branchIndex >= root->children.size()) branchIndex = 0;

    Color base = branchPalette[branchIndex %
        (sizeof(branchPalette) / sizeof(branchPalette[0]))];

    // A file takes the exact shade of its containing directory.
    const GraphNode* shadeNode = node->IsFile() ? graph.GetNode(node->parentId) : node;
    if (!shadeNode || shadeNode->IsRepository() || shadeNode->id == branch->id)
        return node->IsDirectory() ? styleDirectory(base) : base;

    const GraphNode* parent = graph.GetNode(shadeNode->parentId);
    if (!parent) return base;

    std::size_t directoryOrdinal = 0;
    for (NodeId siblingId : parent->children) {
        const GraphNode* sibling = graph.GetNode(siblingId);
        if (!sibling || !sibling->IsDirectory()) continue;
        if (siblingId == shadeNode->id) break;
        ++directoryOrdinal;
    }

    // Determine nesting depth below the top-level branch. Depth rotates the
    // shade sequence so nested levels do not repeat the same visual pattern.
    int depth = 0;
    const GraphNode* cursor = shadeNode;
    while (cursor && cursor->id != branch->id && cursor->parentId != 0) {
        cursor = graph.GetNode(cursor->parentId);
        if (cursor && cursor->id != branch->id) ++depth;
    }

    // Distinct but restrained lightness and hue offsets make nested sibling
    // directories easier to tell apart without abandoning their branch family.
    static constexpr float lightnessLevels[] = {
        0.315f, 0.385f, 0.345f, 0.405f, 0.295f, 0.365f, 0.395f, 0.330f
    };
    static constexpr float hueOffsets[] = {
        -14.0f, 12.0f, -6.0f, 18.0f, -19.0f, 7.0f, 15.0f, -11.0f
    };
    const std::size_t shadeIndex = (directoryOrdinal +
        static_cast<std::size_t>(std::max(depth - 1, 0) * 3)) %
        (sizeof(lightnessLevels) / sizeof(lightnessLevels[0]));
    float targetL = lightnessLevels[shadeIndex];
    const float hueOffset = hueOffsets[shadeIndex] +
        ((depth % 2 == 0) ? 5.0f : 0.0f);

    // Convert the branch colour to HSL. Small hue shifts distinguish nested
    // directories while keeping them recognizably related to the top-level hue.
    const float r = base.r / 255.0f;
    const float g = base.g / 255.0f;
    const float b = base.b / 255.0f;
    const float maxC = std::max({r, g, b});
    const float minC = std::min({r, g, b});
    const float delta = maxC - minC;
    float h = 0.0f;
    float l = (maxC + minC) * 0.5f;
    float sat = 0.0f;
    if (delta > 0.0001f) {
        sat = delta / (1.0f - std::fabs(2.0f * l - 1.0f));
        if (maxC == r) h = 60.0f * std::fmod((g - b) / delta, 6.0f);
        else if (maxC == g) h = 60.0f * ((b - r) / delta + 2.0f);
        else h = 60.0f * ((r - g) / delta + 4.0f);
        if (h < 0.0f) h += 360.0f;
    }
    h = std::fmod(h + hueOffset + 360.0f, 360.0f);
    sat = std::min(0.84f, sat * 1.08f);

    auto hslToRgb = [](float hue, float saturation, float lightness) {
        const float c = (1.0f - std::fabs(2.0f * lightness - 1.0f)) * saturation;
        const float x = c * (1.0f - std::fabs(std::fmod(hue / 60.0f, 2.0f) - 1.0f));
        const float m = lightness - c * 0.5f;
        float rr = 0.0f, gg = 0.0f, bb = 0.0f;
        if (hue < 60.0f) { rr = c; gg = x; }
        else if (hue < 120.0f) { rr = x; gg = c; }
        else if (hue < 180.0f) { gg = c; bb = x; }
        else if (hue < 240.0f) { gg = x; bb = c; }
        else if (hue < 300.0f) { rr = x; bb = c; }
        else { rr = c; bb = x; }
        return Color{
            static_cast<unsigned char>(std::clamp((rr + m) * 255.0f, 0.0f, 255.0f)),
            static_cast<unsigned char>(std::clamp((gg + m) * 255.0f, 0.0f, 255.0f)),
            static_cast<unsigned char>(std::clamp((bb + m) * 255.0f, 0.0f, 255.0f)), 255};
    };

    auto whiteContrast = [](Color c) {
        auto linear = [](float channel) {
            channel /= 255.0f;
            return channel <= 0.04045f ? channel / 12.92f
                : std::pow((channel + 0.055f) / 1.055f, 2.4f);
        };
        const float luminance = 0.2126f * linear(c.r) +
            0.7152f * linear(c.g) + 0.0722f * linear(c.b);
        return 1.05f / (luminance + 0.05f);
    };

    Color result = hslToRgb(h, sat, targetL);
    while (whiteContrast(result) < 4.6f && targetL > 0.25f) {
        targetL -= 0.008f;
        result = hslToRgb(h, sat, targetL);
    }
    return node->IsDirectory() ? styleDirectory(result) : result;
}

// A restrained white mix makes the node/edge's existing hue look brighter
// without turning it white. The effect starts strongest and fades with travel.
Color BrightenForMovement(Color color, float amount)
{
    amount = std::clamp(amount, 0.0f, 0.36f);
    color.r = static_cast<unsigned char>(color.r + (255 - color.r) * amount);
    color.g = static_cast<unsigned char>(color.g + (255 - color.g) * amount);
    color.b = static_cast<unsigned char>(color.b + (255 - color.b) * amount);
    return color;
}

float GetMovementHighlight(const NodeAnimation& animation)
{
    if (!animation.highlightMovement || !animation.highlightActive || animation.removing)
        return 0.0f;

    constexpr float TRAVEL_GLOW = 0.30f;
    constexpr float HIGHLIGHT_HOLD = 0.50f;
    constexpr float HIGHLIGHT_FADE = 0.65f;

    if (animation.active) return TRAVEL_GLOW;
    const float fadeT = std::clamp(
        (animation.highlightElapsed - HIGHLIGHT_HOLD) / HIGHLIGHT_FADE,
        0.0f, 1.0f);
    return TRAVEL_GLOW * (1.0f - EaseOutCubic(fadeT));
}

void DrawGraphShapes()
{
    const bool leftHeld = (frameMouseInput.buttons & LEFT_BUTTON_MASK) != 0;
    const WorldViewport view = GetWorldViewport();
    auto darken = [](Color c, float amount) { return Color{(unsigned char)(c.r*(1-amount)), (unsigned char)(c.g*(1-amount)), (unsigned char)(c.b*(1-amount)), c.a}; };

    for (std::size_t i = 0; i < repositories.size(); ++i) {
        RepositoryInstance& repo = *repositories[i];

        // Draw edges first, using the animated positions of both endpoints.
        for (const auto& [id, nodeLayout] : repo.layout.GetLayouts()) {
            const GraphNode* node = repo.graph.GetNode(id);
            if (!node || node->IsRepository()) continue;
            const NodeLayout* parentLayout = repo.layout.GetLayout(node->parentId);
            if (!parentLayout) continue;

            Vector2 childLocal = GetCurrentNodePosition(repo, id);
            Vector2 parentLocal = GetCurrentNodePosition(repo, node->parentId);
            const Vector2 startWorld{parentLocal.x + repo.origin.x, parentLocal.y + repo.origin.y};
            const Vector2 endWorld{childLocal.x + repo.origin.x, childLocal.y + repo.origin.y};
            const float edgeDx = endWorld.x - startWorld.x;
            const float edgeDy = endWorld.y - startWorld.y;
            const float edgeLength = std::hypot(edgeDx, edgeDy);
            const Vector2 edgeNormal = edgeLength > 0.001f
                ? Vector2{-edgeDy / edgeLength, edgeDx / edgeLength}
                : Vector2{0.0f, 0.0f};
            float minX = std::min(startWorld.x, endWorld.x);
            float minY = std::min(startWorld.y, endWorld.y);
            float maxX = std::max(startWorld.x, endWorld.x);
            float maxY = std::max(startWorld.y, endWorld.y);
            auto includeEdgePoint = [&](Vector2 point) {
                minX = std::min(minX, point.x);
                minY = std::min(minY, point.y);
                maxX = std::max(maxX, point.x);
                maxY = std::max(maxY, point.y);
            };
            if (!nodeLayout.edgeRoute.empty()) {
                for (const EdgeRoutePoint& routePoint : nodeLayout.edgeRoute) {
                    includeEdgePoint({
                        startWorld.x + edgeDx * routePoint.along + edgeNormal.x * routePoint.offset,
                        startWorld.y + edgeDy * routePoint.along + edgeNormal.y * routePoint.offset
                    });
                }
            } else if (nodeLayout.hasEdgeBend) {
                includeEdgePoint({
                    (startWorld.x + endWorld.x) * 0.5f + nodeLayout.edgeBend.x,
                    (startWorld.y + endWorld.y) * 0.5f + nodeLayout.edgeBend.y
                });
            }
            if (!IntersectsViewport(minX - 3.0f, minY - 3.0f,
                maxX - minX + 6.0f, maxY - minY + 6.0f, view)) continue;
            float alpha = 1.0f;
            auto childAnimation = repo.animations.find(id);
            if (childAnimation != repo.animations.end()) alpha = childAnimation->second.alpha;
            auto parentAnimation = repo.animations.find(node->parentId);
            if (parentAnimation != repo.animations.end()) alpha = std::min(alpha, parentAnimation->second.alpha);
            Color edgeColor{100, 110, 130, (unsigned char)(alpha * 210.0f)};
            // Only the incoming edge belonging to the highlighted directory
            // receives the colour lift. Its child edges stay at normal brightness.
            const float edgeHighlight = childAnimation != repo.animations.end()
                ? GetMovementHighlight(childAnimation->second) : 0.0f;
            edgeColor = BrightenForMovement(edgeColor, edgeHighlight);
            DrawLayoutEdge(startWorld, endWorld, nodeLayout,
                           node->IsDirectory() ? 3.0f : 2.0f, edgeColor);
        }

        // Edges for nodes currently travelling back into a collapsing parent.
        for (const auto& [id, animation] : repo.animations) {
            if (!animation.removing) continue;
            const GraphNode* node = repo.graph.GetNode(id);
            if (!node) continue;
            Vector2 parentLocal = GetCurrentNodePosition(repo, node->parentId);
            const float minX = std::min(parentLocal.x, animation.current.x) + repo.origin.x;
            const float minY = std::min(parentLocal.y, animation.current.y) + repo.origin.y;
            const float maxX = std::max(parentLocal.x, animation.current.x) + repo.origin.x;
            const float maxY = std::max(parentLocal.y, animation.current.y) + repo.origin.y;
            if (!IntersectsViewport(minX - 3.0f, minY - 3.0f,
                maxX - minX + 6.0f, maxY - minY + 6.0f, view)) continue;
            Color edgeColor{100,110,130,(unsigned char)(210.0f*animation.alpha)};
            DrawLineEx({parentLocal.x+repo.origin.x,parentLocal.y+repo.origin.y},
                       {animation.current.x+repo.origin.x,animation.current.y+repo.origin.y},
                       node->IsDirectory()?3.0f:2.0f,edgeColor);
        }

        // Draw collapsing nodes first so their parent is always rendered above them.
        for (const auto& [id, animation] : repo.animations) {
            if (!animation.removing) continue;
            const GraphNode* node = repo.graph.GetNode(id);
            if (!node) continue;
            const float width = (node->IsFile() ? 90.0f : (node->IsRepository() ? 100.0f : 110.0f)) * animation.scale;
            const float height = (node->IsFile() ? 34.0f : (node->IsRepository() ? 100.0f : 42.0f)) * animation.scale;
            if (animation.scale <= 0.001f) continue;
            Color fill = GetBranchColor(repo.graph, node);
            fill.a = static_cast<unsigned char>(255 * animation.alpha);
            Vector2 center{animation.current.x+repo.origin.x, animation.current.y+repo.origin.y};
            Rectangle rect{center.x-width*0.5f,center.y-height*0.5f,width,height};
            if (!IntersectsViewport(rect.x, rect.y, rect.width, rect.height, view)) continue;
            if (node->IsFile() && width*camera.zoom < 2.5f) continue;
            if (node->IsFile()) {
                DrawRectangleRec(rect, fill);
            } else {
                const float roundness = node->IsDirectory() ? 1.0f : 0.5f;
                DrawRectangleRounded(rect, roundness,
                                     GetCornerSegments(height * camera.zoom), fill);
            }
        }

        // Destination hint for the one directory the user clicked:
        // show its final footprint while it travels, then a short expanding
        // landing ring. The hint uses that directory's own branch colour.
        for (const auto& [id, animation] : repo.animations) {
            if (!animation.highlightMovement || !animation.highlightActive ||
                animation.removing) continue;
            const GraphNode* node = repo.graph.GetNode(id);
            const NodeLayout* layout = repo.layout.GetLayout(id);
            if (!node || !node->IsDirectory() || !layout) continue;

            const float width = layout->width;
            const float height = layout->height;
            const float roundness = 1.0f;
            const Vector2 targetCenter{
                animation.target.x + repo.origin.x,
                animation.target.y + repo.origin.y
            };
            Color hintColor = GetBranchColor(repo.graph, node);

            if (animation.active) {
                // A translucent outline marks the exact destination.
                hintColor.a = 155;
                Rectangle targetRect{
                    targetCenter.x - width * 0.5f,
                    targetCenter.y - height * 0.5f,
                    width, height
                };
                DrawRectangleRoundedLinesEx(
                    targetRect, roundness,
                    GetCornerSegments(height * camera.zoom),
                    2.0f / std::max(camera.zoom, 0.25f),
                    hintColor
                );
            } else {
                // After arrival, the outline expands gently and fades.
                constexpr float HOLD = 0.50f;
                constexpr float FADE = 0.65f;
                const float t = std::clamp(
                    (animation.highlightElapsed - HOLD) / FADE, 0.0f, 1.0f);
                const float eased = EaseOutCubic(t);
                const float expansion = 5.0f + 13.0f * eased;
                hintColor.a = static_cast<unsigned char>(150.0f * (1.0f - eased));
                Rectangle landingRect{
                    targetCenter.x - width * 0.5f - expansion,
                    targetCenter.y - height * 0.5f - expansion,
                    width + expansion * 2.0f,
                    height + expansion * 2.0f
                };
                DrawRectangleRoundedLinesEx(
                    landingRect, roundness,
                    GetCornerSegments((height + expansion * 2.0f) * camera.zoom),
                    2.0f / std::max(camera.zoom, 0.25f),
                    hintColor
                );
            }
        }

        // Draw deepest nodes first and ancestors last. This keeps children on a
        // lower visual layer while they emerge from behind their parent.
        for (NodeId id : repo.visibleNodes) {
            const NodeLayout* nodeLayout = repo.layout.GetLayout(id);
            const GraphNode* node = repo.graph.GetNode(id);
            if (!node || !nodeLayout) continue;
            Vector2 local = GetCurrentNodePosition(repo, id);
            float alpha = 1.0f;
            auto animation = repo.animations.find(id);
            if (animation != repo.animations.end()) alpha = animation->second.alpha;
            NodeHandle handle{static_cast<int>(i), id};
            const bool hovered = handle == hoveredNode;
            const bool pressed = handle == pressedNode && leftHeld;
            Color base = GetBranchColor(repo.graph, node);
            base.a = (unsigned char)(base.a * alpha);
            const float scale = animation != repo.animations.end() ? animation->second.scale : 1.0f;
            if (scale <= 0.001f) continue;
            const float width = nodeLayout->width * scale;
            const float height = nodeLayout->height * scale;
            Vector2 center{local.x + repo.origin.x, local.y + repo.origin.y};
            Rectangle rect{center.x-width*0.5f, center.y-height*0.5f, width, height};
            const float roundness = node->IsFile() ? 0.0f : 1.0f;
            if (hovered && alpha > 0.95f) {
                Color outline = darken(base, 0.38f);
                if (node->IsRepository()) DrawCircleSector(center, width*0.5f+4, 0.0f, 360.0f,
                    GetCircleSegments((width*0.5f+4)*camera.zoom), outline);
                else {
                    Rectangle r = rect; r.x -= 3; r.y -= 3; r.width += 6; r.height += 6;
                    if (node->IsFile()) DrawRectangleRec(r, outline);
                    else DrawRectangleRounded(r, roundness,
                        GetCornerSegments(height * camera.zoom), outline);
                }
            }
            base = BrightenForMovement(base, animation != repo.animations.end()
                ? GetMovementHighlight(animation->second) : 0.0f);
            Color fill = pressed ? darken(base, 0.42f) : base;
            // At extreme zoom-out, tiny file nodes add clutter without useful detail.
            if (node->IsFile() && width * camera.zoom < 2.5f) continue;
            if (node->IsRepository()) {
                DrawCircleSector(center, width * 0.5f, 0.0f, 360.0f,
                    GetCircleSegments(width * 0.5f * camera.zoom), fill);
            } else if (node->IsFile()) {
                DrawRectangleRec(rect, fill);
            } else {
                DrawRectangleRounded(rect, roundness,
                    GetCornerSegments(height * camera.zoom), fill);
            }
        }
    }
}

void DrawGraphText()
{
    for (const auto& repoPtr : repositories) {
        const RepositoryInstance& repo = *repoPtr;

        // Collapsing labels are drawn before current parent labels, so they
        // cannot visually cover the parent as they travel back into it.
        for (const auto& [id, animation] : repo.animations) {
            if (!animation.removing) continue;
            const GraphNode* node = repo.graph.GetNode(id);
            if (!node) continue;
            const float width = (node->IsFile() ? 90.0f : 110.0f) * animation.scale;
            const float height = (node->IsFile() ? 34.0f : 42.0f) * animation.scale;
            if (animation.scale <= 0.001f) continue;
            Rectangle rect{animation.current.x+repo.origin.x-width*0.5f,
                animation.current.y+repo.origin.y-height*0.5f,width,height};
                const WorldViewport textView = GetWorldViewport();
                if (!IntersectsViewport(rect.x, rect.y, rect.width, rect.height, textView)) continue;
                // Keep a collapsing child's label hidden while it is still
                // underneath its parent. Reveal it only as it clears the parent.
                const float travelX = animation.start.x - animation.target.x;
            const float travelY = animation.start.y - animation.target.y;
            const float totalTravel = std::sqrt(travelX * travelX + travelY * travelY);
            const float remainingX = animation.current.x - animation.target.x;
            const float remainingY = animation.current.y - animation.target.y;
            const float remainingTravel = std::sqrt(remainingX * remainingX + remainingY * remainingY);
            const float travelRatio = totalTravel > 0.01f
            ? std::clamp(remainingTravel / totalTravel, 0.0f, 1.0f) : 0.0f;
            const float revealT = std::clamp((travelRatio - 0.25f) / 0.55f, 0.0f, 1.0f);
            const float reveal = revealT * revealT * (3.0f - 2.0f * revealT);
            if (rect.height * camera.zoom >= 13.0f)
                DrawWorldText(node->name.c_str(), rect, node->IsDirectory()?600:400, 15.0f * animation.scale,
                              Color{255,255,255,(unsigned char)(255*animation.alpha*reveal)});
        }

        // Labels follow the same back-to-front depth order as node shapes.
        for (NodeId id : repo.visibleNodes) {
            const NodeLayout* nodeLayout = repo.layout.GetLayout(id);
            const GraphNode* node = repo.graph.GetNode(id);
            if (!node || !nodeLayout) continue;
            Vector2 local = GetCurrentNodePosition(repo, id);
            float scale = 1.0f;
            float alpha = 1.0f;
            auto animation = repo.animations.find(id);
            if (animation != repo.animations.end()) {
                alpha = animation->second.alpha;
                scale = animation->second.scale;
            }
            if (scale <= 0.001f) continue;
            const float textWidth = nodeLayout->width * scale;
            const float textHeight = nodeLayout->height * scale;
            Rectangle rect{local.x + repo.origin.x - textWidth*0.5f,
                local.y + repo.origin.y - textHeight*0.5f,
                textWidth, textHeight};
                // Newly emerging labels should appear only after the child has
                // moved clear of its parent, keeping text on the same visual layer.
                float reveal = 1.0f;
                if (animation != repo.animations.end() && animation->second.active && !animation->second.removing) {
                    const GraphNode* parent = repo.graph.GetNode(node->parentId);
                    const NodeLayout* parentLayout = repo.layout.GetLayout(node->parentId);
                    if (parent && parentLayout) {
                        const Vector2 start = animation->second.start;
                        const Vector2 target = animation->second.target;
                        const float totalX = target.x - start.x;
                        const float totalY = target.y - start.y;
                        const float totalDistance = std::sqrt(totalX * totalX + totalY * totalY);
                        const float movedX = local.x - start.x;
                        const float movedY = local.y - start.y;
                        const float movedDistance = std::sqrt(movedX * movedX + movedY * movedY);
                        const float travelRatio = totalDistance > 0.01f
                        ? std::clamp(movedDistance / totalDistance, 0.0f, 1.0f) : 1.0f;
                        const float revealT = std::clamp((travelRatio - 0.25f) / 0.55f, 0.0f, 1.0f);
                        reveal = revealT * revealT * (3.0f - 2.0f * revealT);
                    }
                }
                // Labels below a readable screen-space size are omitted.
                if (nodeLayout->height * camera.zoom < 13.0f) continue;
                Color textColor{255,255,255,(unsigned char)(255*alpha*reveal)};
            int weight = node->IsRepository() ? 700 : (node->IsDirectory() ? 600 : 400);
            float size = node->IsRepository() ? 17.0f : (node->IsDirectory() ? 16.0f : 15.0f);
            DrawWorldText(node->name.c_str(), rect, weight, size * scale, textColor);
        }


    }
}

// ============================================================
// REPOSITORY MANAGEMENT UI + GITHUB API
// ============================================================

Rectangle GetRepositoryButtonRect() {
    if (GetScreenWidth() < 520)
        return { static_cast<float>(GetScreenWidth()) - 214.0f, 16.0f, 126.0f, 40.0f };
    return { static_cast<float>(GetScreenWidth()) - 306.0f, 16.0f, 174.0f, 42.0f };
}

Rectangle GetAddButtonRect() {
    if (GetScreenWidth() < 520)
        return { static_cast<float>(GetScreenWidth()) - 80.0f, 16.0f, 64.0f, 40.0f };
    return { static_cast<float>(GetScreenWidth()) - 124.0f, 16.0f, 108.0f, 42.0f };
}

bool PointInRect(Vector2 point, Rectangle rect) {
    return CheckCollisionPointRec(point, rect);
}

std::string LowerAscii(std::string value);

bool ParseGitHubRepositoryUrl(const std::string& input, std::string& owner, std::string& name) {
    std::string value = input;
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return false;
    const auto last = value.find_last_not_of(" \t\r\n");
    value = value.substr(first, last - first + 1);

    const std::string loweredValue = LowerAscii(value);
    const std::string prefixes[] = {
        "https://www.github.com/",
        "http://www.github.com/",
        "https://github.com/",
        "http://github.com/",
        "github.com/"
    };
    bool foundPrefix = false;
    for (const std::string& prefix : prefixes) {
        if (loweredValue.rfind(prefix, 0) == 0) {
            value.erase(0, prefix.size());
            foundPrefix = true;
            break;
        }
    }
    if (!foundPrefix) return false;

    // Accept a repository page URL as well as URLs with a branch/path suffix.
    const std::size_t query = value.find_first_of("?#");
    if (query != std::string::npos) value.resize(query);
    while (!value.empty() && value.back() == '/') value.pop_back();

    const std::size_t slash = value.find('/');
    if (slash == std::string::npos) return false;
    owner = value.substr(0, slash);
    std::string remainder = value.substr(slash + 1);
    const std::size_t nextSlash = remainder.find('/');
    name = nextSlash == std::string::npos ? remainder : remainder.substr(0, nextSlash);
    if (name.size() > 4 && name.substr(name.size() - 4) == ".git")
        name.resize(name.size() - 4);

    auto validPart = [](const std::string& part) {
        if (part.empty() || part == "." || part == "..") return false;
        for (unsigned char c : part) {
            const bool allowed = (c >= 'a' && c <= 'z') ||
                                 (c >= 'A' && c <= 'Z') ||
                                 (c >= '0' && c <= '9') ||
                                 c == '-' || c == '_' || c == '.';
            if (!allowed) return false;
        }
        return true;
    };
    return validPart(owner) && validPart(name);
}

std::string LowerAscii(std::string value) {
    for (char& c : value) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return value;
}

std::string EncodeUrlComponent(const std::string& value) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(value.size());
    for (unsigned char c : value) {
        const bool safe = (c >= 'a' && c <= 'z') ||
                          (c >= 'A' && c <= 'Z') ||
                          (c >= '0' && c <= '9') ||
                          c == '-' || c == '_' || c == '.' || c == '~';
        if (safe) encoded.push_back(static_cast<char>(c));
        else {
            encoded.push_back('%');
            encoded.push_back(hex[c >> 4]);
            encoded.push_back(hex[c & 0x0F]);
        }
    }
    return encoded;
}

std::string EncodeRepositoryPath(const std::string& path) {
    std::string encoded;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t slash = path.find('/', start);
        const std::size_t end = slash == std::string::npos ? path.size() : slash;
        if (!encoded.empty()) encoded.push_back('/');
        encoded += EncodeUrlComponent(path.substr(start, end - start));
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return encoded;
}

struct GitHubTreeEntry {
    std::string path;
    bool isDirectory = false;
};

Graph BuildGitHubRepositoryGraph(const std::string& owner,
                                 const std::string& name,
                                 const std::string& branch,
                                 const std::vector<GitHubTreeEntry>& entries) {
    Graph graph;
    const std::string baseUrl = "https://github.com/" + owner + "/" + name;
    const NodeId rootId = graph.AddNode(
        0, NodeType::Repository, name, "", baseUrl);
    graph.SetExpanded(rootId, true);

    std::unordered_map<std::string, NodeId> directoryIds;
    directoryIds.emplace("", rootId);

    auto makeWebUrl = [&](bool directory, const std::string& path) {
        return baseUrl + (directory ? "/tree/" : "/blob/") +
               EncodeUrlComponent(branch) + "/" + EncodeRepositoryPath(path);
    };

    std::function<NodeId(const std::string&)> ensureDirectory;
    ensureDirectory = [&](const std::string& path) -> NodeId {
        const auto existing = directoryIds.find(path);
        if (existing != directoryIds.end()) return existing->second;

        const std::size_t slash = path.find_last_of('/');
        const std::string parentPath = slash == std::string::npos
            ? "" : path.substr(0, slash);
        const std::string directoryName = slash == std::string::npos
            ? path : path.substr(slash + 1);
        if (directoryName.empty()) return rootId;

        const NodeId parentId = ensureDirectory(parentPath);
        const NodeId directoryId = graph.AddNode(
            parentId, NodeType::Directory, directoryName, path,
            makeWebUrl(true, path));
        if (directoryId != 0) directoryIds.emplace(path, directoryId);
        return directoryId;
    };

    std::vector<GitHubTreeEntry> sortedEntries = entries;
    std::sort(sortedEntries.begin(), sortedEntries.end(),
        [](const GitHubTreeEntry& a, const GitHubTreeEntry& b) {
            if (a.path == b.path) return a.isDirectory && !b.isDirectory;
            return a.path < b.path;
        });

    for (const GitHubTreeEntry& entry : sortedEntries) {
        if (entry.path.empty() || entry.path.front() == '/') continue;
        if (entry.isDirectory) {
            ensureDirectory(entry.path);
            continue;
        }

        const std::size_t slash = entry.path.find_last_of('/');
        const std::string parentPath = slash == std::string::npos
            ? "" : entry.path.substr(0, slash);
        const std::string fileName = slash == std::string::npos
            ? entry.path : entry.path.substr(slash + 1);
        if (fileName.empty()) continue;
        const NodeId parentId = ensureDirectory(parentPath);
        graph.AddNode(parentId, NodeType::File, fileName, entry.path,
                      makeWebUrl(false, entry.path));
    }

    return graph;
}

// The browser performs the HTTP requests so the WebAssembly application can
// use GitHub's public API without embedding a token or blocking the main loop.
EM_JS(void, FetchGitHubRepository, (const char* ownerPtr, const char* repoPtr, int requestId), {
    const owner = UTF8ToString(ownerPtr);
    const repo = UTF8ToString(repoPtr);
    const apiRoot = "https://api.github.com/repos/" +
        encodeURIComponent(owner) + "/" + encodeURIComponent(repo);
    const headers = {
        "Accept": "application/vnd.github+json",
        "X-GitHub-Api-Version": "2022-11-28"
    };

    const reportFailure = (message) => {
        const size = lengthBytesUTF8(message) + 1;
        const messagePtr = _malloc(size);
        stringToUTF8(message, messagePtr, size);
        Module._OnGitHubFetchFailed(requestId, messagePtr);
        _free(messagePtr);
    };

    const allocateText = (value) => {
        const size = lengthBytesUTF8(value) + 1;
        const ptr = _malloc(size);
        stringToUTF8(value, ptr, size);
        return ptr;
    };

    const getJson = async (url) => {
        let response;
        try {
            response = await fetch(url, { method: "GET", headers });
        } catch (error) {
            throw new Error("Could not reach GitHub. Check your internet connection and try again.");
        }

        let body = {};
        try { body = await response.json(); } catch (_) {}
        if (!response.ok) {
            if (response.status === 404) {
                throw new Error("Repository not found, or it is private. Only public repositories can be loaded without login.");
            }
            if (response.status === 403 || response.status === 429) {
                const remaining = response.headers.get("x-ratelimit-remaining");
                const reset = response.headers.get("x-ratelimit-reset");
                if (remaining === "0" && reset) {
                    const resetTime = new Date(Number(reset) * 1000).toLocaleTimeString();
                    throw new Error("GitHub's unauthenticated API limit has been reached. Try again after " + resetTime + ".");
                }
                throw new Error("GitHub temporarily rate-limited this request. Please try again shortly.");
            }
            const detail = body && typeof body.message === "string" ? body.message : "";
            throw new Error(detail ? "GitHub API error: " + detail : "GitHub returned HTTP " + response.status + ".");
        }
        return body;
    };

    (async () => {
        try {
            const metadata = await getJson(apiRoot);
            const branch = metadata && typeof metadata.default_branch === "string"
                ? metadata.default_branch : "";

            // A newly created, empty public repository may not have a branch yet.
            // It is still a valid repository, so load its root node with no children.
            let entries = [];
            const repositorySize = Number(metadata && metadata.size);
            if (!branch || repositorySize === 0) {
                if (!branch && repositorySize !== 0) {
                    throw new Error("GitHub did not return a default branch for this repository.");
                }
            } else {
                const treeUrl = apiRoot + "/git/trees/" + encodeURIComponent(branch) + "?recursive=1";
                let treeResponse;
                try {
                    treeResponse = await getJson(treeUrl);
                } catch (error) {
                    if (error && error.message && error.message.startsWith("Repository not found")) {
                        throw new Error("Could not read the default branch tree. The repository may be empty or its default branch may have changed.");
                    }
                    throw error;
                }
                if (!Array.isArray(treeResponse.tree) || !treeResponse.sha) {
                    throw new Error("GitHub returned an unexpected repository tree response.");
                }

                if (!treeResponse.truncated) {
                    entries = treeResponse.tree
                        .filter(item => item && typeof item.path === "string" &&
                            (item.type === "tree" || item.type === "blob" || item.type === "commit"))
                        .map(item => ({ path: item.path, type: item.type === "tree" ? 1 : 2 }));
                } else {
                    // GitHub caps recursive tree responses at 100,000 entries / 7 MB.
                    // Fall back to walking individual tree objects, with a per-load
                    // request ceiling to avoid burning the unauthenticated API quota.
                    const requestLimit = 45;
                    let treeRequests = 0;
                    const visited = new Set();
                    const walkTree = async (treeSha, prefix) => {
                        // The same Git tree object can be referenced from two
                        // different paths, so include the path in this key.
                        const visitKey = prefix + ":" + treeSha;
                        if (visited.has(visitKey)) return;
                        visited.add(visitKey);
                        treeRequests += 1;
                        if (treeRequests > requestLimit) {
                            throw new Error("This repository has a very large tree. Loading it would require too many unauthenticated GitHub API requests. Try a smaller repository or try again later.");
                        }
                        const payload = await getJson(apiRoot + "/git/trees/" + encodeURIComponent(treeSha));
                        if (!Array.isArray(payload.tree) || payload.truncated) {
                            throw new Error("GitHub could not return one of this repository's directories completely.");
                        }
                        for (const item of payload.tree) {
                            if (!item || typeof item.path !== "string") continue;
                            const path = prefix ? prefix + "/" + item.path : item.path;
                            if (item.type === "tree") {
                                entries.push({ path, type: 1 });
                                if (entries.length > 100000) {
                                    throw new Error("This repository has more than 100,000 tree entries, which is beyond the current visualizer limit.");
                                }
                                if (item.sha) await walkTree(item.sha, path);
                            } else if (item.type === "blob" || item.type === "commit") {
                                entries.push({ path, type: 2 });
                                if (entries.length > 100000) {
                                    throw new Error("This repository has more than 100,000 tree entries, which is beyond the current visualizer limit.");
                                }
                            }
                        }
                    };
                    await walkTree(treeResponse.sha, "");
                }
            }

            // Pack entries as: one-byte type, four-byte little-endian UTF-8
            // path length, then the path bytes. This avoids JSON parsing in C++.
            const encoder = new TextEncoder();
            const encoded = entries.map(entry => ({ type: entry.type, bytes: encoder.encode(entry.path) }));
            let totalBytes = 0;
            for (const entry of encoded) totalBytes += 5 + entry.bytes.length;
            const dataPtr = _malloc(Math.max(1, totalBytes));
            let offset = 0;
            for (const entry of encoded) {
                const length = entry.bytes.length;
                HEAPU8[dataPtr + offset++] = entry.type;
                HEAPU8[dataPtr + offset++] = length & 0xFF;
                HEAPU8[dataPtr + offset++] = (length >>> 8) & 0xFF;
                HEAPU8[dataPtr + offset++] = (length >>> 16) & 0xFF;
                HEAPU8[dataPtr + offset++] = (length >>> 24) & 0xFF;
                HEAPU8.set(entry.bytes, dataPtr + offset);
                offset += length;
            }
            const branchPtr = allocateText(branch);
            Module._OnGitHubFetchSucceeded(requestId, branchPtr, dataPtr, totalBytes);
            _free(branchPtr);
            _free(dataPtr);
        } catch (error) {
            const message = error && error.message
                ? error.message
                : "An unexpected error occurred while loading this repository.";
            reportFailure(message);
        }
    })();
});



void AddLoadedGitHubRepository(const std::string& owner,
                               const std::string& name,
                               const std::string& branch,
                               const std::vector<GitHubTreeEntry>& entries) {
    const float x = (repositories.size() % 2 == 0 ? -1.0f : 1.0f) *
                    (650.0f + 180.0f * static_cast<float>(repositories.size() / 2));
    Graph graph = BuildGitHubRepositoryGraph(owner, name, branch, entries);
    repositories.push_back(std::make_unique<RepositoryInstance>(std::move(graph), Vector2{x, 0.0f}));
    repositoryOwners.push_back(owner);
    repositoryNames.push_back(name);
    selectedRepositoryIndex = static_cast<int>(repositories.size()) - 1;
    camera.target = repositories.back()->origin;
    autoCameraPanActive = false;
    autoCameraZoomActive = false;
    repositoryUrlInput.clear();
    repositoryInputError.clear();
    repositoryFetchInProgress = false;
    repositoryPopup = RepositoryPopup::None;
    needsRedraw = true;
}

extern "C" {
EMSCRIPTEN_KEEPALIVE void OnGitHubFetchFailed(int requestId, const char* message) {
    if (requestId != repositoryFetchRequestId) return;
    repositoryFetchInProgress = false;
    repositoryInputError = message && *message
        ? message : "GitHub could not load this repository.";
    needsRedraw = true;
}

EMSCRIPTEN_KEEPALIVE void OnGitHubFetchSucceeded(int requestId,
                                                 const char* branch,
                                                 const unsigned char* data,
                                                 int dataLength) {
    if (requestId != repositoryFetchRequestId || !repositoryFetchInProgress) return;
    if (!branch || dataLength < 0 || (dataLength > 0 && !data)) {
        repositoryFetchInProgress = false;
        repositoryInputError = "GitHub returned an invalid repository tree.";
        needsRedraw = true;
        return;
    }

    std::vector<GitHubTreeEntry> entries;
    int offset = 0;
    while (offset < dataLength) {
        if (dataLength - offset < 5) {
            repositoryFetchInProgress = false;
            repositoryInputError = "GitHub returned an incomplete repository tree.";
            needsRedraw = true;
            return;
        }
        const unsigned char type = data[offset++];
        const std::uint32_t pathLength =
            static_cast<std::uint32_t>(data[offset]) |
            (static_cast<std::uint32_t>(data[offset + 1]) << 8) |
            (static_cast<std::uint32_t>(data[offset + 2]) << 16) |
            (static_cast<std::uint32_t>(data[offset + 3]) << 24);
        offset += 4;
        if (pathLength > static_cast<std::uint32_t>(dataLength - offset)) {
            repositoryFetchInProgress = false;
            repositoryInputError = "GitHub returned a malformed repository tree.";
            needsRedraw = true;
            return;
        }
        if (type == 1 || type == 2) {
            entries.push_back({
                std::string(reinterpret_cast<const char*>(data + offset), pathLength),
                type == 1
            });
        }
        offset += static_cast<int>(pathLength);
    }

    AddLoadedGitHubRepository(pendingRepositoryOwner, pendingRepositoryName,
                              branch, entries);
    pendingRepositoryOwner.clear();
    pendingRepositoryName.clear();
}
}

void StartGitHubRepositoryFetch() {
    if (repositoryFetchInProgress) return;

    // An empty or whitespace-only URL means "load the default repository".
    if (repositoryUrlInput.find_first_not_of(" \t\r\n") == std::string::npos)
        repositoryUrlInput = DEFAULT_GITHUB_REPOSITORY_URL;

    std::string owner, name;
    if (!ParseGitHubRepositoryUrl(repositoryUrlInput, owner, name)) {
        repositoryInputError = "Enter a valid github.com/owner/repository URL.";
        needsRedraw = true;
        return;
    }

    const std::string normalizedOwner = LowerAscii(owner);
    const std::string normalizedName = LowerAscii(name);
    for (std::size_t i = 0; i < repositoryNames.size(); ++i) {
        if (LowerAscii(repositoryOwners[i]) == normalizedOwner &&
            LowerAscii(repositoryNames[i]) == normalizedName) {
            // If the fallback repository is already loaded, simply focus it
            // instead of showing a duplicate-repository error.
            selectedRepositoryIndex = static_cast<int>(i);
            camera.target = repositories[i]->origin;
            autoCameraPanActive = false;
            autoCameraZoomActive = false;
            repositoryUrlInput.clear();
            repositoryInputError.clear();
            repositoryPopup = RepositoryPopup::None;
            needsRedraw = true;
            return;
        }
    }

    pendingRepositoryOwner = owner;
    pendingRepositoryName = name;
    repositoryInputError.clear();
    repositoryFetchInProgress = true;
    ++repositoryFetchRequestId;
    if (repositoryFetchRequestId <= 0) repositoryFetchRequestId = 1;
    const int requestId = repositoryFetchRequestId;
    FetchGitHubRepository(owner.c_str(), name.c_str(), requestId);
    needsRedraw = true;
}

void RemoveSelectedRepository() {
    if (pendingRemovalIndex < 0 || pendingRemovalIndex >= static_cast<int>(repositories.size())) return;
    const int removed = pendingRemovalIndex;
    repositories.erase(repositories.begin() + removed);
    repositoryOwners.erase(repositoryOwners.begin() + removed);
    repositoryNames.erase(repositoryNames.begin() + removed);
    if (repositories.empty()) {
        selectedRepositoryIndex = -1;
        repositoryPopup = RepositoryPopup::Add;
        repositoryUrlInput.clear();
    } else {
        selectedRepositoryIndex = std::clamp(selectedRepositoryIndex, 0, static_cast<int>(repositories.size()) - 1);
        if (removed < selectedRepositoryIndex) --selectedRepositoryIndex;
        camera.target = repositories[selectedRepositoryIndex]->origin;
        repositoryPopup = RepositoryPopup::List;
    }
    hoveredNode = {};
    pressedNode = {};
    draggingCanvas = false;
    draggingRepository = false;
    pendingRemovalIndex = -1;
    autoCameraPanActive = false;
    autoCameraZoomActive = false;
    needsRedraw = true;
}

void UpdateRepositoryTextInput(const Rectangle& inputRect, bool visible, bool disabled = false) {
    // A real HTML input supplies native caret, mouse selection, keyboard editing,
    // and the browser's right-click paste menu while the canvas draws its frame.
    EM_ASM({
        const canvas = document.getElementById("canvas");
        if (!canvas) return;
        let input = document.getElementById("repository-url-input");
        if (!input) {
            input = document.createElement("input");
            input.id = "repository-url-input";
            input.type = "text";
            input.autocomplete = "off";
            input.spellcheck = false;
            input.placeholder = "https://github.com/owner/repository";
            input.style.position = "absolute";
            input.style.zIndex = "20";
            input.style.boxSizing = "border-box";
            input.style.padding = "0 12px";
            input.style.border = "0";
            input.style.outline = "none";
            input.style.background = "transparent";
            input.style.color = "#f2f3f5";
            input.style.font = "13px sans-serif";
            input.style.caretColor = "#f2f3f5";
            input.style.userSelect = "text";
            input.style.webkitUserSelect = "text";
            input.style.pointerEvents = "auto";
            input.style.setProperty("cursor", "text", "important");
            input.addEventListener("input", () => { window.__repositoryUrlValue = input.value; });
            input.addEventListener("keydown", (event) => {
                // Keep native text-editing shortcuts inside the HTML input.
                // Do not prevent their browser defaults: Ctrl/Cmd+A must select
                // all text and Backspace/Delete must edit the selected text.
                const isTextEditingKey =
                    ((event.ctrlKey || event.metaKey) && event.key.toLowerCase() === "a") ||
                    event.key === "Backspace" || event.key === "Delete" ||
                    event.key === "ArrowLeft" || event.key === "ArrowRight" ||
                    event.key === "Home" || event.key === "End";
                if (isTextEditingKey) {
                    event.stopPropagation();
                    return;
                }
                if (event.key === "Enter") {
                    event.preventDefault();
                    event.stopPropagation();
                    window.__repositorySubmit = true;
                }
                if (event.key === "Escape") {
                    event.preventDefault();
                    event.stopPropagation();
                    window.__repositoryEscape = true;
                }
            });
            document.body.appendChild(input);
            window.__repositoryInputShouldFocus = true;
        }
        const visible = $0;
        if (!visible) {
            input.style.display = "none";
            input.disabled = false;
            return;
        }
        input.disabled = !!$6;
        const rect = canvas.getBoundingClientRect();
        const sx = rect.width / canvas.width;
        const sy = rect.height / canvas.height;
        input.style.display = "block";
        input.style.left = (rect.left + $1 * sx) + "px";
        input.style.top = (rect.top + $2 * sy) + "px";
        input.style.width = ($3 * sx) + "px";
        input.style.height = ($4 * sy) + "px";
        if (document.activeElement !== input && input.value !== UTF8ToString($5))
            input.value = UTF8ToString($5);
        window.__repositoryUrlValue = input.value;
        if (window.__repositoryInputShouldFocus && document.activeElement !== input) {
            input.focus();
            input.setSelectionRange(input.value.length, input.value.length);
            window.__repositoryInputShouldFocus = false;
        }
    }, visible ? 1 : 0, inputRect.x, inputRect.y, inputRect.width, inputRect.height, repositoryUrlInput.c_str(), disabled ? 1 : 0);

    if (!visible) return;
    const int valuePtr = EM_ASM_INT({
        const value = window.__repositoryUrlValue || "";
        const size = lengthBytesUTF8(value) + 1;
        const ptr = _malloc(size);
        stringToUTF8(value, ptr, size);
        return ptr;
    });
    if (valuePtr) {
        repositoryUrlInput = reinterpret_cast<const char*>(valuePtr);
        std::free(reinterpret_cast<void*>(valuePtr));
    }
}

void UpdateRepositoryUI() {
    const Vector2 mouse = GetMousePosition();
    int hoverTarget = 0;
    if (PointInRect(mouse, GetRepositoryButtonRect())) hoverTarget = 1;
    else if (PointInRect(mouse, GetAddButtonRect())) hoverTarget = 2;
    if (repositoryPopup == RepositoryPopup::Add) {
        const float pw = std::min(440.0f, static_cast<float>(GetScreenWidth()) - 32.0f);
        const float ph = 250.0f;
        Rectangle panel{(GetScreenWidth() - pw) * 0.5f, (GetScreenHeight() - ph) * 0.5f, pw, ph};
        Rectangle add{panel.x + 24, panel.y + ph - 62, pw - 48, 40};
        if (PointInRect(mouse, add)) hoverTarget = 3;
    } else if (repositoryPopup == RepositoryPopup::List) {
        const float pw = std::min(440.0f, static_cast<float>(GetScreenWidth()) - 32.0f);
        const float ph = std::min(420.0f, 126.0f + static_cast<float>(repositories.size()) * 58.0f);
        Rectangle panel{(GetScreenWidth() - pw) * 0.5f, (GetScreenHeight() - ph) * 0.5f, pw, ph};
        Rectangle add{panel.x + pw - 164, panel.y + 16, 140, 38};
        if (PointInRect(mouse, add)) hoverTarget = 4;
        float rowY = panel.y + 68;
        for (std::size_t i = 0; i < repositories.size(); ++i, rowY += 54) {
            Rectangle row{panel.x + 24, rowY, pw - 48, 46};
            Rectangle remove{row.x + row.width - 42, row.y + 6, 34, 34};
            if (PointInRect(mouse, remove)) { hoverTarget = 5; break; }
            if (PointInRect(mouse, row)) hoverTarget = 6;
        }
    } else if (repositoryPopup == RepositoryPopup::ConfirmRemove) {
        const float pw = std::min(440.0f, static_cast<float>(GetScreenWidth()) - 32.0f);
        const float ph = 190.0f;
        Rectangle panel{(GetScreenWidth() - pw) * 0.5f, (GetScreenHeight() - ph) * 0.5f, pw, ph};
        Rectangle cancel{panel.x + 24.0f, panel.y + ph - 58.0f, (pw - 56.0f) * 0.5f, 38.0f};
        Rectangle confirm{cancel.x + cancel.width + 8.0f, cancel.y, cancel.width, 38.0f};
        if (PointInRect(mouse, cancel) || PointInRect(mouse, confirm)) hoverTarget = 7;
    }
    static int previousHoverTarget = -1;
    if (hoverTarget != previousHoverTarget) needsRedraw = true;
    previousHoverTarget = hoverTarget;
    const bool clicked = (frameMouseInput.pressed & LEFT_BUTTON_MASK) != 0;

    // Apply popup/button cursor state here, after hit-testing. UpdateCamera()
    // intentionally exits early while UI owns the pointer, so cursor changes
    // must not depend on UpdatePointerState() being reached later in that path.
    auto applyUiCursor = [&]() {
        const bool overToolbarButton =
            PointInRect(mouse, GetRepositoryButtonRect()) ||
            PointInRect(mouse, GetAddButtonRect());
        uiPointerCaptured =
            repositoryPopup != RepositoryPopup::None || overToolbarButton;
        uiPointerHoverClickable = hoverTarget >= 1 && hoverTarget <= 7;

        if (uiPointerCaptured) {
            // Popup surfaces use the regular arrow. The input overlay keeps
            // its own text/I-beam cursor; actionable controls use a pointer.
            SetCanvasCursor(uiPointerHoverClickable
                ? CursorStyle::Pointer
                : CursorStyle::Default);
        }
    };

    if (repositoryPopup != RepositoryPopup::Add) {
        Rectangle unusedInput{0, 0, 0, 0};
        UpdateRepositoryTextInput(unusedInput, false);
    }

    if (repositoryPopup == RepositoryPopup::None) {
        if (clicked && PointInRect(mouse, GetRepositoryButtonRect())) {
            repositoryPopup = RepositoryPopup::List;
            needsRedraw = true;
        } else if (clicked && PointInRect(mouse, GetAddButtonRect())) {
            repositoryPopup = RepositoryPopup::Add;
            repositoryInputError.clear();
            EM_ASM({ window.__repositoryInputShouldFocus = true; });
            needsRedraw = true;
        }
        applyUiCursor();
        return;
    }

    const float panelWidth = std::min(440.0f, static_cast<float>(GetScreenWidth()) - 32.0f);
    const float panelHeight = repositoryPopup == RepositoryPopup::List
        ? std::min(420.0f, 126.0f + static_cast<float>(repositories.size()) * 58.0f)
        : (repositoryPopup == RepositoryPopup::ConfirmRemove ? 190.0f : 250.0f);
    Rectangle panel{(GetScreenWidth() - panelWidth) * 0.5f,
                    (GetScreenHeight() - panelHeight) * 0.5f, panelWidth, panelHeight};
    if (clicked && !PointInRect(mouse, panel)) {
        // Keep the loading dialog in place until the asynchronous fetch ends.
        if (repositoryFetchInProgress) {
            applyUiCursor();
            return;
        }
        repositoryPopup = RepositoryPopup::None;
        needsRedraw = true;
        applyUiCursor();
        return;
    }

    const float left = panel.x + 24.0f;
    if (repositoryPopup == RepositoryPopup::Add) {
        Rectangle input{panel.x + 24, panel.y + 94, panel.width - 48, 46};
        UpdateRepositoryTextInput(input, true, repositoryFetchInProgress);
        const bool submitFromInput = EM_ASM_INT({ const value = !!window.__repositorySubmit; window.__repositorySubmit = false; return value ? 1 : 0; });
        const bool escapeFromInput = EM_ASM_INT({ const value = !!window.__repositoryEscape; window.__repositoryEscape = false; return value ? 1 : 0; });
        if (escapeFromInput) { repositoryPopup = repositories.empty() ? RepositoryPopup::Add : RepositoryPopup::None; needsRedraw = true; applyUiCursor(); return; }
        if (submitFromInput && !repositoryFetchInProgress) {
            StartGitHubRepositoryFetch();
            needsRedraw = true;
            applyUiCursor();
            return;
        }
        Rectangle addRect{left, panel.y + panel.height - 62.0f, panel.width - 48.0f, 40.0f};
        if (clicked && PointInRect(mouse, addRect) && !repositoryFetchInProgress)
            StartGitHubRepositoryFetch();
    } else if (repositoryPopup == RepositoryPopup::List) {
        float rowY = panel.y + 68.0f;
        for (std::size_t i = 0; i < repositories.size(); ++i) {
            Rectangle row{left, rowY, panel.width - 48.0f, 46.0f};
            Rectangle remove{row.x + row.width - 42.0f, rowY + 6.0f, 34.0f, 34.0f};
            if (clicked && PointInRect(mouse, remove)) {
                pendingRemovalIndex = static_cast<int>(i);
                repositoryPopup = RepositoryPopup::ConfirmRemove;
                needsRedraw = true;
                break;
            }
            if (clicked && PointInRect(mouse, row)) {
                selectedRepositoryIndex = static_cast<int>(i);
                camera.target = repositories[i]->origin;
                autoCameraPanActive = false;
                autoCameraZoomActive = false;
                repositoryPopup = RepositoryPopup::None;
                needsRedraw = true;
                break;
            }
            rowY += 54.0f;
        }
        Rectangle addRect{panel.x + panel.width - 164.0f, panel.y + 16.0f, 140.0f, 38.0f};
        if (clicked && PointInRect(mouse, addRect)) {
            repositoryPopup = RepositoryPopup::Add;
            repositoryInputError.clear();
            EM_ASM({ window.__repositoryInputShouldFocus = true; });
            needsRedraw = true;
        }
    } else if (repositoryPopup == RepositoryPopup::ConfirmRemove) {
        Rectangle cancelRect{left, panel.y + panel.height - 58.0f, (panel.width - 56.0f) * 0.5f, 38.0f};
        Rectangle confirmRect{cancelRect.x + cancelRect.width + 8.0f, cancelRect.y, cancelRect.width, 38.0f};
        if (clicked && PointInRect(mouse, cancelRect)) repositoryPopup = RepositoryPopup::List;
        else if (clicked && PointInRect(mouse, confirmRect)) RemoveSelectedRepository();
        needsRedraw = true;
    }
    applyUiCursor();
}
void DrawRepositoryUI() {
    const Color panelColor{31, 35, 44, 248};
    const Color surfaceColor{43, 48, 59, 255};
    const Color mutedColor{160, 168, 182, 255};
    const Vector2 mouse = GetMousePosition();
    auto buttonFill = [&](Rectangle rect) {
        return PointInRect(mouse, rect) ? Color{62, 68, 79, 255} : Color{43, 48, 59, 255};
    };

    Rectangle repoButton = GetRepositoryButtonRect();
    DrawRectangleRounded(repoButton, 0.25f, 8, buttonFill(repoButton));
    DrawRectangleRoundedLinesEx(repoButton, 0.25f, 8, 1.0f, Color{75, 83, 96, 255});
    const char* repositoriesLabel = GetScreenWidth() < 520 ? "Repos" : "Repositories";
    Rectangle repositoriesLabelRect{repoButton.x + 8.0f, repoButton.y + 3.0f,
        repoButton.width - 38.0f, repoButton.height - 6.0f};
    DrawTextCentered(repositoriesLabel, repositoriesLabelRect, 600, 16, RAYWHITE);
    char count[24]; snprintf(count, sizeof(count), "%d", static_cast<int>(repositories.size()));
    DrawCircle(repoButton.x + repoButton.width - 22, repoButton.y + 21, 11, Color{62, 68, 79, 255});
    Rectangle countRect{repoButton.x + repoButton.width - 33.0f, repoButton.y + 10.0f, 22.0f, 22.0f};
    DrawTextCentered(count, countRect, 600, 13, RAYWHITE);

    Rectangle addButton = GetAddButtonRect();
    DrawRectangleRounded(addButton, 0.25f, 8, buttonFill(addButton));
    DrawRectangleRoundedLinesEx(addButton, 0.25f, 8, 1.0f, Color{75, 83, 96, 255});
    DrawTextCentered(GetScreenWidth() < 520 ? "+" : "+ Add", addButton, 600, 15, RAYWHITE);

    if (repositoryPopup == RepositoryPopup::None) return;

    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Color{0, 0, 0, 145});
    const float panelWidth = std::min(440.0f, static_cast<float>(GetScreenWidth()) - 32.0f);
    const float panelHeight = repositoryPopup == RepositoryPopup::List
        ? std::min(420.0f, 126.0f + static_cast<float>(repositories.size()) * 58.0f)
        : (repositoryPopup == RepositoryPopup::ConfirmRemove ? 190.0f : 250.0f);
    Rectangle panel{(GetScreenWidth() - panelWidth) * 0.5f,
                    (GetScreenHeight() - panelHeight) * 0.5f, panelWidth, panelHeight};
    DrawRectangleRounded(panel, 0.045f, 12, panelColor);
    DrawRectangleRoundedLinesEx(panel, 0.045f, 12, 1.0f, Color{75, 85, 102, 255});

    if (repositoryPopup == RepositoryPopup::Add) {
        DrawScreenText("Add GitHub repository", {panel.x + 24, panel.y + 22}, 600, 21, RAYWHITE);
        DrawScreenText("Paste a public repository URL", {panel.x + 24, panel.y + 58}, 400, 14, mutedColor);
        Rectangle input{panel.x + 24, panel.y + 94, panel.width - 48, 46};
        DrawRectangleRounded(input, 0.12f, 8, surfaceColor);
        DrawRectangleRoundedLinesEx(input, 0.12f, 8, 1.0f, Color{91, 105, 126, 255});
        // Text, caret and selection are rendered by the native HTML input overlay.
        if (repositoryFetchInProgress) {
            DrawScreenText("Fetching repository data from GitHub...", {panel.x + 24, panel.y + 150}, 400, 12, mutedColor);
        } else if (!repositoryInputError.empty()) {
            DrawScreenText(repositoryInputError.c_str(), {panel.x + 24, panel.y + 150}, 400, 12, Color{225, 145, 145, 255});
        } else {
            DrawScreenText("Public repositories only. No login required.", {panel.x + 24, panel.y + 151}, 400, 12, mutedColor);
        }
        Rectangle add{panel.x + 24, panel.y + panel.height - 62, panel.width - 48, 40};
        DrawRectangleRounded(add, 0.2f, 8, buttonFill(add));
        DrawRectangleRoundedLinesEx(add, 0.2f, 8, 1.0f, Color{75, 83, 96, 255});
        DrawTextCentered(repositoryFetchInProgress ? "Loading..." : "Add repository", add, 600, 15, RAYWHITE);
    } else if (repositoryPopup == RepositoryPopup::List) {
        DrawScreenText("Loaded repositories", {panel.x + 24, panel.y + 22}, 600, 21, RAYWHITE);
        if (repositories.empty())
            DrawScreenText("No repositories loaded yet.", {panel.x + 24, panel.y + 76}, 400, 13, mutedColor);
        float rowY = panel.y + 68.0f;
        for (std::size_t i = 0; i < repositories.size(); ++i) {
            Rectangle row{panel.x + 24, rowY, panel.width - 48, 46};
            const bool rowHover = PointInRect(mouse, row);
            const Color rowColor = rowHover ? Color{57, 63, 74, 255} : surfaceColor;
            DrawRectangleRounded(row, 0.12f, 8, rowColor);
            DrawScreenText(repositoryNames[i].c_str(), {row.x + 12, row.y + 6}, 600, 15, RAYWHITE);
            DrawScreenText(repositoryOwners[i].c_str(), {row.x + 12, row.y + 25}, 400, 11, mutedColor);
            Rectangle remove{row.x + row.width - 42.0f, row.y + 6.0f, 34.0f, 34.0f};
            DrawRectangleRounded(remove, 0.2f, 8, PointInRect(mouse, remove) ? Color{83, 67, 70, 255} : Color{54, 55, 63, 255});
            // Draw the remove icon geometrically so it renders regardless of font glyph support.
            const Color removeIconColor{205, 190, 190, 255};
            const Vector2 removeCenter{
                remove.x + remove.width * 0.5f,
                remove.y + remove.height * 0.5f
            };
            DrawLineEx(
                {removeCenter.x - 4.5f, removeCenter.y - 4.5f},
                {removeCenter.x + 4.5f, removeCenter.y + 4.5f},
                2.0f, removeIconColor);
            DrawLineEx(
                {removeCenter.x + 4.5f, removeCenter.y - 4.5f},
                {removeCenter.x - 4.5f, removeCenter.y + 4.5f},
                2.0f, removeIconColor);
            rowY += 54.0f;
        }
        Rectangle add{panel.x + panel.width - 164.0f, panel.y + 16.0f, 140.0f, 38.0f};
        DrawRectangleRounded(add, 0.2f, 8, buttonFill(add));
        DrawRectangleRoundedLinesEx(add, 0.2f, 8, 1.0f, Color{75, 83, 96, 255});
        DrawTextCentered("+ Add repository", add, 600, 13, RAYWHITE);
    } else {
        DrawScreenText("Remove repository?", {panel.x + 24, panel.y + 24}, 600, 20, RAYWHITE);
        std::string message = pendingRemovalIndex >= 0 && pendingRemovalIndex < static_cast<int>(repositoryNames.size())
            ? "Remove " + repositoryNames[pendingRemovalIndex] + " from this visualizer?"
            : "Remove this repository from the visualizer?";
        DrawScreenText(message.c_str(), {panel.x + 24, panel.y + 64}, 400, 14, mutedColor);
        DrawScreenText("This will not delete anything on GitHub.", {panel.x + 24, panel.y + 86}, 400, 12, mutedColor);
        Rectangle cancel{panel.x + 24, panel.y + panel.height - 58, (panel.width - 56) * 0.5f, 38};
        Rectangle confirm{cancel.x + cancel.width + 8, cancel.y, cancel.width, 38};
        DrawRectangleRounded(cancel, 0.2f, 8, buttonFill(cancel));
        DrawRectangleRoundedLinesEx(cancel, 0.2f, 8, 1.0f, Color{75, 83, 96, 255});
        DrawTextCentered("Cancel", cancel, 500, 14, RAYWHITE);
        DrawRectangleRounded(confirm, 0.2f, 8, PointInRect(mouse, confirm) ? Color{91, 65, 68, 255} : Color{68, 54, 58, 255});
        DrawRectangleRoundedLinesEx(confirm, 0.2f, 8, 1.0f, Color{105, 78, 81, 255});
        DrawTextCentered("Remove", confirm, 600, 14, RAYWHITE);
    }
}

// ============================================================
// MAIN DRAW LOOP
// ============================================================

void UpdateDrawFrame()
{
    frameMouseInput = ReadBrowserMouseInput();
    UpdateRepositoryUI();
    UpdateCamera();
    bool animationActive = false;
    const float deltaTime = std::min(GetFrameTime(), 0.05f);
    animationActive = UpdateAutoCameraPan(deltaTime) || animationActive;
    for (auto& repo : repositories) {
        animationActive = UpdateNodeAnimations(*repo, deltaTime) || animationActive;
        const bool isDraggedRepository = draggingRepository && pressedNode.IsValid() &&
        repositories[pressedNode.repositoryIndex].get() == repo.get();
        animationActive = UpdateRepositoryDragSpring(
            *repo, deltaTime, isDraggedRepository,
            isDraggedRepository ? pressedNode.nodeId : NodeId{}) || animationActive;
            animationActive = UpdateRepositoryPhysics(
                *repo, deltaTime,
                isDraggedRepository ? pressedNode.nodeId : NodeId{}) || animationActive;
    }
    if (animationActive) needsRedraw = true;

    if (!needsRedraw)
        return;

    needsRedraw = false;
    PrepareVisibleNodes();

    BeginDrawing();

    ClearBackground(
        Color{ 22, 24, 30, 255 }
    );

    // World-space rendering.
    BeginMode2D(camera);

    DrawBackgroundDots();
    DrawGraphShapes();

    EndMode2D();

    // Screen-space text.
    DrawGraphText();

    // Interface.
    DrawScreenText(
        "GitHub Repository Visualizer",
        { 20, 15 },
        600,
        22,
        RAYWHITE
    );

    const bool compactViewport = GetScreenWidth() < 700;
    DrawScreenText(
        compactViewport
        ? "1 finger: drag / tap | 2 fingers: pan + zoom"
        : "Scroll: Zoom | Drag empty space: Pan | Click directory: Expand/Collapse",
        { 20, 45 },
        compactViewport ? GetScreenWidth() - 40.0f : 600.0f,
                   compactViewport ? 14 : 16,
                   GRAY
    );

    char zoomText[64];

    snprintf(
        zoomText,
        sizeof(zoomText),
             "Zoom: %.2fx",
             camera.zoom
    );

    DrawScreenText(
        zoomText,
        { 20, 70 },
        500,
        16,
        GRAY
    );

    DrawRepositoryUI();
    EndDrawing();
}

// ============================================================
// MAIN
// ============================================================

int main()
{
    SetConfigFlags(FLAG_MSAA_4X_HINT);

    int width = EM_ASM_INT({
        return window.innerWidth;
    });

    int height = EM_ASM_INT({
        return window.innerHeight;
    });

    InitWindow(
        width,
        height,
        "GitHub Graph Visualizer"
    );

    InitializeGraph();

    SetupPointerTracking();

    // One finger: tap, drag a node, or pan the canvas.
    // Two fingers: pan and pinch-to-zoom.
    emscripten_set_touchstart_callback("#canvas", nullptr, EM_FALSE, OnBrowserTouch);
    emscripten_set_touchmove_callback("#canvas", nullptr, EM_FALSE, OnBrowserTouch);
    emscripten_set_touchend_callback("#canvas", nullptr, EM_FALSE, OnBrowserTouch);
    emscripten_set_touchcancel_callback("#canvas", nullptr, EM_FALSE, OnBrowserTouch);

    EM_ASM({
        const canvas = document.getElementById("canvas");
        if (canvas) {
            canvas.setAttribute("tabindex", "0");
            canvas.style.outline = "none";
            canvas.style.touchAction = "none";
            canvas.style.width = "100vw";
            canvas.style.height = "100vh";
            canvas.style.display = "block";
        }
        document.documentElement.style.width = "100%";
        document.documentElement.style.height = "100%";
        document.body.style.margin = "0";
        document.body.style.width = "100%";
        document.body.style.height = "100%";
        document.body.style.overflow = "hidden";

        let viewport = document.querySelector('meta[name="viewport"]');
        if (!viewport) {
            viewport = document.createElement("meta");
            viewport.name = "viewport";
            document.head.appendChild(viewport);
        }
        viewport.content = "width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no, viewport-fit=cover";
    });

    camera.target = { 0, 0 };

    camera.offset = {
        width / 2.0f,
        height / 2.0f
    };

    camera.rotation = 0.0f;
    camera.zoom = 1.0f;

    // Preload the configured default repository on every fresh app start.
    // The startup Add popup remains visible as a loading/error dialog until
    // the repository is successfully added.
    StartGitHubRepositoryFetch();

    emscripten_set_resize_callback(
        EMSCRIPTEN_EVENT_TARGET_WINDOW,
        nullptr,
        EM_FALSE,
        OnBrowserResize
    );

    SetTargetFPS(60);

    emscripten_set_main_loop(
        UpdateDrawFrame,
        0,
        1
    );

    return 0;
}
