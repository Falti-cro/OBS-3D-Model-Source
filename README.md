# OBS 3D Model Source

A native Windows x64 OBS Studio source for rendering one Wavefront OBJ model per source.

## Target

- OBS Studio 28.x (Windows x64)
- C++17 / CMake
- OBJ geometry with MTL materials and image textures
- Per-source transform controls: position, rotation and scale
- Transparent OBS output
- Fixed default perspective; no camera/FOV controls in v1
- No mouse interaction. Keyboard hotkeys are planned for a later version.

## Current development status

This repository is the project scaffold. The source registration, OBJ/MTL loader, GPU mesh upload/rendering, and packaging are being implemented in milestones. A successful CI build is not yet a claim that the 3D renderer is complete.

## Planned source properties

- OBJ file
- Model width and height
- Position X/Y/Z
- Rotation X/Y/Z
- Scale X/Y/Z
- Basic lighting and material options

## Build

The GitHub Actions workflow builds the Windows x64 plugin and uploads a ZIP artifact when the required OBS 28 development SDK is configured. See the workflow and build instructions as they evolve.

## License

GPL-2.0-or-later.
