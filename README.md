# OBS 3D Model Source

A native Windows x64 OBS Studio source for rendering Wavefront OBJ models.

## Requirements

- OBS Studio 28.x (Windows x64)
- Windows 10/11 x64

## Features

- OBJ geometry with MTL materials and image textures
- Per-source position, rotation and scale controls
- Camera orbit, zoom, height, tilt, field of view and pan
- Directional and point lighting
- Environment maps and material texture maps
- Perspective guides
- Transparent OBS output

## Installation

1. Download `setup.exe` from the latest GitHub Actions build artifact.
2. Run the installer.
3. Select the OBS Studio installation directory if it is not detected automatically.
4. Restart OBS Studio.

The installer places the plugin DLL and its shader in the corresponding OBS directories. The installer is x64-only and validates the selected OBS installation folder.

## Build

GitHub Actions builds the Windows x64 plugin against OBS Studio 28.1.2 and packages it as `setup.exe` using Inno Setup. The workflow uploads the installer as its build artifact.

## License

GPL-2.0-or-later.
