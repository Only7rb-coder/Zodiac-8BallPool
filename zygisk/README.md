# Zygisk Module Directory

This directory holds the compiled native libraries for the Magisk / Zygisk module.

Structure expected by Magisk:
  zygisk/
    arm64-v8a/
      libzodiac.so
    armeabi-v7a/
      libzodiac.so

These .so files are produced by the CMake build (see app/src/main/jni/CMakeLists.txt)
and copied here by the packaging script (scripts/package_module.sh).

Do not commit prebuilt .so files to this directory; they are build artifacts.
