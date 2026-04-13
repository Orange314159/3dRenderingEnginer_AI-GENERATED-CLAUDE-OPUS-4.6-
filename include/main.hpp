#pragma once

// ============================================================
//  main.hpp — Application entry & global forward declarations
// ============================================================

// Window defaults
constexpr int   WINDOW_WIDTH  = 1280;
constexpr int   WINDOW_HEIGHT = 720;
constexpr char  WINDOW_TITLE[] = "3D Renderer";

// Render mode toggle
enum class RenderMode {
    Raster,
    Raytrace
};
