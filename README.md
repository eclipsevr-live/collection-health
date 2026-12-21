# Collection Health
Windows x64 status-bar plugin for OBS Studio 33.x. It adds three read-only numbers beside the existing CPU indicator: **GPU · Sources · Filters**.

- **GPU** is the busiest GPU engine across the Windows system, not OBS's own GPU usage. The plugin combines workload from all processes on each engine, then displays the busiest engine across the available adapters. If the counter is unavailable, it shows `n/a`.
- **Sources** counts distinct OBS inputs, including global audio. The same input reused in several scenes counts once. Scenes and groups are containers, not inputs.
- **Filters** counts configured filters on those inputs and scene/group containers, including disabled filters. These counts describe collection size, not what caused a slowdown. Use OBS Stats or a per-source profiler to diagnose performance.

## Install or remove
Close OBS Studio. From the Windows x64 release ZIP, copy the **collection-health** folder to `%ProgramData%\obs-studio\plugins\`. The result is `%ProgramData%\obs-studio\plugins\collection-health\collection-health.dll`. An administrator may be required. Start OBS Studio. For a portable copy, put the folder under its own `plugins\` directory instead.

To remove it, close OBS and remove just that **collection-health** folder. No settings, counters history, or scene data are saved by the plugin. No network access, audio capture, or streaming is performed by the plugin.

## Build from source
Use an **x64 Native Tools Command Prompt for VS 2022** with the Windows SDK installed. Download and unpack the OBS Studio **33.0.3** source and the **Windows x64 Qt build dependencies** listed in the OBS 33.0.3 CMakePresets.json. This source tag pins Qt **6.11.1**. Use `build.cmd` with those two directory paths. It emits `build\collection-health.dll`; it does not install the plugin.
```cmd
build.cmd C:\src\obs-studio-33.0.3 C:\deps\obs-qt-6.11.1
```
The first directory contains `libobs` and `frontend`; the second contains `include` and `lib`. If the Qt archive is unpacked into a top-level versioned subdirectory, pass that directory. The two `.def` files generate import libraries for the host-supplied OBS DLLs; the release does not bundle OBS or Qt.

- [OBS Studio 33.0.3 source](https://github.com/obsproject/obs-studio/tree/33.0.3)
- [OBS 33.0.3 dependency versions and checksums](https://github.com/obsproject/obs-studio/blob/33.0.3/CMakePresets.json)
- [Official Windows x64 Qt dependency archive](https://github.com/obsproject/obs-deps/releases/download/2026-10-23/windows-deps-qt6-2026-10-23-x64.zip)

## Quick check
In a disposable portable OBS copy, create two test inputs, reuse one in a second scene, and nest that scene in a third. Add a filter to one input and a disabled filter to the nested scene. The strip should increase by **2 sources and 2 filters**, not by the number of placements. Removing the disabled filter should lower only the filter count. A supported GPU should show a numeric value after the sampling timer warms up.

Independent plugin by Eclipse. Developed with AI assistance and tested in isolated OBS instances. Not an OBS Project release. GPL-2.0-or-later.
