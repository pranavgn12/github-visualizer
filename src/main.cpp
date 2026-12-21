
#include "raylib.h"

#include "graph/repository.h"
#include "layout/radial_layout.h"
#include "spatial/quadtree.h"

#include <emscripten/emscripten.h>
#include <emscripten/html5.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

// ============================================================
// CAMERA
// ============================================================

Camera2D camera = { 0 };
bool needsRedraw = true;

// ============================================================
// GRAPH DATA
// ============================================================

Graph graph;
RadialLayout radialLayout;
Quadtree spatialIndex;
NodeId hoveredNodeId = 0;
NodeId pressedNodeId = 0;
Vector2 nodePressPosition = { 0, 0 };
bool nodePressMoved = false;
bool previousLeftButtonHeld = false;
constexpr float CLICK_DRAG_THRESHOLD = 5.0f;

void RebuildSpatialIndex();

void InitializeGraph()
{
    graph = CreateDummyRepository();

    GraphNode* root = graph.GetRoot();

    if (!root) {
        TraceLog(LOG_ERROR, "Failed to create dummy repository");
        return;
    }

    // Expand src initially so we can inspect nested layout.
    for (NodeId childId : root->children) {
        GraphNode* child = graph.GetNode(childId);

        if (child && child->name == "src") {
            graph.SetExpanded(childId, true);
            break;
        }
    }

    radialLayout.Calculate(graph);
    RebuildSpatialIndex();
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

        float maxWidth = screenRect.width * 0.88f;
    float maxHeight = screenRect.height * 0.72f;

    float fontSize = desiredFontSize;

    Font* font = GetFont(weight, fontSize);

    if (!font)
        return;

    Vector2 textSize = MeasureTextSize(
        font,
        text,
        fontSize
    );

    if (textSize.x > maxWidth && textSize.x > 0) {
        fontSize *= maxWidth / textSize.x;
    }

    font = GetFont(weight, fontSize);

    if (!font)
        return;

    textSize = MeasureTextSize(
        font,
        text,
        fontSize
    );

    if (textSize.y > maxHeight && textSize.y > 0) {
        fontSize *= maxHeight / textSize.y;
    }

    if (fontSize < 1.0f)
        return;

    font = GetFont(weight, fontSize);

    if (!font)
        return;

    textSize = MeasureTextSize(
        font,
        text,
        fontSize
    );

    Vector2 position = {
        screenRect.x + (screenRect.width - textSize.x) / 2.0f,
        screenRect.y + (screenRect.height - textSize.y) / 2.0f
    };

    DrawTextEx(
        *font,
        text,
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

void RebuildSpatialIndex()
{
    std::vector<SpatialEntry> entries;
    entries.reserve(radialLayout.GetLayouts().size());

    for (const auto& [id, layout] : radialLayout.GetLayouts()) {
        if (!layout.visible) continue;

        Rectangle rect = GetNodeRectangle(layout);
        entries.push_back({id, {rect.x, rect.y, rect.width, rect.height}});
    }

    spatialIndex.Build(entries);
}

NodeId GetNodeAtPosition(Vector2 mouseWorld)
{
    const std::vector<NodeId> candidates =
        spatialIndex.QueryPoint(mouseWorld.x, mouseWorld.y);

    NodeId bestId = 0;
    int bestDepth = -1;
    float bestArea = INFINITY;

    for (NodeId id : candidates) {
        const NodeLayout* layout = radialLayout.GetLayout(id);
        const GraphNode* node = graph.GetNode(id);
        if (!layout || !node || !layout->visible) continue;

        bool hit = false;
        if (node->IsRepository()) {
            hit = CheckCollisionPointCircle(
                mouseWorld,
                Vector2{layout->center.x, layout->center.y},
                layout->width * 0.5f);
        } else {
            hit = CheckCollisionPointRec(mouseWorld, GetNodeRectangle(*layout));
        }

        const float area = layout->width * layout->height;
        if (hit && (layout->depth > bestDepth ||
                    (layout->depth == bestDepth && area < bestArea))) {
            bestId = id;
            bestDepth = layout->depth;
            bestArea = area;
        }
    }

    return bestId;
}

// ============================================================
// BROWSER MOUSE INPUT
// ============================================================

struct BrowserMouseInput {
    int buttons;
    int pressed;
};

// ============================================================
// INSTALL BROWSER INPUT LISTENERS
// ============================================================

void SetupPointerTracking()
{
    EM_ASM({

        const canvas = document.getElementById("canvas");

        if (!canvas) {
            console.error("Graph canvas not found.");
            return;
        }

        if (window.__graphInputInstalled)
            return;

        window.__graphInputInstalled = true;

        window.__graphButtons = 0;
        window.__graphPressed = 0;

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
        }, true);

        window.addEventListener("mousemove", (e) => {
            window.__graphButtons = e.buttons & PAN_MASK;
        }, true);

        const clearInput = () => {
            window.__graphButtons = 0;
            window.__graphPressed = 0;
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

        window.__graphPressed = 0;

        return buttons | (pressed << 8);
    });

    BrowserMouseInput input;

    input.buttons = packed & 7;
    input.pressed = (packed >> 8) & 7;

    return input;
}

// ============================================================
// CURSOR CONTROLLER
// ============================================================

void SetCanvasCursor(CursorStyle style)
{
    if (currentCursor == style)
        return;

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
        const canvas = document.getElementById("canvas");

        if (canvas)
            canvas.style.cursor = UTF8ToString($0);
    }, cssCursor);

    currentCursor = style;
}

