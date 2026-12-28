#include "test.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

REGISTER_TEST(module_prop_version_is_canonical) {
    const std::string root = "app/..";
    std::string modulePropPath = "module.prop";
    std::ifstream f(modulePropPath);
    TEST_ASSERT(f.good());
    std::string content((std::istreambuf_iterator<char>(f)),
                        std::istreambuf_iterator<char>());
    // module.prop must contain version=2.0.3-56.36.3 and versionCode=203
    TEST_ASSERT(content.find("version=2.0.3-56.36.3") != std::string::npos);
    TEST_ASSERT(content.find("versionCode=203") != std::string::npos);
    return true;
}

REGISTER_TEST(cmake_has_version_defines) {
    std::ifstream f("app/src/main/jni/CMakeLists.txt");
    TEST_ASSERT(f.good());
    std::string content((std::istreambuf_iterator<char>(f)),
                        std::istreambuf_iterator<char>());
    // CMake must forward both version name and version code.
    TEST_ASSERT(content.find("APP_VERSION") != std::string::npos);
    TEST_ASSERT(content.find("APP_VERSION_CODE") != std::string::npos);
    TEST_ASSERT(content.find("ZODIAC_MODULE_VERSION") != std::string::npos);
    TEST_ASSERT(content.find("ZODIAC_MODULE_VERSION_CODE") != std::string::npos);
    return true;
}

REGISTER_TEST(gradle_reads_module_prop_version) {
    std::ifstream f("app/build.gradle");
    TEST_ASSERT(f.good());
    std::string content((std::istreambuf_iterator<char>(f)),
                        std::istreambuf_iterator<char>());
    TEST_ASSERT(content.find("moduleProperties") != std::string::npos);
    TEST_ASSERT(content.find("appVersionName") != std::string::npos);
    TEST_ASSERT(content.find("appVersionCode") != std::string::npos);
    return true;
}

static bool is_old_version(const std::string& a, const std::string& b) {
    // Compare two dot-separated version strings component-wise.
    size_t i = 0, j = 0;
    while (i < a.size() || j < b.size()) {
        int va = 0, vb = 0;
        while (i < a.size() && a[i] >= '0' && a[i] <= '9') {
            va = va * 10 + (a[i] - '0');
            ++i;
        }
        while (j < b.size() && b[j] >= '0' && b[j] <= '9') {
            vb = vb * 10 + (b[j] - '0');
            ++j;
        }
        if (va < vb) return true;
        if (va > vb) return false;
        if (i < a.size()) ++i; // skip '.'
        if (j < b.size()) ++j;
    }
    return false;
}

REGISTER_TEST(version_code_greater_than_previous) {
    // versionCode 203 must be greater than 201 (the old workflow default).
    TEST_ASSERT(!is_old_version("203", "201"));
    TEST_ASSERT(is_old_version("201", "203"));
    return true;
}

REGISTER_TEST(report_artifact_has_build_info_fields) {
    // The release directory may not exist on host CI; just assert the
    // report script references these fields.
    std::ifstream f("scripts/package_module.sh");
    TEST_ASSERT(f.good());
    std::string content((std::istreambuf_iterator<char>(f)),
                        std::istreambuf_iterator<char>());
    TEST_ASSERT(content.find("MODULE_VERSION") != std::string::npos);
    TEST_ASSERT(content.find("MODULE_VERSION_CODE") != std::string::npos);
    TEST_ASSERT(content.find("zygisk_module_entry") != std::string::npos);
    return true;
}

REGISTER_TEST(packaging_validates_elf_and_symbols) {
    std::ifstream f("scripts/package_module.sh");
    TEST_ASSERT(f.good());
    std::string content((std::istreambuf_iterator<char>(f)),
                        std::istreambuf_iterator<char>());
    TEST_ASSERT(content.find("readelf -h") != std::string::npos);
    TEST_ASSERT(content.find("readelf --dyn-syms") != std::string::npos);
    TEST_ASSERT(content.find("zygisk_module_entry") != std::string::npos);
    TEST_ASSERT(content.find("unzip -t") != std::string::npos);
    return true;
}
