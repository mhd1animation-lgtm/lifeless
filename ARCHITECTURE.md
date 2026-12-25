# Project Architecture & AI Context

## 1. Overview
A Windows 3D engine prototype inspired by classic first-person shooters. It provides DirectX 11 rendering, glTF model loading, Jolt character/scene physics, spatial audio, scene serialization, and an in-engine Dear ImGui debug interface.

## 2. Tech Stack & Environment
- **Language:** C++20 (MSVC, Visual Studio, Windows x64)
- **Graphics API:** DirectX 11 (`d3d11.lib`, `dxgi.lib`, `d3dcompiler.lib`)
- **Shaders:** HLSL (currently `BasicColor.hlsl`, `ShadowDepth.hlsl`, and `Skybox.hlsl`)
- **Window & Input:** Win32 API (raw mouse and keyboard input, including FPS-style mouse look)
- **Math:** DirectXMath (`DirectXMath.h`)
- **3D Models:** `cgltf` (glTF 2.0 / `.glb` loading)
- **Textures:** `stb_image.h`
- **Physics:** Jolt Physics
- **Audio:** `miniaudio.h` (spatial audio)
- **Debug UI:** Dear ImGui with DirectX 11 and Win32 backends
- **Data/Scenes:** `nlohmann/json` scene serialization

## 3. Conventions & Coordinate System
- **Coordinate System:** Left-handed (DirectX standard: +X Right, +Y Up, +Z Forward).
- **Units:** 1 unit = 1 meter.
- **Resource Management:** Strict RAII. Use `Microsoft::WRL::ComPtr<T>` for DX11 COM objects and `std::unique_ptr` / `std::shared_ptr` for engine-owned objects. Avoid manual `new`/`delete`.
- **Naming:**
  - Classes/Structs: `PascalCase`
  - Functions/Methods: `PascalCase` or `camelCase` (stay consistent per file)
  - Member variables: `m_camelCase`
  - Constants/Enums: `PascalCase` or `UPPER_SNAKE_CASE`
- **Headers:** Use `#pragma once`. Forward-declare in `.h` files where possible to keep compile times fast.
- **UI & Code Language:** English-only strings, comments, and identifiers.

## 4. Directory Structure
```text
Root/
├── ARCHITECTURE.md
├── lifeless.vcxproj
├── Assets/
│   ├── Audio/
│   ├── Scenes/          # JSON scene files
│   └── test_model.glb
├── Shaders/
│   ├── BasicColor.hlsl
│   ├── ShadowDepth.hlsl
│   └── Skybox.hlsl
├── External/            # Third-party libraries
└── Source/
	├── Core/            # Window, input, timing, logging, console
	├── Assets/          # Model and texture loading
	├── Audio/           # Audio engine
	├── Physics/         # Jolt physics world and raycasts
	├── Player/          # Player character controller
	├── Renderer/        # DX11 context, camera, shaders, mesh, skybox
	├── Scene/           # Entities, transforms, scene state, JSON serialization
	└── UI/              # Dear ImGui panels and console integration
```

## 5. Runtime Systems
- `Source/main.cpp` owns the main loop and coordinates renderer, physics, scene, player, audio, and UI.
- `Source/Renderer/` contains DirectX 11 resources and the skybox/material rendering path.
- `Source/Physics/PhysicsWorld.h` owns Jolt initialization and scene-wide physics bodies.
- `Source/Player/PlayerController.h` implements the FPS character using Jolt CharacterVirtual.
- `Source/Scene/SceneSerializer.h` saves and loads `Assets/Scenes/default_scene.json` and scene settings.
- `Source/Core/Console.h` and `Source/Core/Logger.h` provide the runtime command console and in-memory log.
- `Source/UI/DebugUI.h` exposes renderer, physics, scene, player, interaction, and save/load controls.
