#include "menu/persistence.h"

#include "zodiac/diagnostic.h"

#include <android/log.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>

namespace {

constexpr char kStateFileName[] = "zodiac_menu_state.json";

// Read an entire file into a string. Returns false on any error.
bool ReadFile(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream contents;
    contents << in.rdbuf();
    out = contents.str();
    return static_cast<bool>(in) || !out.empty();
}

// Append a JSON number field if the value is finite.
void WriteField(std::ofstream& out, const char* key, double value) {
    if (out && std::isfinite(value)) {
        out << "\"" << key << "\":" << value << ",";
    }
}

// Append a JSON string field.
void WriteField(std::ofstream& out, const char* key, const std::string& value) {
    if (out) {
        out << "\"" << key << "\":\"";
        for (char c : value) {
            if (c == '"' || c == '\\') out << '\\';
            out << c;
        }
        out << "\",";
    }
}

// Parse a double from a "key":"value" or "key":value fragment.
// Returns false if not present or not a finite number.
bool ReadField(const std::string& json, const char* key, double& value) {
    std::string search = "\"" + std::string(key) + "\"";
    size_t pos = json.find(search);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + search.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' ||
                                 json[pos] == '\n' || json[pos] == '\r')) ++pos;
    if (pos >= json.size()) return false;
    size_t end = pos;
    while (end < json.size() && (json[end] >= '0' && json[end] <= '9' ||
                                 json[end] == '.' || json[end] == '-' ||
                                 json[end] == '+' || json[end] == 'e' ||
                                 json[end] == 'E')) ++end;
    if (end == pos) return false;
    char* endPtr = nullptr;
    double parsed = std::strtod(json.substr(pos, end - pos).c_str(), &endPtr);
    if (endPtr == json.substr(pos, end - pos).c_str() || !std::isfinite(parsed))
        return false;
    value = parsed;
    return true;
}

} // namespace

namespace menu {

std::string PersistenceDirectory(const std::string& packageName) {
    return "/data/data/" + packageName + "/files";
}

bool LoadMenuState(SafeMenuState& state, const std::string& packageName) {
    if (packageName.empty()) return false;
    const std::string path = PersistenceDirectory(packageName) + "/" + kStateFileName;
    std::string json;
    if (!ReadFile(path, json)) return false;

    double value = 0.0;
    bool changed = false;
    if (ReadField(json, "buttonX", value)) { state.buttonX = static_cast<float>(value); changed = true; }
    if (ReadField(json, "buttonY", value)) { state.buttonY = static_cast<float>(value); changed = true; }
    if (ReadField(json, "buttonSize", value)) { state.buttonSize = static_cast<float>(value); changed = true; }
    if (ReadField(json, "panelX", value)) { state.panelX = static_cast<float>(value); changed = true; }
    if (ReadField(json, "panelY", value)) { state.panelY = static_cast<float>(value); changed = true; }
    if (ReadField(json, "panelWidth", value)) { state.panelWidth = static_cast<float>(value); changed = true; }
    if (ReadField(json, "panelHeight", value)) { state.panelHeight = static_cast<float>(value); changed = true; }
    if (ReadField(json, "opacity", value)) { state.opacity = static_cast<float>(value); changed = true; }
    if (ReadField(json, "uiScale", value)) { state.uiScale = static_cast<float>(value); changed = true; }

    if (changed) {
        state.initializedLayout = true;
        state.layoutScreenWidth = 0;
        state.layoutScreenHeight = 0;
        __android_log_print(ANDROID_LOG_INFO, "ZodiacMenu", "Menu layout persisted state loaded");
    }
    return changed;
}

bool SaveMenuState(const SafeMenuState& state, const std::string& packageName) {
    if (packageName.empty()) return false;
    const std::string dir = PersistenceDirectory(packageName);
    if (mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST) {
        __android_log_print(ANDROID_LOG_WARN, "ZodiacMenu",
                            "Cannot create persistence directory %s", dir.c_str());
        return false;
    }
    const std::string path = dir + "/" + kStateFileName;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        __android_log_print(ANDROID_LOG_WARN, "ZodiacMenu",
                            "Cannot open persistence file %s for writing", path.c_str());
        return false;
    }
    out << "{\n";
    WriteField(out, "buttonX", state.buttonX);
    WriteField(out, "buttonY", state.buttonY);
    WriteField(out, "buttonSize", state.buttonSize);
    WriteField(out, "panelX", state.panelX);
    WriteField(out, "panelY", state.panelY);
    WriteField(out, "panelWidth", state.panelWidth);
    WriteField(out, "panelHeight", state.panelHeight);
    WriteField(out, "opacity", state.opacity);
    WriteField(out, "uiScale", state.uiScale);
    out << "\"persisted\":true\n";
    out << "}\n";
    return static_cast<bool>(out);
}

} // namespace menu
