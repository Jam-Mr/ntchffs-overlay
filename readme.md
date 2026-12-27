# ntchffs-overlay — Windows 11 Edition

An independently maintained, Windows 11-inspired fork of [ntchffs-overlay](https://github.com/notch4ff4/ntchffs-overlay) by **notch4ff4**, based on upstream [1.2.0](https://github.com/notch4ff4/ntchffs-overlay/releases/tag/1.2.0).

This edition is not an official upstream release. The original copyright, license and contributors are retained. See [the original README](README.upstream.md), [LICENSE](LICENSE) and [third-party licenses](LICENSES.md).

## Stable edition

- Compact horizontal and vertical overlay layouts with Windows 11-inspired styling.
- Updated media gallery and settings appearance.
- Gallery volume slider supports dragging and mouse-wheel adjustment.
- Redesigned notifications, including hotkey hints.
- Existing OBS integration, plugin identity, and hotkeys are maintained.

Verified in OBS Studio 32.2.2 (Windows x64). Export reliability improvements are developed separately and must be tested before replacing the stable release.

## Installation

Requires OBS Studio 32.2+ on Windows x64. The stable ZIP contains the plugin binary, locales and corresponding source. No compiler is needed to install it.

1. Save any pending replay and exit OBS completely.
2. Back up the existing ntchffs-overlay DLL and data directory.
3. Extract the ZIP's obs-plugins and data directories into the OBS installation root (the folder containing bin, data and obs-plugins). Approve replacement of the old plugin files.
4. Start OBS and open the overlay with your configured hotkey (Alt+Z if already configured).

Do not install this alongside another copy of the original plugin. Both use the same plugin identity to preserve settings. Restore the backed-up files to roll back.

## Build from source

Use Visual Studio 2022 C++ Build Tools (MSVC v143), a Windows SDK, CMake 3.28 or later, and the pinned OBS dependencies in buildspec.json.

    cmake --preset windows-x64
    cmake --build --preset windows-x64 --config RelWithDebInfo

The built DLL appears in build_x64/RelWithDebInfo. The runtime data is in data/.

## Development

The win11-stable branch represents the known-good design baseline. Functional fixes should be developed and tested in separate branches before integration. Do not commit build caches, private OBS settings, personal media, or credentials.

## Credits

- **notch4ff4** — original author and upstream maintainer.
- **Jam-Mr** — Windows 11 edition maintainer.
- **Pasha (OpenAI)** — AI assistant contributing to design, implementation, testing and documentation.

Original project and credits: https://github.com/notch4ff4/ntchffs-overlay

Licensed under GNU GPL v2 or later; see the source notices and LICENSE.
