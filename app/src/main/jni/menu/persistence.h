#pragma once
// ============================================================================
// menu/persistence.h — Floating-interface position persistence.
//
// Button and panel geometry is saved to a small JSON file inside the target
// application's files directory so placements survive process restarts. All
// file operations are fail-closed: a missing or corrupt file simply yields the
// default layout, never a crash.
// ============================================================================

#include "menu/safe_input.h"

#include <string>

namespace menu {

// Load a persisted layout into state. Fields absent from the file are left
// unchanged. Returns true on successful load; false (and state unchanged) on
// any error, missing file, or parse failure.
bool LoadMenuState(SafeMenuState& state, const std::string& packageName);

// Persist the current layout. Returns true on success; false on any error.
// Never throws.
bool SaveMenuState(const SafeMenuState& state, const std::string& packageName);

// Files directory used for persistence: /data/data/<package>/files/
std::string PersistenceDirectory(const std::string& packageName);

} // namespace menu
