# StarFall Settings

A lightweight, native **C++17 / Qt6 + KDE Frameworks 6** desktop customization center for **KDE Plasma 6 (Wayland)**. Built with a translucent, KWin-blurred celestial glass aesthetic, it delivers instant live sliders, toggles, visual theme switching, and bottom-right system tray management in a single compact stripped binary (`~29 MB` RSS when open, `0 KB` when closed).

> **Building on top of this project with AI agents or contributors?** See [AGENTS.md](AGENTS.md) for the complete architecture reference, exact D-Bus/config contracts, invariants, and step-by-step extension recipes.

---

## Features (8 Tabs)

| Tab | What It Controls | Live Apply Mechanism |
| --- | --- | --- |
| **Themes** | 2-column clickable visual theme grid (`~/.local/share/starfall-themes/`, with automatic fallback for legacy `~/.local/share/caelestia-themes/`), **Save Current as Theme**, **Refresh**, **Themes Folder**, and **Copy Agent Prompt**. | Dual-slot Plasma theme hot-swap (`LiquidGlass-Mist` ↔ `LiquidGlass-Mist-B`) + KWin/Kvantum/Konsole updates with zero `plasmashell` restarts. |
| **Borders & Corners** | Active window border thickness, opacity, wallpaper-adaptive vs custom color, outer/second rim, glow shadow, and corner radius (`kwin4_effect_shapecorners`). | Writes `kwinrc` (`[Round-Corners]`) & `kdeglobals` + `org.kde.kwin.Effects.reconfigureEffect`. |
| **Panel & Blur** | Panel/popup opacity, corner radius, hairline border & optional rim sheen, KWin blur strength & noise, and one-click backup restore. | Generates zero-seam `.svgz` Plasma frames via `zlib` + hot-swaps theme + KWin blur reconfigure. |
| **Bottom-Right Icons** | Compact 16px tray toggle, icon spacing, right-side widget toggles (GameMode pill, M900 Battery pill, Show Desktop button), background app visibility (`Always Show` / `Auto` / `Hidden in ^` + **Hide All**), and all 17 Plasma system tray modules. | Live `org.kde.PlasmaShell.evaluateScript` across all monitors + `org.kde.StatusNotifierWatcher` D-Bus inspection. |
| **Terminal & Dolphin** | Konsole background opacity/blur/color (`FlatMist.colorscheme`) and Dolphin Kvantum window/menu translucency & blur (`FlatMist.kvconfig`), plus test launchers. | Writes Konsole scheme & Kvantum config files directly. |
| **Tiling & Animations** | Krohnkite gaps (inner/outer/bottom), drag preview, borderless tiles, focus-follow-mouse, `follow-moved-window`, `meta-xz-drag-resize`, Alt+Tab across all workspaces & monitors, global animation speed, HyprTile & Popin durations. | Writes `kwinrc` & `kdeglobals` + KWin `reconfigure` & effect reloads. |
| **GameMode & Mouse** | Live GameMode client count, manual GameMode ON/Off switch (`gamemode-manual.service`), `gamemode.ini` tuning (governor, renice, screensaver inhibit, soft realtime), and live Delux M900 wireless/charging battery readout (`org.caelestia.M900Battery`). | Direct systemd user D-Bus + Feral GameMode D-Bus + M900 D-Bus. |
| **Shortcuts** | Quick reference for persistent (`Meta+1..5`) & dynamic (`Meta+6..0`) workspaces, window movement (`Meta+Shift+1..0`), `Meta+X`/`Meta+Z` drag/resize, and launcher to KDE Shortcuts KCM. | Launches `kcmshell6 kcm_keys`. |

---

## Requirements

### Build Dependencies (Arch / CachyOS)
```bash
sudo pacman -S --needed cmake ninja base-devel qt6-base kwindowsystem zlib kconfig
```

