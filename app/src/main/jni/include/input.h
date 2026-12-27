#pragma once

#include <atomic>
#include <imgui/imgui.h>
#include "zodiac/safety.h"

static std::atomic<bool> bTouchFromOutsideImGui{false};

#include "java.h"

DEFINES(void, nativeTouchesBegin, JNIEnv* env, jobject obj, jint i, float x, float y,
        jboolean isObscured, jboolean isPartiallyObscured) {
    if (!_nativeTouchesBegin || !env) return;
    if (!bImguiSetup) {
        return _nativeTouchesBegin(env, obj, i, x, y, isObscured, isPartiallyObscured);
    }
    if (i == 0) {
        ImGuiIO& io = ImGui::GetIO();
        io.MouseDown[0] = true;
        io.MousePos = ImVec2(x, y);
        bTouchFromOutsideImGui.store(!safe_is_point_over_any_window({x, y}));
    }
    if (bTouchFromOutsideImGui.load()) {
        return _nativeTouchesBegin(env, obj, i, x, y, isObscured, isPartiallyObscured);
    }
}

DEFINES(void, nativeTouchesEnd, JNIEnv* env, jobject obj, jint i, float x, float y,
        jboolean isObscured, jboolean isPartiallyObscured) {
    if (!_nativeTouchesEnd || !env) return;
    if (!bImguiSetup) {
        return _nativeTouchesEnd(env, obj, i, x, y, isObscured, isPartiallyObscured);
    }
    if (i == 0) {
        ImGui::GetIO().MouseDown[0] = false;
        if (bTouchFromOutsideImGui.exchange(false)) {
            return _nativeTouchesEnd(env, obj, i, x, y, isObscured, isPartiallyObscured);
        }
        return;
    }
    return _nativeTouchesEnd(env, obj, i, x, y, isObscured, isPartiallyObscured);
}

DEFINES(void, nativeTouchesMove, JNIEnv* env, jobject obj, jintArray ids,
        jfloatArray xs, jfloatArray ys, jboolean isObscured,
        jboolean isPartiallyObscured) {
    if (!_nativeTouchesMove || !env) return;
    if (!bImguiSetup || !ids || !xs || !ys) {
        return _nativeTouchesMove(env, obj, ids, xs, ys, isObscured, isPartiallyObscured);
    }

    const jsize idLength = env->GetArrayLength(ids);
    const jsize xLength = env->GetArrayLength(xs);
    const jsize yLength = env->GetArrayLength(ys);
    if (env->ExceptionCheck() || idLength <= 0 || xLength <= 0 || yLength <= 0) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return _nativeTouchesMove(env, obj, ids, xs, ys, isObscured, isPartiallyObscured);
    }

    jint* idElements = env->GetIntArrayElements(ids, nullptr);
    jfloat* xElements = env->GetFloatArrayElements(xs, nullptr);
    jfloat* yElements = env->GetFloatArrayElements(ys, nullptr);
    if (env->ExceptionCheck() || !idElements || !xElements || !yElements) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (idElements) env->ReleaseIntArrayElements(ids, idElements, JNI_ABORT);
        if (xElements) env->ReleaseFloatArrayElements(xs, xElements, JNI_ABORT);
        if (yElements) env->ReleaseFloatArrayElements(ys, yElements, JNI_ABORT);
        return _nativeTouchesMove(env, obj, ids, xs, ys, isObscured, isPartiallyObscured);
    }

    const int index = idElements[0];
    const float x = xElements[0];
    const float y = yElements[0];
    env->ReleaseIntArrayElements(ids, idElements, JNI_ABORT);
    env->ReleaseFloatArrayElements(xs, xElements, JNI_ABORT);
    env->ReleaseFloatArrayElements(ys, yElements, JNI_ABORT);

    if (index == 0) ImGui::GetIO().MousePos = ImVec2(x, y);
    if (bTouchFromOutsideImGui.load()) {
        return _nativeTouchesMove(env, obj, ids, xs, ys, isObscured, isPartiallyObscured);
    }
}

// The legacy automation called the game's original JNI methods with a null
// jobject receiver. That is undefined behavior and can crash inside libmain.
// Keep these entry points as safe no-ops until automation uses a valid engine
// input API rather than fabricated JNI calls.
void NativeTouchesBegin(int idx, float x, float y) {
    (void)idx; (void)x; (void)y;
}
void NativeTouchesEnd(int idx, float x, float y) {
    (void)idx; (void)x; (void)y;
}
void NativeTouchesMove(int idx, float x, float y) {
    (void)idx; (void)x; (void)y;
}

#include "xhook/xhook.h"

// Registration only. main.cpp performs one shared xhook_refresh after EGL and
// optional input registrations; calling clear/refresh here used to erase or
// invalidate the rendering hook state.
bool __INPUT__() {
    const int begin = xhook_register(
        ".*/com\\.miniclip\\.eightballpool/.*",
        "Java_com_miniclip_input_MCInput_nativeTouchesBegin",
        reinterpret_cast<void*>(nativeTouchesBegin),
        reinterpret_cast<void**>(&_nativeTouchesBegin));
    const int end = xhook_register(
        ".*/com\\.miniclip\\.eightballpool/.*",
        "Java_com_miniclip_input_MCInput_nativeTouchesEnd",
        reinterpret_cast<void*>(nativeTouchesEnd),
        reinterpret_cast<void**>(&_nativeTouchesEnd));
    const int move = xhook_register(
        ".*/com\\.miniclip\\.eightballpool/.*",
        "Java_com_miniclip_input_MCInput_nativeTouchesMove",
        reinterpret_cast<void*>(nativeTouchesMove),
        reinterpret_cast<void**>(&_nativeTouchesMove));
    return begin == 0 && end == 0 && move == 0;
}
