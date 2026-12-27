#pragma once

#include <jni.h>
#include <string>
#include <cstddef>

#include "includes.h"

#define EXPORT extern "C" __attribute__((visibility("default")))

extern JavaVM* VM;

inline string GetClassName(JNIEnv* env, jclass clazz) {
    if (!env || !clazz) return "";
    jclass classClass = env->FindClass("java/lang/Class");
    if (!classClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return "";
    }
    jmethodID getNameMethod = env->GetMethodID(classClass, "getName", "()Ljava/lang/String;");
    jstring classNameStr = getNameMethod
        ? static_cast<jstring>(env->CallObjectMethod(clazz, getNameMethod)) : nullptr;
    string result;
    const char* chars = classNameStr
        ? env->GetStringUTFChars(classNameStr, nullptr) : nullptr;
    if (chars) {
        result.assign(chars);
        env->ReleaseStringUTFChars(classNameStr, chars);
    }
    if (classNameStr) env->DeleteLocalRef(classNameStr);
    env->DeleteLocalRef(classClass);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return result;
}

inline string GetClassName(JNIEnv* env, jobject object) {
    if (!env || !object) return "";
    jclass objectClass = env->GetObjectClass(object);
    const string result = objectClass ? GetClassName(env, objectClass) : "";
    if (objectClass) env->DeleteLocalRef(objectClass);
    return result;
}

inline string GetMethodName(JNIEnv* env, jobject method) {
    if (!env || !method) return "";
    jclass methodClass = env->FindClass("java/lang/reflect/Method");
    if (!methodClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return "";
    }
    jmethodID getNameMethod = env->GetMethodID(methodClass, "getName", "()Ljava/lang/String;");
    jstring methodNameStr = getNameMethod
        ? static_cast<jstring>(env->CallObjectMethod(method, getNameMethod)) : nullptr;
    string result;
    const char* chars = methodNameStr
        ? env->GetStringUTFChars(methodNameStr, nullptr) : nullptr;
    if (chars) {
        result.assign(chars);
        env->ReleaseStringUTFChars(methodNameStr, chars);
    }
    if (methodNameStr) env->DeleteLocalRef(methodNameStr);
    env->DeleteLocalRef(methodClass);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return result;
}

