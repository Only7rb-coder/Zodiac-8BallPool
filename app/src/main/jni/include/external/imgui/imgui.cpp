// stb_image has external definitions; compile them exactly once in this unity TU.
#define STB_IMAGE_IMPLEMENTATION
#include "inc/stb_image.h"

#include "src/imgui.cpp"
#include "src/imgui_draw.cpp"
#include "src/imgui_tables.cpp"
#include "src/imgui_widgets.cpp"
#include "src/backends/imgui_impl_android.cpp"
#include "src/backends/imgui_impl_opengl3.cpp"

#include "custom_theme.cpp"