// ============================================================
// UPDATE POINTER STATE
// ============================================================

void UpdatePointerState(Vector2 mouse)
{
    if (draggingCanvas) {
        pointerState = PointerState::DraggingCanvas;
        SetCanvasCursor(CursorStyle::Grabbing);
        return;
    }

    const Vector2 mouseWorld = GetScreenToWorld2D(mouse, camera);
    const NodeId nextHovered = GetNodeAtPosition(mouseWorld);
    if (nextHovered != hoveredNodeId) {
        hoveredNodeId = nextHovered;
        needsRedraw = true;
    }

    const GraphNode* node = graph.GetNode(hoveredNodeId);
    if (node) {
        pointerState = PointerState::HoveringNode;
        SetCanvasCursor(node->IsDirectory() && node->HasChildren()
            ? CursorStyle::Pointer : CursorStyle::Default);
    } else {
        pointerState = PointerState::Idle;
        SetCanvasCursor(CursorStyle::Grab);
    }
}

// ============================================================
// CAMERA CONTROLLER
// ============================================================

void UpdateCamera()
{
    BrowserMouseInput input = ReadBrowserMouseInput();
    const Vector2 mouse = GetMousePosition();
    const bool leftPressed = (input.pressed & LEFT_BUTTON_MASK) != 0;
    const bool middlePressed = (input.pressed & MIDDLE_BUTTON_MASK) != 0;
    const bool leftHeld = (input.buttons & LEFT_BUTTON_MASK) != 0;
    const bool middleHeld = (input.buttons & MIDDLE_BUTTON_MASK) != 0;
    const bool panButtonHeld = leftHeld || middleHeld;

    if (leftPressed) {
        const Vector2 world = GetScreenToWorld2D(mouse, camera);
        pressedNodeId = GetNodeAtPosition(world);
        nodePressPosition = mouse;
        nodePressMoved = false;
        // Redraw immediately so the pressed node darkens while held.
        if (pressedNodeId != 0) {
            needsRedraw = true;
        }
        if (pressedNodeId == 0) {
            draggingCanvas = true;
            previousMousePosition = mouse;
        }
    }

    if (middlePressed && !draggingCanvas) {
        draggingCanvas = true;
        previousMousePosition = mouse;
    }

    if (pressedNodeId != 0 && leftHeld) {
        const float dx = mouse.x - nodePressPosition.x;
        const float dy = mouse.y - nodePressPosition.y;
        if (dx * dx + dy * dy > CLICK_DRAG_THRESHOLD * CLICK_DRAG_THRESHOLD)
            nodePressMoved = true;
    }

    if (draggingCanvas) {
        const Vector2 delta = {
            mouse.x - previousMousePosition.x,
            mouse.y - previousMousePosition.y
        };
        if (delta.x != 0.0f || delta.y != 0.0f) {
            camera.target.x -= delta.x / camera.zoom;
            camera.target.y -= delta.y / camera.zoom;
            needsRedraw = true;
        }
        previousMousePosition = mouse;
        if (!panButtonHeld) draggingCanvas = false;
    }

    // A directory toggles only when the press and release target the same node.
    if (previousLeftButtonHeld && !leftHeld && pressedNodeId != 0) {
        const NodeId releasedNode = GetNodeAtPosition(
            GetScreenToWorld2D(mouse, camera));
        if (!nodePressMoved && releasedNode == pressedNodeId) {
            GraphNode* node = graph.GetNode(pressedNodeId);
            if (node && node->IsRepository()) {
                // Clicking the repository closes every expanded directory,
                // while keeping the repository itself open.
                std::vector<NodeId> pending = node->children;

                while (!pending.empty()) {
                    const NodeId currentId = pending.back();
                    pending.pop_back();

                    GraphNode* current = graph.GetNode(currentId);
                    if (!current) {
                        continue;
                    }

                    if (current->IsDirectory()) {
                        graph.SetExpanded(currentId, false);
                    }

                    for (NodeId childId : current->children) {
                        pending.push_back(childId);
                    }
                }

                graph.SetExpanded(node->id, true);
                radialLayout.Calculate(graph);
                RebuildSpatialIndex();
                needsRedraw = true;
            }
            else if (node && node->IsDirectory() && node->HasChildren()) {
                graph.SetExpanded(node->id, !node->isExpanded);
                radialLayout.Calculate(graph);
                RebuildSpatialIndex();
                needsRedraw = true;
            }
        }
        pressedNodeId = 0;
        // Redraw again to restore the node's normal colour on release.
        needsRedraw = true;
    }
    previousLeftButtonHeld = leftHeld;

    const float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
        const Vector2 worldBefore = GetScreenToWorld2D(mouse, camera);
        camera.zoom = std::clamp(camera.zoom + wheel * 0.1f, 0.2f, 4.0f);
        const Vector2 worldAfter = GetScreenToWorld2D(mouse, camera);
        camera.target.x += worldBefore.x - worldAfter.x;
        camera.target.y += worldBefore.y - worldAfter.y;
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
// BACKGROUND DOTS
// ============================================================

void DrawBackgroundDots()
{
    const float spacing = 40.0f;
    const float dotRadius = 1.2f;

    Vector2 topLeft = GetScreenToWorld2D(
        { 0, 0 },
        camera
    );

    Vector2 bottomRight = GetScreenToWorld2D(
        {
            (float)GetScreenWidth(),
                                             (float)GetScreenHeight()
        },
        camera
    );

    int startX = (int)floorf(topLeft.x / spacing);
    int endX = (int)ceilf(bottomRight.x / spacing);

    int startY = (int)floorf(topLeft.y / spacing);
    int endY = (int)ceilf(bottomRight.y / spacing);

    Color dotColor = { 65, 70, 82, 150 };

    for (int x = startX; x <= endX; x++) {
        for (int y = startY; y <= endY; y++) {
            Vector2 position = {
                x * spacing,
                y * spacing
            };

            DrawCircleV(
                position,
                dotRadius,
                dotColor
            );
        }
    }
}

// ============================================================
// GRAPH SHAPES
// ============================================================

void DrawGraphShapes()
{
    const auto& layouts = radialLayout.GetLayouts();

    // Draw connections first so they remain behind nodes.
    for (const auto& [id, nodeLayout] : layouts) {
        const GraphNode* node = graph.GetNode(id);

        if (!node || node->IsRepository())
            continue;

        const NodeLayout* parentLayout =
            radialLayout.GetLayout(node->parentId);

        if (!parentLayout)
            continue;

        DrawLineEx(
            { parentLayout->center.x, parentLayout->center.y },
            { nodeLayout.center.x, nodeLayout.center.y },
            node->IsDirectory() ? 3.0f : 2.0f,
            Color{ 100, 110, 130, 255 }
        );
    }

    // Draw nodes.
    auto DarkenColor = [](Color color, float amount) {
        amount = std::clamp(amount, 0.0f, 1.0f);
        return Color{
            static_cast<unsigned char>(color.r * (1.0f - amount)),
            static_cast<unsigned char>(color.g * (1.0f - amount)),
            static_cast<unsigned char>(color.b * (1.0f - amount)),
            color.a
        };
    };

    for (const auto& [id, nodeLayout] : layouts) {
        const GraphNode* node = graph.GetNode(id);

        if (!node || !nodeLayout.visible)
            continue;

        const bool hovered = (id == hoveredNodeId);
        const bool pressed = (id == pressedNodeId &&
            (ReadBrowserMouseInput().buttons & LEFT_BUTTON_MASK) != 0);

        Color baseColor;
        float roundness = 0.25f;

        if (node->IsRepository()) {
            baseColor = Color{ 75, 125, 220, 255 };
        }
        else if (node->IsDirectory()) {
            baseColor = Color{ 65, 150, 110, 255 };
            roundness = 0.25f;
        }
        else {
            baseColor = Color{ 190, 130, 65, 255 };
            roundness = 0.5f;
        }

        // Hover outline uses a darker shade of the node's own colour.
        if (hovered) {
            const Color outlineColor = DarkenColor(baseColor, 0.38f);

            if (node->IsRepository()) {
                DrawCircle(
                    static_cast<int>(nodeLayout.center.x),
                    static_cast<int>(nodeLayout.center.y),
                    nodeLayout.width * 0.5f + 4.0f,
                    outlineColor
                );
            }
            else {
                Rectangle rect = GetNodeRectangle(nodeLayout);
                rect.x -= 3.0f;
                rect.y -= 3.0f;
                rect.width += 6.0f;
                rect.height += 6.0f;
                DrawRectangleRounded(rect, roundness, 8, outlineColor);
            }
        }

        // While pressed, darken the complete node shape. Text is drawn
        // afterwards by DrawGraphText(), so it keeps its original colour.
        const Color fillColor = pressed
            ? DarkenColor(baseColor, 0.42f)
            : baseColor;

        if (node->IsRepository()) {
            DrawCircle(
                static_cast<int>(nodeLayout.center.x),
                static_cast<int>(nodeLayout.center.y),
                nodeLayout.width * 0.5f,
                fillColor
            );
        }
        else {
            DrawRectangleRounded(
                GetNodeRectangle(nodeLayout),
                roundness,
                8,
                fillColor
            );
        }
    }
}

// ============================================================
// GRAPH TEXT
// ============================================================

void DrawGraphText()
{
    for (const auto& [id, nodeLayout] : radialLayout.GetLayouts()) {
        const GraphNode* node = graph.GetNode(id);

        if (!node || !nodeLayout.visible)
            continue;

        Rectangle rect = GetNodeRectangle(nodeLayout);

        int weight = 400;
        float fontSize = 15.0f;

        if (node->IsRepository()) {
            weight = 700;
            fontSize = 17.0f;
        }
        else if (node->IsDirectory()) {
            weight = 600;
            fontSize = 16.0f;
        }

        DrawWorldText(
            node->name.c_str(),
                      rect,
                      weight,
                      fontSize,
                      WHITE
        );
    }
}

// ============================================================
// MAIN DRAW LOOP
// ============================================================

void UpdateDrawFrame()
{
    UpdateCamera();

    if (!needsRedraw)
        return;

    needsRedraw = false;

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

    DrawScreenText(
        "Scroll: Zoom | Drag empty space: Pan | Click directory: Expand/Collapse",
        { 20, 45 },
        400,
        16,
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

    camera.target = { 0, 0 };

    camera.offset = {
        width / 2.0f,
        height / 2.0f
    };

    camera.rotation = 0.0f;
    camera.zoom = 1.0f;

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