inline jclass FindClass(JNIEnv* env, const char* name) {
    if (!env || !name) return nullptr;

    jclass activityThreadClass = env->FindClass("android/app/ActivityThread");
    if (!activityThreadClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        LOGE("Failed to find ActivityThread class");
        return nullptr;
    }

    jmethodID currentActivityThreadMethod = env->GetStaticMethodID(activityThreadClass, "currentActivityThread", "()Landroid/app/ActivityThread;");
    if (!currentActivityThreadMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jobject activityThread = env->CallStaticObjectMethod(activityThreadClass, currentActivityThreadMethod);
    if (env->ExceptionCheck()) { env->ExceptionClear(); env->DeleteLocalRef(activityThreadClass); return nullptr; }

    // Bounded retry: try up to 10 times over 1 second
    int retries = 0;
    while (!activityThread && retries < 10) {
        sleepm(100);
        activityThread = env->CallStaticObjectMethod(activityThreadClass, currentActivityThreadMethod);
        if (env->ExceptionCheck()) { env->ExceptionClear(); }
        retries++;
    }

    if (!activityThread) {
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jmethodID getApplicationMethod = env->GetMethodID(activityThreadClass, "getApplication", "()Landroid/app/Application;");
    if (!getApplicationMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jobject application = env->CallObjectMethod(activityThread, getApplicationMethod);
    if (env->ExceptionCheck() || !application) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jclass contextClass = env->FindClass("android/content/Context");
    if (!contextClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(application);
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jmethodID getClassLoaderMethod = env->GetMethodID(contextClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
    if (!getClassLoaderMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(contextClass);
        env->DeleteLocalRef(application);
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jobject classLoader = env->CallObjectMethod(application, getClassLoaderMethod);
    if (env->ExceptionCheck() || !classLoader) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(contextClass);
        env->DeleteLocalRef(application);
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jclass classLoaderClass = env->FindClass("java/lang/ClassLoader");
    if (!classLoaderClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(classLoader);
        env->DeleteLocalRef(contextClass);
        env->DeleteLocalRef(application);
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jmethodID loadClassMethod = env->GetMethodID(classLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    if (!loadClassMethod) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(classLoaderClass);
        env->DeleteLocalRef(classLoader);
        env->DeleteLocalRef(contextClass);
        env->DeleteLocalRef(application);
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jstring className = env->NewStringUTF(name);
    if (!className) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(classLoaderClass);
        env->DeleteLocalRef(classLoader);
        env->DeleteLocalRef(contextClass);
        env->DeleteLocalRef(application);
        env->DeleteLocalRef(activityThread);
        env->DeleteLocalRef(activityThreadClass);
        return nullptr;
    }

    jclass clazz = (jclass)env->CallObjectMethod(classLoader, loadClassMethod, className);
    env->DeleteLocalRef(className);

    env->DeleteLocalRef(classLoaderClass);
    env->DeleteLocalRef(classLoader);
    env->DeleteLocalRef(contextClass);
    env->DeleteLocalRef(application);
    env->DeleteLocalRef(activityThread);
    env->DeleteLocalRef(activityThreadClass);

    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        if (clazz) env->DeleteLocalRef(clazz);
        return nullptr;
    }

    if (!clazz) {
        LOGE("Failed to find class: %s", name);
    }

    return clazz;
}

inline void __ORIENTATION__() {
    LOGI("Orientation monitor thread started");

    if (!VM) {
        LOGE("VM is null");
        return;
    }

    JNIEnv* env;
    jint getEnvResult = VM->GetEnv((void**)&env, JNI_VERSION_1_6);
    if (getEnvResult == JNI_EDETACHED) {
        if (VM->AttachCurrentThread(&env, nullptr) != 0) {
            LOGE("Failed to attach thread to JVM");
            return;
        }
    } else if (getEnvResult != JNI_OK) {
        LOGE("Failed to get JNIEnv");
        return;
    }

    auto activityThreadClass = env->FindClass("android/app/ActivityThread");
    if (!activityThreadClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        LOGE("Failed to find ActivityThread class");
        if (getEnvResult == JNI_EDETACHED) VM->DetachCurrentThread();
        return;
    }
    auto sCurrentActivityThreadField = env->GetStaticFieldID(activityThreadClass, "sCurrentActivityThread", "Landroid/app/ActivityThread;");
    auto mInitialApplicationField = env->GetFieldID(activityThreadClass, "mInitialApplication", "Landroid/app/Application;");

    auto contextClass = env->FindClass("android/content/Context");
    auto getSystemServiceMethod = env->GetMethodID(contextClass, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
    auto windowServiceStr = env->NewStringUTF("window");

    LOGI("Orientation monitor thread working");

    int consecutive_failures = 0;
    while (consecutive_failures < 100) {
        auto sCurrentActivityThread = env->GetStaticObjectField(activityThreadClass, sCurrentActivityThreadField);
        if (env->ExceptionCheck()) { env->ExceptionClear(); consecutive_failures++; sleep(1); continue; }

        if (!sCurrentActivityThread) { consecutive_failures++; sleep(1); continue; }

        auto mInitialApplication = env->GetObjectField(sCurrentActivityThread, mInitialApplicationField);
        if (env->ExceptionCheck()) { env->ExceptionClear(); consecutive_failures++; sleep(1); continue; }

        if (!mInitialApplication) { consecutive_failures++; sleep(1); continue; }

        auto windowManager = env->CallObjectMethod(mInitialApplication, getSystemServiceMethod, windowServiceStr);
        if (env->ExceptionCheck()) { env->ExceptionClear(); consecutive_failures++; sleep(1); continue; }

        if (!windowManager) { consecutive_failures++; sleep(1); continue; }

        auto windowManagerClass = env->FindClass("android/view/WindowManager");
        if (env->ExceptionCheck()) { env->ExceptionClear(); consecutive_failures++; sleep(1); continue; }

        auto getDefaultDisplayMethod = env->GetMethodID(windowManagerClass, "getDefaultDisplay", "()Landroid/view/Display;");
        auto display = env->CallObjectMethod(windowManager, getDefaultDisplayMethod);
        if (env->ExceptionCheck()) { env->ExceptionClear(); consecutive_failures++; sleep(1); continue; }

        if (!display) { consecutive_failures++; sleep(1); continue; }

        auto displayClass = env->FindClass("android/view/Display");
        auto getRotationMethod = env->GetMethodID(displayClass, "getRotation", "()I");

        Orientation = env->CallIntMethod(display, getRotationMethod);
        if (env->ExceptionCheck()) { env->ExceptionClear(); consecutive_failures++; sleep(1); continue; }

        consecutive_failures = 0;
        sleep(1);
    }

    LOGW("Orientation monitor thread exiting after too many failures");
    if (getEnvResult == JNI_EDETACHED) VM->DetachCurrentThread();
}


inline std::string getClipboard(JNIEnv *env = nullptr) {
    if (!VM) return "";

    if (!env) {
        jint getEnvResult = VM->GetEnv((void**)&env, JNI_VERSION_1_6);
        if (getEnvResult == JNI_EDETACHED) {
            if (VM->AttachCurrentThread(&env, nullptr) != 0) {
                LOGE("Failed to attach thread to JVM");
                return "";
            }
        } else if (getEnvResult != JNI_OK) {
            LOGE("Failed to get JNIEnv");
            return "";
        }
    }

    std::string result;
    jclass activityThreadClass = env->FindClass("android/app/ActivityThread");
    if (!activityThreadClass) { if (env->ExceptionCheck()) env->ExceptionClear(); return result; }
    jmethodID currentApplication = env->GetStaticMethodID(activityThreadClass, "currentApplication", "()Landroid/app/Application;");
    if (!currentApplication) { if (env->ExceptionCheck()) env->ExceptionClear(); env->DeleteLocalRef(activityThreadClass); return result; }
    jobject application = env->CallStaticObjectMethod(activityThreadClass, currentApplication);
    if (env->ExceptionCheck() || !application) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(activityThreadClass);
        return result;
    }

    jclass contextClass = env->FindClass("android/content/Context");
    if (!contextClass) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(application); env->DeleteLocalRef(activityThreadClass); return result;
    }
    jmethodID getSystemService = env->GetMethodID(contextClass, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");
    if (!getSystemService) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(contextClass); env->DeleteLocalRef(application); env->DeleteLocalRef(activityThreadClass); return result;
    }
    jstring serviceName = env->NewStringUTF("clipboard");
    jobject clipboardManager = env->CallObjectMethod(application, getSystemService, serviceName);
    env->DeleteLocalRef(serviceName);
    if (env->ExceptionCheck() || !clipboardManager) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(contextClass); env->DeleteLocalRef(application); env->DeleteLocalRef(activityThreadClass); return result;
    }

    jclass clipboardClass = env->FindClass("android/content/ClipboardManager");
    jclass charSequenceClass = env->FindClass("java/lang/CharSequence");
    jmethodID getText = clipboardClass ? env->GetMethodID(clipboardClass, "getText", "()Ljava/lang/CharSequence;") : nullptr;
    jmethodID toString = charSequenceClass ? env->GetMethodID(charSequenceClass, "toString", "()Ljava/lang/String;") : nullptr;
    if (getText && toString && !env->ExceptionCheck()) {
        jobject text = env->CallObjectMethod(clipboardManager, getText);
        if (!env->ExceptionCheck() && text) {
            jstring textString = (jstring)env->CallObjectMethod(text, toString);
            if (!env->ExceptionCheck() && textString) {
                const char* chars = env->GetStringUTFChars(textString, nullptr);
                if (chars) {
                    result.assign(chars);
                    env->ReleaseStringUTFChars(textString, chars);
                }
                env->DeleteLocalRef(textString);
            }
            env->DeleteLocalRef(text);
        }
    }
    if (clipboardClass) env->DeleteLocalRef(clipboardClass);
    if (charSequenceClass) env->DeleteLocalRef(charSequenceClass);
    env->DeleteLocalRef(clipboardManager);
    env->DeleteLocalRef(contextClass);
    env->DeleteLocalRef(application);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(activityThreadClass);
    return result;
}

inline std::string getAndroidID(JNIEnv* suppliedEnv = nullptr) {
    if (!VM) return "";

    JNIEnv* env = suppliedEnv;
    bool attached = false;
    if (!env) {
        const jint state = VM->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
        if (state == JNI_EDETACHED) {
            if (VM->AttachCurrentThread(&env, nullptr) != JNI_OK) return "";
            attached = true;
        } else if (state != JNI_OK) {
            return "";
        }
    }
    if (!env) return "";

    std::string result;
    if (env->PushLocalFrame(32) != JNI_OK) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (attached) VM->DetachCurrentThread();
        return result;
    }

    do {
        jclass activityThread = env->FindClass("android/app/ActivityThread");
        if (!activityThread) break;
        jmethodID currentApplication = env->GetStaticMethodID(
            activityThread, "currentApplication", "()Landroid/app/Application;");
        if (!currentApplication) break;
        jobject application = env->CallStaticObjectMethod(activityThread, currentApplication);
        if (!application || env->ExceptionCheck()) break;

        jclass context = env->FindClass("android/content/Context");
        if (!context) break;
        jmethodID getResolver = env->GetMethodID(
            context, "getContentResolver", "()Landroid/content/ContentResolver;");
        if (!getResolver) break;
        jobject resolver = env->CallObjectMethod(application, getResolver);
        if (!resolver || env->ExceptionCheck()) break;

        jclass secure = env->FindClass("android/provider/Settings$Secure");
        if (!secure) break;
        jfieldID androidIdField = env->GetStaticFieldID(
            secure, "ANDROID_ID", "Ljava/lang/String;");
        if (!androidIdField) break;
        jstring androidIdName = static_cast<jstring>(
            env->GetStaticObjectField(secure, androidIdField));
        jmethodID getString = env->GetStaticMethodID(
            secure, "getString",
            "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;");
        if (!androidIdName || !getString) break;
        jstring id = static_cast<jstring>(
            env->CallStaticObjectMethod(secure, getString, resolver, androidIdName));
        if (!id || env->ExceptionCheck()) break;

        const char* chars = env->GetStringUTFChars(id, nullptr);
        if (chars) {
            result.assign(chars);
            env->ReleaseStringUTFChars(id, chars);
        }
    } while (false);

    if (env->ExceptionCheck()) env->ExceptionClear();
    env->PopLocalFrame(nullptr);
    if (attached) VM->DetachCurrentThread();
    return result;
}


inline JNIEnv* GetJNIEnv() {
    if (!VM) return nullptr;
    JNIEnv* env = nullptr;
    jint getEnvResult = VM->GetEnv((void**)&env, JNI_VERSION_1_6);
    if (getEnvResult == JNI_EDETACHED) {
        if (VM->AttachCurrentThread(&env, nullptr) != 0) {
            LOGE("Failed to attach thread to JVM");
            return nullptr;
        }
    } else if (getEnvResult != JNI_OK) {
        LOGE("Failed to get JNIEnv");
        return nullptr;
    } return env;
}