### Runtime Environment
- **KDE Plasma 6 (Wayland)** with `kwin_wayland`, `plasmashell`, `kwriteconfig6`, and `plasma-apply-desktoptheme`.
- **Optional companion components** (gracefully skipped if not installed):
  - `kde-rounded-corners` (`kwin4_effect_shapecorners`) for rounded corners and active window borders
  - `kvantum` for translucent Dolphin windows
  - `gamemode` + `lib32-gamemode` + `gamemode-manual.service` for the GameMode tab
  - `m900-battery.service` (`org.caelestia.M900Battery`) for Delux M900 battery telemetry
  - Custom KWin scripts (`krohnkite-caelestia-v3`, `follow-moved-window`, `meta-xz-drag-resize-v3`, `dynamic-workspaces-v1`, `pull-window-v7`) & effects (`kwin4_effect_hyprtile`, `kwin4_effect_caelestia_popin`)
  - Custom Plasma widgets (`org.caelestia.workspaces`, `org.caelestia.icontasks`, `org.caelestia.gamemode`, `org.caelestia.m900battery`, `org.caelestia.showdesktop`)

---

## Build, Test & Install

```bash
cmake -B build -S . -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

Run the unit test suite:

```bash
ctest --test-dir build --output-on-failure
```

Install binary, icon, desktop launcher, and theme authoring guide for the current user:

```bash
cmake --install build --prefix ~/.local
update-desktop-database ~/.local/share/applications 2>/dev/null || true
```

Make sure `~/.local/bin` is in your `$PATH`, then run:

```bash
starfall-settings
```

---

## Theme Packs (`~/.local/share/starfall-themes/`)

Each theme lives in its own subfolder containing `theme.json`, a `preview.png` (`640×360` recommended), and an optional `wallpaper.*` image. Clicking any card in the **Themes** tab applies the full palette, panel SVG frame, borders, blur, Konsole scheme, Kvantum theme, and wallpaper instantly.

- A starter theme pack (`themes/starfall-midnight/`) and schema guide (`themes/THEME_AUTHORING_GUIDE.md`) are included in this repository.
- Existing `~/.local/share/caelestia-themes/` packs and `~/.config/caelestia-control.ini` settings are automatically detected as a fallback.

---

## Project Layout

```text
starfall-settings/
├── CMakeLists.txt                      # C++17 / Qt6::Widgets, Qt6::DBus, KF6::WindowSystem, ZLIB + CTest
├── LICENSE                             # MIT License
├── README.md                           # Project overview & build/install guide
├── AGENTS.md                           # Complete architecture & contributor/AI-agent instruction manual
├── .github/workflows/ci.yml            # Arch Linux CI build & unit tests
├── assets/
│   ├── starfall-settings.desktop       # XDG application menu entry
│   └── starfall-settings.svg           # StarFall Settings vector icon
├── themes/
│   ├── THEME_AUTHORING_GUIDE.md        # Theme pack JSON schema & authoring guide
│   └── starfall-midnight/theme.json    # Starter StarFall Midnight theme pack
├── src/
│   ├── main.cpp                        # QApplication entrypoint
│   ├── ConfigBackend.h                 # Data structs (SystemSettings, ThemePack, TrayState, etc.) & backend API
│   ├── ConfigBackend.cpp               # Single-pass INI parser, zlib .svgz generator, D-Bus & Plasma scripting
│   ├── Widgets.h                       # Reusable custom widgets (FlatToggle, SectionCard, SliderRow, ToggleRow, ThemeCard)
│   ├── MainWindow.h                    # Main window state, sidebar nav, stacked pages, live timers
│   └── MainWindow.cpp                  # Translucent blurred UI, StarFall QSS, and all 8 tab builders
└── tests/
    └── test_config_backend.cpp         # Qt6::Test unit tests (JS escaping, INI parsing, theme JSON, SVG invariants)
```

---

## License

Licensed under the [MIT License](LICENSE).
