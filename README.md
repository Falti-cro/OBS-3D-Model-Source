# 3D Model

An OBS Studio source for loading and rendering Wavefront OBJ models.

## What it does

- Loads OBJ geometry and its referenced MTL materials.
- Uses material colors and supported texture maps, including diffuse, normal, metallic and roughness maps where present.
- Loads an optional environment map.
- Provides independent X/Y/Z controls for model position, rotation and scale.
- Supports autorotation on each axis, with an adjustable RPM value.
- Provides camera zoom, height, tilt, field of view and pan controls.
- Includes perspective guide lines for the X, Y and Z axes.
- Provides a directional light and an optional point light, with controls for direction or position, intensity and color.
- Renders with transparency into OBS.

The model can be reloaded after the OBJ or its related files have changed. The source also exposes material and lighting controls for adjusting how the model is rendered.

## Requirements

- OBS Studio 28.x
- Windows x64

## Installation

Download the latest installer from [GitHub Releases](https://github.com/Falti-cro/obs-3d-model-source/releases):

**3D-Model-Setup-vX.Y.Z.exe**

Close OBS Studio before installing, then restart OBS.

## Build

The project uses CMake and the OBS Studio plugin API. GitHub Actions builds the Windows x64 installer. Tagged versions (vX.Y.Z) are published as GitHub Releases.

## License

See the repository license file.
