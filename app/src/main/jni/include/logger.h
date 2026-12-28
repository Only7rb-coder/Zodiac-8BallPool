#pragma once

// Compatibility wrapper for legacy include paths. Keep one logging definition.
#include "zodiac/logger.h"

#define ifl(cond) if ([&](){ bool b = (cond); if (b) LOGI(#cond); return b; }())
