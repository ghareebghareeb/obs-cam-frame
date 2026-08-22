# Camera Frame for OBS

[![Latest release](https://img.shields.io/github/v/release/ghareebghareeb/obs-cam-frame)](https://github.com/ghareebghareeb/obs-cam-frame/releases/latest)
[![Build](https://github.com/ghareebghareeb/obs-cam-frame/actions/workflows/push.yaml/badge.svg)](https://github.com/ghareebghareeb/obs-cam-frame/actions/workflows/push.yaml)

Camera Frame is an OBS Studio video filter that clips any camera, screen,
image, or other video source to a rounded rectangle, rounded square, circle,
or superellipse. It adds a GPU-rendered border and drop shadow without
clipping the shadow at the source edge.

## Download and install

Download the newest package from
[GitHub Releases](https://github.com/ghareebghareeb/obs-cam-frame/releases/latest).

### Windows

1. Download the `windows-x64.zip` archive.
2. Extract its `obs-cam-frame` folder into
   `%APPDATA%\obs-studio\plugins\`.
3. Restart OBS.

### macOS

1. Download the `macos-universal.pkg` installer.
2. Open it, then restart OBS.
3. If macOS blocks the unsigned installer, open **System Settings → Privacy &
   Security** and choose **Open Anyway**.

The universal package supports Apple Silicon and Intel Macs.

### Ubuntu 24.04

Download the `x86_64-ubuntu-gnu.deb` package, then run:

```sh
sudo apt install ./obs-cam-frame-*.deb
```

## Features

- Rounded rectangle, rounded square, circle, and superellipse presets
- Independent corner radii or a superellipse roundness control
- Adjustable width and height, or one size control for square shapes
- Color and opacity-aware inner border
- Drop shadow with offset, blur, spread, color, and opacity
- Zoom and pan inside the frame
- Automatic output padding for an unclipped shadow
- English and Arabic interface strings
- One-pass SDF shader with no third-party runtime dependencies

## Requirements

- OBS Studio 31 or newer
- macOS 13 or newer for the local Apple Silicon build
- CMake 3.28 or newer
- Ninja and Apple Command Line Tools for the local Apple Silicon preset
- Xcode 16 or newer for the official universal macOS preset

## Build from source on Apple Silicon

The local preset builds an arm64 plugin with Ninja and does not require the
full Xcode application:

```sh
cmake --preset macos-local
cmake --build --preset macos-local
```

The first configure downloads the OBS 31.1.1 public headers and links against
the `libobs` framework in the installed `/Applications/OBS.app`. Later builds
reuse CMake's download cache.

For a universal release build on a machine with Xcode:

```sh
cmake --preset macos
cmake --build --preset macos
```

The inherited OBS plugin-template workflows build macOS, Windows, and Ubuntu
artifacts on GitHub Actions.

## Install a local development build

Copy
`build_macos_local/RelWithDebInfo/obs-cam-frame.plugin` into:

```text
~/Library/Application Support/obs-studio/plugins/
```

Restart OBS after replacing the plugin.

To confirm loading, open **Help → Log Files → View Current Log** and search
for:

```text
[obs-cam-frame] plugin loaded successfully (version 0.2.0)
```

## Use

1. Add or select a camera, image, display capture, or other video source.
2. Open **Filters**.
3. Under **Effect Filters**, select **+ → Camera Frame**.
4. Choose **Rounded Rectangle**, **Rounded Square**, **Circle**, or
   **Superellipse**.
5. Adjust the shape, border, shadow, zoom, and pan groups. Changes render
   immediately in the preview.

Example starting point:

- Rounded Rectangle
- Linked radius: `48 px`
- Border: enabled, `4 px`, white
- Shadow: enabled, Y offset `12 px`, blur `24 px`, black at 60% opacity
- Zoom: `110%`

## Rendering design

The filter first renders its target to an OBS texture at the target's native
size. A single effect pass then evaluates a signed distance field for the
selected shape and composites the shadow, border, and source image using
premultiplied alpha. Output dimensions include symmetric padding calculated
from the active shadow and border settings.

## Manual verification

- Test 1920×1080 and 1080×1920 sources.
- Test an image containing transparent pixels.
- Move every slider and confirm immediate preview updates.
- Increase each radius beyond half the source width and confirm a stable shape.
- Use large positive and negative shadow offsets and confirm no clipping.
- Remove and re-add the filter, then close OBS and check the log for warnings.

## Scope

This version intentionally excludes face detection, inner shadows, glow,
gradient borders, presets, hotkeys, animation, and Gaussian alpha-following
blur.

## Support

Report bugs or request features through
[GitHub Issues](https://github.com/ghareebghareeb/obs-cam-frame/issues).

## License

GPL-2.0-or-later. See [LICENSE](LICENSE).
