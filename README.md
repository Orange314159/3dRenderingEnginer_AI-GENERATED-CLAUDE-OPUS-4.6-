# 3D Rendering Engine

A real-time 3D renderer built from scratch with OpenGL, featuring dual render pipelines (rasterization + raytracing), a 6-axis free camera, BVH acceleration structure visualization, and a procedural starfield skybox.

---

## Table of Contents

- [Features](#features)
- [Prerequisites](#prerequisites)
- [Building](#building)
- [Running](#running)
- [Controls](#controls)
- [Loading Custom Models](#loading-custom-models)
- [Project Structure](#project-structure)
- [Render Modes](#render-modes)
- [Shaders](#shaders)

---

## Features

- **Dual Render Pipeline** — Switch between rasterized Blinn-Phong shading and SDF raymarching in real time
- **6-Axis Free Camera** — Full translation (WASD + vertical) and rotation (mouse look + roll) using quaternions — no gimbal lock
- **OBJ Model Loading** — Supports `v`, `v/vt`, `v/vt/vn`, and `v//vn` face formats with automatic triangulation
- **BVH Acceleration Structure** — Median-split bounding volume hierarchy built over mesh triangles, with toggleable wireframe debug visualization
- **Procedural Skybox** — Deep-space gradient with twinkling stars and animated nebula — no texture files needed
- **Wireframe Mode** — Inspect mesh topology at the press of a key

---

## Prerequisites

Install the required development libraries:

```bash
sudo apt install cmake libglew-dev libglfw3-dev libglm-dev
```

| Library | Purpose |
|---------|---------|
| **CMake** ≥ 3.10 | Build system |
| **GLEW** | OpenGL extension loading |
| **GLFW3** | Window creation & input handling |
| **GLM** | Math library (vectors, matrices, quaternions) |
| **OpenGL** ≥ 3.3 | Graphics API (provided by your GPU driver) |

---

## Building

```bash
# From the project root
mkdir build && cd build
cmake ..
make -j$(nproc)
```

The build system automatically copies `shaders/` and `assets/` into the build directory.

---

## Running

```bash
# From the build directory
./3dRenderer
```

The application opens a 1280×720 window with your mouse captured for camera control. The default model (`assets/model.obj`) loads automatically.

---

## Controls

### Camera Movement

| Key | Action |
|-----|--------|
| `W` | Move forward |
| `S` | Move backward |
| `A` | Move left |
| `D` | Move right |
| `Space` | Move up |
| `Left Shift` | Move down |
| `Mouse` | Look around (pitch & yaw) |
| `Q` | Roll left (counter-clockwise) |
| `E` | Roll right (clockwise) |

### Render Toggles

| Key | Action |
|-----|--------|
| `Tab` | **Switch render mode** — toggles between Raster and Raytrace pipelines |
| `F1` | **Toggle wireframe** — renders mesh edges only (raster mode) |
| `F2` | **Toggle BVH visualization** — draws green wireframe bounding boxes around the BVH nodes |

### Window

| Key | Action |
|-----|--------|
| `Escape` | Release / recapture the mouse cursor |
| `Ctrl + Q` | Quit the application |

> **Tip:** All toggles print their current state to the terminal (e.g. `[input] Render mode: Raytrace`), so check your console for confirmation.

---

## Loading Custom Models

The renderer loads a Wavefront OBJ file from `assets/model.obj` at startup. To use a different model:

### Option 1: Replace the default file
```bash
# Copy your model into the assets folder
cp /path/to/your/model.obj assets/model.obj

# Rebuild to copy assets into the build folder
cd build && cmake .. && make
```

### Option 2: Add multiple models
Place additional `.obj` files in the `assets/` directory. To switch which model loads, edit the path in `src/main.cpp`:

```cpp
// Line 34 — change the file path here
Mesh mesh = loadOBJ("assets/your_model.obj");
```

Then rebuild with `cd build && make`.

### Supported OBJ Features

| Feature | Format | Supported |
|---------|--------|-----------|
| Vertex positions | `v x y z` | ✅ |
| Texture coordinates | `vt u v` | ✅ |
| Normals | `vn x y z` | ✅ |
| Faces (position only) | `f v1 v2 v3` | ✅ |
| Faces (pos/tex) | `f v1/vt1 v2/vt2 v3/vt3` | ✅ |
| Faces (pos/tex/norm) | `f v1/vt1/vn1 v2/vt2/vn2 v3/vt3/vn3` | ✅ |
| Faces (pos//norm) | `f v1//vn1 v2//vn2 v3//vn3` | ✅ |
| N-gon faces | `f v1 v2 v3 ... vN` | ✅ (auto-triangulated) |
| Flat normal generation | — | ✅ (when normals absent) |

> **Note:** Materials (`.mtl`), textures, and groups are not yet supported. The mesh renders with a default Blinn-Phong material.

---

## Project Structure

```
3dRenderingEngine/
├── CMakeLists.txt              # Build configuration
├── README.md                   # This file
├── .gitignore
├── assets/
│   └── model.obj               # Default mesh (cube)
├── shaders/
│   ├── shader.glsl             # Raster pipeline — Blinn-Phong lighting
│   ├── raycast.glsl            # Raytrace pipeline — SDF ray marching
│   └── skybox.glsl             # Procedural starfield skybox
├── include/
│   ├── main.hpp                # Window constants & RenderMode enum
│   ├── graphics.hpp            # Rendering API declarations
│   ├── camera.hpp              # 6-DOF quaternion camera class
│   ├── userInput.hpp           # Input callback & polling API
│   └── meshLoader.hpp          # Mesh, BVH, and AABB types
└── src/
    ├── main.cpp                # Entry point & render loop
    ├── graphics.cpp            # Shader loading, raster/raytrace/skybox rendering
    ├── camera.cpp              # Quaternion-based camera implementation
    ├── userInput.cpp           # Keyboard & mouse input processing
    └── meshLoader.cpp          # OBJ parser, BVH builder, debug visualization
```

---

## Render Modes

### Raster Mode (default)

The standard OpenGL pipeline with Blinn-Phong shading:
- Ambient + diffuse + specular lighting
- Point light at position (3, 5, 4)
- Procedural skybox rendered behind geometry
- Supports wireframe overlay (`F1`) and BVH debug boxes (`F2`)

### Raytrace Mode (press `Tab`)

A full-screen SDF (Signed Distance Field) ray marcher running entirely in the fragment shader:
- Per-pixel ray casting from the camera
- Currently renders a test sphere primitive
- Camera movement works identically to raster mode
- To add custom SDF geometry, edit `sceneSDF()` in `shaders/raycast.glsl`

---

## Shaders

All shaders use a single-file format with `#ifdef` guards. The vertex and fragment stages live in the same `.glsl` file, separated by `#ifdef VERTEX_SHADER` / `#ifdef FRAGMENT_SHADER`. The engine injects the appropriate `#define` after the `#version` line when compiling.

| Shader | Purpose |
|--------|---------|
| `shader.glsl` | Blinn-Phong lit mesh rendering |
| `raycast.glsl` | SDF ray marching with sphere-traced lighting |
| `skybox.glsl` | Procedural gradient sky + star field + nebula |

To modify shaders, edit the files in the `shaders/` directory and rebuild (`cmake .. && make` copies them to the build folder).

---

## License

This project is provided as-is for educational purposes.
