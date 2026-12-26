#pragma once
// ============================================================================
// menu/draw.h — ImGui drawing helpers (gradients, lines, neon frames, text)
// Extracted from menu.h to reduce header bloat.
// ============================================================================

#pragma once
#include "include/includes.h"
#include <imgui/imgui.h>

// Color palette
static const ImVec4 PURPLE_VEC4      = ImVec4(0.21f, 0.86f, 0.57f, 1.00f);
static const ImVec4 PURPLE_BRIGHT_V4 = ImVec4(0.51f, 1.00f, 0.77f, 1.00f);
static const ImVec4 GREY_GOLD_VEC4   = ImVec4(0.61f, 0.63f, 0.67f, 1.00f);
static const ImVec4 DARK_BG_VEC4     = ImVec4(0.03f, 0.03f, 0.04f, 1.00f);

// Easing
static float EaseOutBack(float x) {
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    return 1.0f + c3 * (x - 1.0f) * (x - 1.0f) * (x - 1.0f) + c1 * (x - 1.0f) * (x - 1.0f);
}
static float EaseOutQuart(float x) {
    return 1.0f - std::pow(1.0f - x, 4.0f);
}

static inline ImU32 AlphaMul(ImU32 c, float a) {
    int r = (int)((c >> 0) & 0xFF) * a;
    int g = (int)((c >> 8) & 0xFF) * a;
    int b = (int)((c >> 16) & 0xFF) * a;
    int av = (int)((c >> 24) & 0xFF) * a;
    return IM_COL32(r > 255 ? 255 : (r < 0 ? 0 : r),
                    g > 255 ? 255 : (g < 0 ? 0 : g),
                    b > 255 ? 255 : (b < 0 ? 0 : b),
                    av > 255 ? 255 : (av < 0 ? 0 : av));
}

static void DrawGradientRect(ImDrawList* dl, ImVec2 p1, ImVec2 p2,
                              ImU32 col1, ImU32 col2, bool horizontal = true) {
    if (!dl) return;
    dl->AddRectFilledMultiColor(p1, p2, col1, col2,
                                horizontal ? col2 : col1,
                                horizontal ? col1 : col2);
}

static float AddDashedLine(ImDrawList* dl, ImVec2 p1, ImVec2 p2, ImU32 col,
                            float thickness, float dashLen, float gapLen) {
    if (!dl) return 0.0f;
    ImVec2 delta = p2 - p1;
    float total = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (total <= 0.0f) return 0.0f;
    ImVec2 dir = delta / total;
    float drawn = 0.0f;
    while (drawn < total) {
        float seg = std::min(dashLen, total - drawn);
        ImVec2 a = p1 + dir * drawn;
        ImVec2 b = p1 + dir * (drawn + seg);
        dl->AddLine(a, b, col, thickness);
        drawn += seg + gapLen;
    }
    return total;
}

static void DrawGoldLine(ImDrawList* dl, ImVec2 p1, ImVec2 p2,
                          float thickness = 1.5f) {
    if (!dl) return;
    dl->AddLine(p1, p2, IM_COL32(255, 215, 0, 255), thickness);
}

static void DrawNeonPanel(ImDrawList* dl, ImVec2 p1, ImVec2 p2,
                           float rounding = 16.0f) {
    if (!dl) return;
    dl->AddRectFilled(p1, p2, IM_COL32(20, 20, 28, 240), rounding);
    dl->AddRect(p1, p2, IM_COL32(0, 255, 120, 150), rounding, 0, 1.5f);
}

static inline float NeonPulse(float time, float speed = 1.0f, float phase = 0.0f) {
    return 0.5f + 0.5f * std::sin(time * speed + phase);
}

static void DrawTargetMenuBackdrop(ImDrawList* dl, ImVec2 p1, ImVec2 p2) {
    if (!dl) return;
    dl->AddRectFilled(p1, p2, IM_COL32(15, 15, 20, 235), 12.0f);
    dl->AddRect(p1, p2, IM_COL32(0, 255, 120, 100), 12.0f, 0, 1.0f);
}

static void DrawTargetMenuFrame(ImDrawList* dl, ImVec2 p1, ImVec2 p2) {
    if (!dl) return;
    dl->AddRect(p1, p2, IM_COL32(0, 255, 120, 180), 10.0f, 0, 1.5f);
}

static void DrawFutureBackdrop(ImDrawList* dl, ImVec2 p1, ImVec2 p2, float time) {
    if (!dl) return;
    float pulse = NeonPulse(time, 2.0f);
    ImU32 col = IM_COL32(0, (int)(255 * pulse), (int)(120 + 135 * pulse), 60);
    dl->AddRectFilled(p1, p2, col, 14.0f);
}

static void DrawNeonFrame(ImDrawList* dl, ImVec2 p1, ImVec2 p2, float time,
                           float rounding = 24.0f) {
    if (!dl) return;
    float pulse = NeonPulse(time, 3.0f);
    ImU32 col = IM_COL32(0, (int)(255 * pulse), 255, 100);
    dl->AddRect(p1, p2, col, rounding, 0, 2.0f);
}

static void DrawAimXCoreLogo(ImDrawList* dl, ImVec2 center, float radius) {
    if (!dl) return;
    dl->AddCircleFilled(center, radius, IM_COL32(0, 255, 120, 255), 24);
    dl->AddCircle(center, radius * 0.85f, IM_COL32(255, 255, 255, 200), 24, 2.0f);
}

static constexpr float MENU_READABLE_FONT_FACTOR = 1.12f;
static inline void SetMenuFontScale(float scale = 1.0f) {
    (void)scale;
}

// HD text with outline
static void DrawHDText(ImDrawList* dl, ImVec2 pos, ImU32 col,
                        const char* text, float size = 1.0f) {
    if (!dl || !text) return;
    dl->AddText(NULL, ImGui::GetFontSize() * size, pos + ImVec2(1.0f, 1.0f),
                IM_COL32(0, 0, 0, 200), text);
    dl->AddText(NULL, ImGui::GetFontSize() * size, pos, col, text);
}
