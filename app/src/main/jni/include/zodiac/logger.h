#pragma once
// ============================================================================
// zodiac/logger.h — Centralized logging
//
// In release builds, LOGI/LOGD are compiled to nothing (stealth).
// In debug builds, they write to logcat with tag "Zodiac".
// ============================================================================

#include <android/log.h>

#ifndef ZODIAC_LOG_TAG
#define ZODIAC_LOG_TAG "Zodiac"
#endif

#ifdef NDEBUG
    #define LOGI(...) ((void)0)
    #define LOGD(...) ((void)0)
    #define LOGW(...) ((void)0)
    #define LOGE(...) ((void)0)
#else
    #define LOGI(...) __android_log_print(ANDROID_LOG_INFO,    ZODIAC_LOG_TAG, __VA_ARGS__)
    #define LOGD(...) __android_log_print(ANDROID_LOG_DEBUG,   ZODIAC_LOG_TAG, __VA_ARGS__)
    #define LOGW(...) __android_log_print(ANDROID_LOG_WARN,    ZODIAC_LOG_TAG, __VA_ARGS__)
    #define LOGE(...) __android_log_print(ANDROID_LOG_ERROR,   ZODIAC_LOG_TAG, __VA_ARGS__)
#endif
