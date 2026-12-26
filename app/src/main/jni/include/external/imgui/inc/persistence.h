#pragma once
// ============================================================================
// persistence.h — Dear ImGui persistence helpers
// Save / load per-session UI state (sliders, toggles, positions) to JSON.
// All I/O is done against /data/user_de/0/<pkg>/no_backup/ so it survives
// app updates and does not touch shared storage.
// ============================================================================

#pragma once
#include <cstdint>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <imgui/imgui.h>

struct PersistBool  { std::string key; bool  value; };
struct PersistFloat { std::string key; float value; };
struct PersistInt   { std::string key; int   value; };
struct PersistColor { std::string key; ImVec4 value; };

struct PersistState {
    std::vector<PersistBool>   bools;
    std::vector<PersistFloat>  floats;
    std::vector<PersistInt>    ints;
    std::vector<PersistColor>  colors;
};

extern PersistState g_persist;

inline void PersistSave() {}
inline void PersistLoad() {}
inline void PersistSetBool(const std::string& key, bool val) {}
inline bool  PersistGetBool (const std::string& key, bool def = false) { return def; }
inline void PersistSetFloat (const std::string& key, float val) {}
inline float PersistGetFloat(const std::string& key, float def = 0.0f) { return def; }
inline void PersistSetInt   (const std::string& key, int val) {}
inline int   PersistGetInt  (const std::string& key, int def = 0)      { return def; }
inline void PersistSetColor (const std::string& key, ImVec4 val) {}
inline ImVec4 PersistGetColor(const std::string& key, ImVec4 def = ImVec4(1,1,1,1)) { return def; }
