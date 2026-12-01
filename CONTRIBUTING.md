# Contributing to Codex Pulse

Small, focused changes are welcome. For a larger feature, open an issue first so the intended behavior is clear.

## Build and test

Install a C++17 compiler, CMake 3.21+, Qt 6.4+ Widgets development files and Python 3 (used by the fake app-server fixture).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/codex-pulse --demo
```

The automated tests use temporary local session fixtures and a fake app-server. They do not require a Codex account or a network connection.

| Test | Coverage |
| --- | --- |
| `localusage` | Session tails, incomplete records, quota buckets, timestamps and expired windows |
| `usage` | Parsing percentages, window labels and state thresholds |
| `client` | JSON-RPC initialization, polling, notifications and errors |
| `icon` | Outline contrast, transparency and status-dot colors |
| `popup-placement` | Panel edges, missing tray geometry, small screens and monitor coordinates |
| `tray-interaction` | Primary click, repeat click, Escape and independent/reentrant settings |

## Generate previews

```sh
QT_QPA_PLATFORM=offscreen ./build/codex-pulse --demo --theme light --snapshot build/preview-light.png
QT_QPA_PLATFORM=offscreen ./build/codex-pulse --demo --theme dark --snapshot build/preview-dark.png
QT_QPA_PLATFORM=offscreen ./build/codex-pulse --demo --theme dark --snapshot-tab resets --snapshot build/preview-free-resets.png
```

Use labelled demo data for repository screenshots. Check both appearances and, for tray changes, both panel contrasts. Headless previews cover rendering; popup placement and tray interaction also need a desktop session.

## Build a Debian package

Install `dpkg-dev` along with the build dependencies. On KDE neon, install `liblayershellqtinterface-dev` before configuring to include native Wayland support.

```sh
cmake -S . -B build-package -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build-package -j
cpack --config build-package/CPackConfig.cmake -G DEB -B build-package/packages
```

CPack derives shared library dependencies from the build host. Build on a distro that supplies the Qt and LayerShellQt packages you want to target. GitHub Actions builds an Ubuntu 24.04 amd64 package and uploads it as an artifact.

## Project layout

| Path | Purpose |
| --- | --- |
| `src/main.cpp` | Window, tray popup, settings and application entry point |
| `src/localusage.*` | Read-only local quota snapshots |
| `src/client.*` | Optional Codex app-server transport |
| `src/usage.*` | Quota parsing and status rules |
| `src/icon.*`, `src/theme.h` | Tray artwork and palette handling |
| `src/popupplacement.*` | Tray-relative geometry and lower-right fallback |
| `assets/` | Desktop launcher and application icon |
| `tests/` | Offline tests and protocol fixture |

## Pull requests

Explain the user-visible change and how you checked it. Add focused tests for parsing, transport or state changes. Include demo screenshots for visual changes. Keep the application native and local-first, and keep unavailable or stale data explicit.

Contributions are provided under the project's [MIT license](LICENSE).

## Native Wayland checks

Install LayerShellQt 6.6+ development files to enable the native panel. On a Plasma Wayland desktop, check a real tray click: the panel should open above the desktop panel, dismiss on Escape or focus loss, and toggle on repeated primary clicks. Settings must open independently without showing a second usage window. Headless tests exercise the interaction code and placement calculations, but do not validate compositor behavior.

To also check the portable build, configure a separate directory with `-DWITH_LAYER_SHELL=OFF`. Without native integration the app uses XWayland if available, unless a Qt platform is explicitly selected.

Run `./build/window-test --native-menu` on the desktop to check the usage-panel → context-menu transition against the actual compositor. It briefly opens a demo panel and a menu, verifies menu exposure and focus, tests Escape and repeated opening, then selects Show usage and exits. The default headless interaction test also covers independent menu ownership and panel dismissal.
