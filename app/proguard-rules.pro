# 1. More aggressive renaming
-optimizationpasses 5
-allowaccessmodification
-overloadaggressively
-repackageclasses ''

# 2. Maximum Metadata Stripping
# This removes line numbers, source files, and generic signatures
-keepattributes !*Annotation*,!Signature,!InnerClasses,!EnclosingMethod,!SourceFile,!LineNumberTable

# 3. Kill the Logs
# Removes Log calls from the dex (stealth)
-assumenosideeffects class android.util.Log {
    public static *** d(...);
    public static *** v(...);
    public static *** i(...);
    public static *** w(...);
    public static *** e(...);
}

# 4. Protect MainActivity entry points used by native JNI
-keep class com.zodiac.eightballpool.mod.MainActivity {
    public static byte[] fetchRemotePanelSettings(java.lang.String);
    public static void showRemoteNotification(int, java.lang.String, java.lang.String);
    public static void playUiSound(int);
    public static java.lang.String getExpTime();
    public static boolean MenuColor();
}

# 5. JNI Protection (necessary since we use NDK)
-keepclasseswithmembernames class * {
    native <methods>;
}

# 6. libsu (Required to keep root functions working)
-keep class com.topjohnwu.libsu.** { *; }

# 7. Keep Zygisk entry points
-keep class com.zodiac.eightballpool.mod.** { *; }
