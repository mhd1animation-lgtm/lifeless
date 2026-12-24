# Project Architecture & AI Context

## 1. Overview
A modern 3D First-Person Shooter (FPS) inspired by Half-Life 1 (interactive levels, triggers, responsive movement, weapons) built with modern PBR visuals.

## 2. Tech Stack & Environment
- **Language:** C++20 (MSVC, Visual Studio, Windows x64)
- **Graphics API:** DirectX 11 (`d3d11.lib`, `dxgi.lib`, `d3dcompiler.lib`)
- **Shaders:** HLSL (Shader Model 5.0)
- **Window & Input:** Win32 API (Raw Input for FPS mouse look)
- **Math:** DirectXMath (`DirectXMath.h`)
- **3D Models:** `cgltf` (glTF 2.0 / `.glb` only)
- **Textures:** `stb_image.h`
- **Physics:** Jolt Physics
- **Audio:** `miniaudio.h` (3D spatial audio)
- **Debug UI:** Dear ImGui (DX11 + Win32 backend)
- **Data/Levels:** `nlohmann/json`

## 3. Conventions & Coordinate System
- **Coordinate System:** Left-handed (DirectX standard: +X Right, +Y Up, +Z Forward).
- **Units:** 1 unit = 1 meter.
- **Resource Management:** Strict RAII. Use `Microsoft::WRL::ComPtr<T>` for all DX11 COM objects and `std::unique_ptr` / `std::shared_ptr` for engine objects. No raw `new`/`delete`.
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
├── ARCHITECTURE.md      # This file
├── Assets/              # .glb models, textures, audio, .json levels
├── Shaders/             # HLSL shaders (PBR.hlsl, Skybox.hlsl, PostProcess.hlsl)
├── External/            # Third-party libraries
└── Source/
	├── Core/            # Window.h, Input.h, Time.h, Types.h
	├── Renderer/        # DX11Context.h, Shader.h, Mesh.h, Material.h, Camera.h, Renderer.h
	├── Assets/          # ModelLoader.h, TextureLoader.h, ResourceManager.h
	├── Physics/         # PhysicsWorld.h, CharacterController.h, Raycast.h
	├── Audio/           # AudioEngine.h
	├── Game/            # Entity.h, Level.h, Player.h, WeaponSystem.h, TriggerSystem.h, AIController.h, Game.h
	└── UI/              # DebugUI.h, HUD.h

```
