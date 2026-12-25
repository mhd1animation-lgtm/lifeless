# Project Architecture & AI Context

## 1. Overview
A Windows 3D engine prototype inspired by classic first-person shooters. It provides DirectX 11 rendering, glTF model loading, Jolt character/scene physics, one-shot audio playback, scene serialization, core gameplay state (player health, enemies, game states), and an in-engine Dear ImGui debug interface.

## 2. Tech Stack & Environment
- **Language:** C++20 (MSVC, Visual Studio, Windows x64)
- **Graphics API:** DirectX 11 (`d3d11.lib`, `dxgi.lib`, `d3dcompiler.lib`)
- **Shaders:** HLSL (currently `BasicColor.hlsl` [PBR + normal map + shadow map + IBL], `ShadowDepth.hlsl`, and `Skybox.hlsl`)
- **Window & Input:** Win32 API (raw mouse and keyboard input via `RegisterRawInputDevices` / `WM_INPUT` / `GetRawInputData` in `Source/Core/Input.cpp`, including FPS-style mouse look)
- **Math:** DirectXMath (`DirectXMath.h`)
- **3D Models:** `cgltf` (glTF 2.0 / `.glb` loading)
- **Textures:** `stb_image.h`
- **Physics:** Jolt Physics
- **Audio:** `miniaudio.h` (non-spatial one-shot playback via `PlayOneShot(path, volume, pitch)`)
- **Debug UI:** Dear ImGui with DirectX 11 and Win32 backends
- **Data/Scenes:** `nlohmann/json` scene serialization

## 3. Conventions & Coordinate System
- **Coordinate System:** Left-handed (DirectX standard: +X Right, +Y Up, +Z Forward via `XMMatrixLookToLH`, `XMMatrixPerspectiveFovLH`, `XMMatrixLookAtLH`, `XMMatrixOrthographicLH`).
- **Units:** 1 unit = 1 meter.
- **Resource Management:** Strict RAII is preferred. Use `Microsoft::WRL::ComPtr<T>` for DX11 COM objects and `std::unique_ptr` / `std::shared_ptr` for engine-owned objects. Avoid manual `new`/`delete` for new code.
  - *Current exceptions:* `Source/Physics/PhysicsWorld.cpp` (lines 212, 264 for `JPH::Factory`) and `Source/Player/PlayerController.cpp` (lines 68, 113 for `JPH::CharacterVirtual`).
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
├── lifeless.slnx
├── lifeless.vcxproj
├── Assets/
│   ├── Audio/           # test.wav, land.wav, jump.wav, footstep.wav
│   ├── Scenes/          # JSON scene files (e.g., default_scene.json, Level1.json)
│   └── test_model.glb
├── Shaders/
│   ├── BasicColor.hlsl
│   ├── ShadowDepth.hlsl
│   └── Skybox.hlsl
├── External/            # Third-party libraries
└── Source/
    ├── Assets/          # Model and texture loading
    ├── Audio/           # Audio engine (miniaudio wrapper)
    ├── Core/            # Window, input, timing, logging, console
    ├── Game/            # GameState, Health, Enemy logic
    ├── Physics/         # Jolt physics world, TriggerBox, and raycasts
    ├── Player/          # Player character controller
    ├── Renderer/        # DX11 context, camera, shaders, mesh, skybox, DebugRenderer.h
    ├── Scene/           # Entities, transforms, scene state, JSON serialization
    └── UI/              # Dear ImGui panels and console integration
```

## 5. Runtime Systems
- `Source/main.cpp` owns the main loop and coordinates renderer, physics, scene, game state, player, audio, and UI. It loads `Assets/Scenes/default_scene.json` when entering `Playing` mode (line 498) and supports loading additional levels via `LoadLevel`.
- `Source/Renderer/` contains DirectX 11 resources, material/shadow/skybox rendering paths, and `DebugRenderer.h` (note: its implementation currently lives inside `Source/Renderer/Skybox.cpp` at line 315).
- `Source/Physics/PhysicsWorld.h` owns Jolt initialization, scene-wide physics bodies (Static/Dynamic boxes, `TriggerBox`), and raycasts.
- `Source/Player/PlayerController.h` implements the FPS character using `JPH::CharacterVirtual` (walk, sprint, jump, footstep/landing audio triggers).
- `Source/Game/` defines gameplay states and combat basics: `GameState.h` (`MainMenu`, `Playing`, `Editor`, `Paused`), `Health.h`, and `Enemy.h` / `Enemy.cpp` (chases player, attacks, dies, and respawns).
- `Source/Audio/AudioEngine.h` / `.cpp` wraps `miniaudio.h` for non-spatial one-shot sound playback (`PlayOneShot(path, volume, pitch)`). No 3D listener or spatialization is currently implemented.
- `Source/Scene/SceneSerializer.h` is a generic path-based JSON serializer for scene data and settings. While `Source/main.cpp` loads `default_scene.json`, the default path used in `Source/Core/Console.cpp` (lines 256, 264) and `Source/UI/DebugUI.cpp` (line 46) is `Level1.json`.
- `Source/Core/Console.h` and `Source/Core/Logger.h` provide the runtime command console and logging (both in-memory and written to `lifeless.log` via `Source/Core/Logger.cpp` at line 67).
- `Source/UI/DebugUI.h` exposes renderer, physics, scene, player, interaction, and save/load controls.