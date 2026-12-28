#pragma once

// Safe-menu-only state and input bridge. This header deliberately includes no
// game classes, pointers, offsets, automation, or legacy input hooks.

#include <imgui/imgui.h>

struct SafeMenuState {
    bool initializedLayout = false;
    bool menuOpen = false;
    bool menuExpanded = true;   // panel content expanded or collapsed
    bool showStatus = true;
    bool draggingButton = false;
    bool draggingPanel = false;
    bool buttonMoved = false;
    float buttonX = 32.0f;
    float buttonY = 160.0f;
    float buttonSize = 112.0f;
    float panelX = 0.0f;
    float panelY = 0.0f;
    float panelWidth = 1120.0f;
    float panelHeight = 1000.0f;
    float opacity = 0.94f;
    float uiScale = 1.20f;
    int layoutScreenWidth = 0;
    int layoutScreenHeight = 0;
    float buttonDownX = 0.0f;
    float buttonDownY = 0.0f;
    float buttonOriginX = 0.0f;
    float buttonOriginY = 0.0f;
    float panelDragOffsetX = 0.0f;
    float panelDragOffsetY = 0.0f;
};

// Called on the Android UI thread by the embedded overlay helper. The callback
// only enqueues bounded data; it never calls ImGui or any game code.
void SafeMenuInputInitialize();
bool SafeMenuInputIsReady();

// Drained and synchronized on the render thread. Android windows are shaped to
// the active button/panel rectangle; all other touches stay with the game.
void SafeMenuProcessInput(SafeMenuState& state, ImGuiIO& io,
                          int screenWidth, int screenHeight);
void SafeMenuSyncOverlay(const SafeMenuState& state,
                         int screenWidth, int screenHeight);
void SafeMenuResetLayout(SafeMenuState& state, int screenWidth, int screenHeight);
float SafeMenuScale(int screenWidth, int screenHeight);
