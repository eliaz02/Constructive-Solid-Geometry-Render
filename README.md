# Simple CSG Renderer

A lightweight, purely procedural C++ rendering engine built with OpenGL. It features a Constructive Solid Geometry (CSG) tree builder that reads OpenSCAD-like JSON data, compiles it into a tree, and evaluates Signed Distance Fields (SDFs) purely on the GPU via shader storage buffers.

This is a cleaned-up, standalone version of the renderer developed for **Hack More**, the one-day hackathon on modelling and rendering organised by Eurographics Italia alongside the STAG 2025 (Smart Tools and Applications in Graphics) conference at the University of Genoa.

## Disclaimer

This project was created for learning purposes, and recently underwent a massive cleanup. It used to be a full deferred rasterizer, but was trimmed down to act solely as a modern OpenGL procedural GPU renderer. External dependencies are minimal, and everything builds easily via CMake.

## Features

### Rendering Pipeline
- **SDF Raymarching**: Fully procedural rendering evaluating Signed Distance Fields on the GPU.
- **SSBO CSG Tree**: Constructs a flattened CSG tree on the CPU and uploads primitives and operations via Shader Storage Buffer Objects (SSBOs).
- **Infinite Resolution**: Geometry is defined mathematically rather than using polygons, yielding perfect curves.

### Asset Support
- **JSON Scene Loading**: Parses custom JSON files (similar to OpenSCAD structure) defining spheres, boxes, cylinders, and Boolean operations (Union, Subtract, Intersect).

### Architecture
- **GPU-Driven Evaluation**: The GPU dynamically traverses the CSG tree for every pixel.
- **Minimal Dependencies**: Stripped down from previously heavy dependencies to only what is strictly necessary.

## Dependencies

### Required Libraries (Included in `3dparty/`)
- **OpenGL 4.3+**: Core graphics API (requires SSBO support).
- **GLFW 3.4**: Window management and input handling.
- **GLM**: Mathematics library for graphics.
- **GLAD**: OpenGL loader.

### Build System
- **CMake 3.16+**: Cross-platform build system.
- **C++20**: Modern C++ standard.

## Installation & Building

### Prerequisites

| Platform | Requirement |
|---|---|
| Windows | [CMake 3.16+](https://cmake.org/download/), a C++20 compiler (MSVC 2022, MinGW-w64, or Clang) |
| Linux | `cmake`, `g++` or `clang++`, `libgl-dev`, `libglfw3-dev` (or build GLFW from the bundled source) |

> All other dependencies (GLFW, GLM, GLAD) are already included under `3dparty/` — no package manager step is needed for those.

---

### Windows

1. **Install CMake** — download and install from [cmake.org](https://cmake.org/download/). Make sure to tick *"Add CMake to the system PATH"*.
2. **Install a compiler** — the recommended option is [Visual Studio 2022](https://visualstudio.microsoft.com/) with the *"Desktop development with C++"* workload. MinGW-w64 also works.
3. **Open a terminal** (PowerShell or Developer Command Prompt) inside the `Rendering Project/` folder and run:

```powershell
cmake -B build
cmake --build build --config Release
```

4. Run the executable:

```powershell
.\build\Release\RenderingProject.exe path\to\scene.json
```

---

### Linux

1. **Install build tools:**

```bash
sudo apt-get update
sudo apt-get install -y cmake g++ libgl-dev
```

2. **Configure and build:**

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

3. Run the executable:

```bash
./build/RenderingProject path/to/scene.json
```

> On some distributions the bundled GLFW pre-built binaries won't work. If the link step fails with GLFW errors, install the system package: `sudo apt-get install libglfw3-dev` and replace the `target_link_directories` / `target_link_libraries` lines in `CMakeLists.txt` with `find_package(glfw3 REQUIRED)` and `target_link_libraries(RenderingProject PRIVATE glfw)`.

---

## Usage

Provide the path to a compatible JSON scene file as an argument when running the executable:

```bash
./build/Release/RenderingProject.exe path/to/scene.json
```

### Generating JSON from OpenSCAD

A Python script is included to convert an OpenSCAD `.csg` export into the JSON format consumed by this renderer.
Export your scene from OpenSCAD using **File → Export → Export as CSG...**, then run:

```bash
py openscad_to_json.py scene.csg scene.json
```

Supported OpenSCAD features:
| Feature | Support |
|---|---|
| `sphere` | ✅ |
| `cylinder` | ✅ |
| `cube` | ✅ |
| `union` | ✅ |
| `difference` | ✅ |
| `intersection` | ✅ |
| `multmatrix` | ✅ |
| `color` | ✅ |

## Controls

- **WASD**: Camera movement
- **Mouse**: Look around
- **Ctrl press**: Increase movement speed by 1.75x
- **Ctrl release**: Reset movement speed

## Technical Details

### GPU Tree Execution
1. **Parsing**: JSON is read, resolving node IDs, transforms, colors, and primitive parameters.
2. **Flattening**: The hierarchical CSG tree is transformed into two flat arrays: `GPUPrimitive` and `GPUOperation`.
3. **Upload**: These arrays are uploaded directly to GPU SSBOs.
4. **Drawing**: A single full-screen quad is drawn, and the Fragment Shader evaluates the SDF distance by traversing the SSBO arrays.

---

*This project was created as part of a computer graphics course, demonstrating modern rendering techniques and software architecture principles.*
