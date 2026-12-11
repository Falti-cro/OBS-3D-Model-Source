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

Open the [GitHub Releases](https://github.com/Falti-cro/OBS-3D-Model-Source/releases) page and download the latest **3D-Model-Setup-vX.Y.Z.exe** installer. Run it, select the OBS Studio installation directory if it is not detected automatically, and restart OBS Studio.

The installer places the plugin DLL and shader in the corresponding OBS directories. It is x64-only and validates the selected OBS installation folder.

## Build and versioning

GitHub Actions builds against OBS Studio 28.1.2 and uploads a versioned installer artifact. Tagged versions (vX.Y.Z) are also published as GitHub Releases with a permanent installer download. Development builds use 0.2.0-dev; official releases use an explicit semantic version independent of the Actions run number.

## License

GPL-2.0-or-later.
