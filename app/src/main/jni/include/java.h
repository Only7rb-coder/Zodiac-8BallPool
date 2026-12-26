#pragma once

#include <jni.h>
#include <string>
#include <cstddef>

#include "includes.h"

#define EXPORT extern "C" __attribute__((visibility("default")))

extern JavaVM* VM;

inline string GetClassName(JNIEnv* env, jclass clazz) {
    jclass classClass = env->FindClass("java/lang/Class");
    if (!classClass) {
        LOGE("Failed to find Class class");
        return "nullptr";
    }
    
    jmethodID getNameMethod = env->GetMethodID(classClass, "getName", "()Ljava/lang/String;");
    if (!getNameMethod) {
        LOGE("Failed to get getName method");
        return "nullptr";
    }
    
    jstring classNameStr = (jstring)env->CallObjectMethod(clazz, getNameMethod);
    if (!classNameStr) {
        LOGE("Failed to get class name");
        return "nullptr";
    }
    
    const char* classNameChars = env->GetStringUTFChars(classNameStr, nullptr);
    string className = classNameChars;
    env->ReleaseStringUTFChars(classNameStr, classNameChars);
    return className;
}

inline string GetClassName(JNIEnv* env, jobject object) {
    jclass objectClass = env->GetObjectClass(object);
    return GetClassName(env, objectClass);
}

inline string GetMethodName(JNIEnv* env, jobject method) {
    jclass methodClass = env->FindClass("java/lang/reflect/Method");
    if (!methodClass) {
        LOGE("Failed to find Method class");
        return "nullptr";
    }
    
    jmethodID getNameMethod = env->GetMethodID(methodClass, "getName", "()Ljava/lang/String;");
    if (!getNameMethod) {
        LOGE("Failed to get getName method");
        return "nullptr";
    }
    
    jstring methodNameStr = (jstring)env->CallObjectMethod(method, getNameMethod);
    if (!methodNameStr) {
        LOGE("Failed to get method name");
        return "nullptr";
    }
    
    const char* methodNameChars = env->GetStringUTFChars(methodNameStr, nullptr);
    string methodName = methodNameChars;
    env->ReleaseStringUTFChars(methodNameStr, methodNameChars);
    return methodName;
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

inline std::string getAndroidID(JNIEnv *env = nullptr) {
    if (!VM) return "";

    if (!env) {
        JNIEnv* env;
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

    auto activityThreadClass = env->FindClass("android/app/ActivityThread");
    auto sCurrentActivityThreadField = env->GetStaticFieldID(activityThreadClass, "sCurrentActivityThread", "Landroid/app/ActivityThread;");
    auto sCurrentActivityThread = env->GetStaticObjectField(activityThreadClass, sCurrentActivityThreadField);
    auto mInitialApplicationField = env->GetFieldID(activityThreadClass, "mInitialApplication", "Landroid/app/Application;");
    auto mInitialApplication = env->GetObjectField(sCurrentActivityThread, mInitialApplicationField);

    // Get ContentResolver
    auto contextClass = env->FindClass("android/content/Context");
    auto getContentResolverMethod = env->GetMethodID(contextClass, "getContentResolver", "()Landroid/content/ContentResolver;");
    auto contentResolver = env->CallObjectMethod(mInitialApplication, getContentResolverMethod);

    // Settings.Secure.ANDROID_ID
    auto settingsSecureClass = env->FindClass("android/provider/Settings$Secure");
    auto androidIdField = env->GetStaticFieldID(settingsSecureClass, "ANDROID_ID", "Ljava/lang/String;");
    auto androidIdStr = (jstring)env->GetStaticObjectField(settingsSecureClass, androidIdField);

    // Settings.Secure.getString(ContentResolver, ANDROID_ID)
    auto getStringMethod = env->GetStaticMethodID(settingsSecureClass, "getString", "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;");
    auto idJStr = (jstring)env->CallStaticObjectMethod(settingsSecureClass, getStringMethod, contentResolver, androidIdStr);

    std::string result;

    if (idJStr) {
        const char* idChars = env->GetStringUTFChars(idJStr, 0);
        result = idChars;
        env->ReleaseStringUTFChars(idJStr, idChars);
        env->DeleteLocalRef(idJStr);
    }

    if (settingsSecureClass) env->DeleteLocalRef(settingsSecureClass);
    if (androidIdStr) env->DeleteLocalRef(androidIdStr);
    if (contentResolver) env->DeleteLocalRef(contentResolver);
    if (contextClass) env->DeleteLocalRef(contextClass);
    if (mInitialApplication) env->DeleteLocalRef(mInitialApplication);
    if (activityThreadClass) env->DeleteLocalRef(activityThreadClass);

    LOGI("GetAndroidID: %s", result.c_str());
    return result;
}


inline JNIEnv* GetJNIEnv() {
    JNIEnv* env;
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
