# Decisions

## Official template baseline

The project starts from `obsproject/obs-plugintemplate` commit
`3e7d7ac3b5342cd7d9b88890b9c70b472d1520fc` so local and CI behavior can be
reproduced.

## Local macOS generator

Local Apple Silicon development uses Ninja Multi-Config because this machine
has Apple Command Line Tools but not the full Xcode application. The official
Xcode presets remain unchanged for universal macOS CI and release builds. The
local deployment target is macOS 13 to match the installed OBS 32 libobs
framework. CMake fetches OBS 31.1.1 public headers so the resulting module
keeps the minimum API target while linking to the locally installed framework.

## Border placement

The border is rendered inside the selected shape. This keeps the requested
shape dimensions stable while allowing the image and border to composite
correctly over transparent sources.

## Pixel units

Radius, border, and shadow settings use source pixels as specified. A future
relative-units mode can be added without changing the saved setting names.

## Preset shape sizing

Circle and rounded-square presets use one percentage-based size control tied
to the source's shorter side, so they remain geometrically square on portrait
and landscape sources. Existing rounded-rectangle and superellipse settings
keep their independent width and height controls.
