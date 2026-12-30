# StarFall Settings — Complete Developer & AI Agent Guide

This document is the authoritative technical specification for **StarFall Settings** (formerly *Caelestia Control*) so future AI prompts and human contributors can safely extend, refactor, or build new features on top of it without introducing regressions.

---

## 1. Architecture Overview

StarFall Settings is a single-binary **C++17 / Qt6 Widgets** application (~3,500 LOC) with a strict separation between **UI** (`MainWindow` + `Widgets.h`) and **System I/O / IPC** (`starfall-core` / `ConfigBackend`):

```text
src/main.cpp                  QApplication setup, desktop ID, launches MainWindow
src/Widgets.h                 Header-only custom glass widgets (no backend deps)
src/ConfigBackend.h           Plain data structs + ConfigBackend interface
src/ConfigBackend.cpp         Single-pass INI parser, SVG+gzip generator, D-Bus & Plasma JS bridge
src/MainWindow.h              MainWindow declarations, cached state, pointers to live controls
src/MainWindow.cpp            Translucent KWin-blurred window, StarFall QSS theme, 8 tab builders
tests/test_config_backend.cpp Qt6::Test unit tests for core invariants and parsers
```

### Build Configuration ([CMakeLists.txt](CMakeLists.txt))
- **Standard:** C++17, `CMAKE_AUTOMOC ON`
- **Targets:** `starfall-core` (static lib), `starfall-settings` (executable), `test_config_backend` (CTest)
- **Linked libraries:** `Qt6::Widgets`, `Qt6::DBus`, `KF6::WindowSystem`, `ZLIB::ZLIB` (plus `Qt6::Test` for tests)
- **Compiler/linker flags:** `-Os -Wall -Wextra -ffunction-sections -fdata-sections` and `-Wl,--gc-sections -s` (Release stripped binary)
- **Installed binary path:** `~/.local/bin/starfall-settings`
- **Build, test & install command (required after every C++ edit):**
  ```bash
  cmake --build build -j"$(nproc)" && ctest --test-dir build --output-on-failure && cmake --install build --prefix ~/.local
  ```
- **Quality gate:** Must compile with **0 warnings** under `-Wall -Wextra` and pass all CTest cases.

---

## 2. Core Data Models (`src/ConfigBackend.h`)

1. **`SystemSettings`**: Complete snapshot of every persisted desktop setting across KWin (`kwinrc`, `kdeglobals`), Panel/Blur (`starfall-settings.ini`, `LiquidGlass-Mist` SVGs), Konsole (`FlatMist.colorscheme`), Dolphin Kvantum (`FlatMist.kvconfig`), Krohnkite tiling, animations, and `gamemode.ini`.
2. **`ThemePack`**: Deserialized from `~/.local/share/starfall-themes/<id>/theme.json` (with fallback scan of legacy `~/.local/share/caelestia-themes/`). Contains metadata (`id`, `name`, `description`, `author`, `folderPath`, `previewPath`, `wallpaperPath`), palette, panel settings, border settings, app transparency settings, and optional Krohnkite gap overrides (`hasGaps`).
3. **`LiveHardwareState`**: Real-time D-Bus readout of GameMode (`gameModeClients`, `gameModeManual`) and Delux M900 mouse (`m900Connected`, `m900Wired`, `m900Sleeping`, `m900Charging`, `m900Percent`).
4. **`TrayItemEntry` & `TrayState`**: Live state of the bottom-right panel (`compactIcons`, `iconSpacing`, `showGameModeWidget`, `showM900Widget`, `showDesktopWidget`, `appItems`, `systemItems`). Each item's `mode` is one of `"shown"`, `"auto"`, `"hidden"`, or `"disabled"` (system items only).

---

## 3. UI Architecture (`src/MainWindow.*` & `src/Widgets.h`)

### Window & Visual Style
- **True Wayland translucency + blur:** `Qt::WA_TranslucentBackground`, `setAutoFillBackground(false)`, custom `paintEvent` filling `m_surface` (default `#0f121b`) at alpha `186/255` with a subtle celestial nebula radial glow, and `KWindowEffects::enableBlurBehind(windowHandle(), true)` inside `showEvent`.
- **Dynamic styling (`applyStarFallStyle()`):** Generates QSS using `m_accent` (read from `kdeglobals` `AccentColor` / `Colors:Selection`, fallback `#8fa8ff`, lightened if `lightness() < 95`) and `m_surface`. When a theme pack is applied, `m_accent` and `m_surface` update and `applyStarFallStyle()` + `rebuildSettingPages()` refresh the entire window live.
- **Debounced live apply:** `scheduleLiveApply(fn)` coalesces slider drags using a `120ms` single-shot `m_debounceTimer` so dragging sliders never floods KWin or disk I/O.
- **Toast feedback:** `showToast(text)` shows luminous starlight-cyan confirmation text at the bottom of the sidebar for `2600ms`.

### Custom Widgets (`src/Widgets.h`)
- `FlatToggle`: Animated `44×24` pill toggle (`QPropertyAnimation` on `knobPos`, `setAccentColor()`, `setCheckedInstant()` for silent programmatic sync).
- `SectionCard`: Translucent bordered card (`QFrame#SectionCard`, `radius: 10px`) with optional title/subtitle and `body()` `QVBoxLayout`.
- `SliderRow`: Label (`195px` min) + `QSlider` + `ValueBadge` (`64px`), supports `scale` & `decimals` and `setValueSilent()`.
- `ToggleRow`: Title + description + `FlatToggle`, exposes `toggle()` and `setCheckedSilent()`.
- `ThemeCard` / `ThemePreviewCanvas` / `ColorDotsWidget`: Clickable visual card with aspect-fill cropped preview image, `ACTIVE`/`APPLY` pill badge, and color swatch dots.

### Sidebar & Stacked Page Index Map (CRITICAL — Keep Synchronized!)
Pages live in `m_stack` (`QStackedWidget`). Page `0` (`Themes`) is built once in `buildUi()`; pages `1..7` are rebuilt on theme switch in `rebuildSettingPages()`:

| Index | Sidebar Label | Builder Method | Special Lifecycle Hooks |
| :---: | --- | --- | --- |
| `0` | `Themes` | `buildThemesPage()` | Kept alive across `rebuildSettingPages()` |
| `1` | `Borders && Corners` | `buildBordersPage()` | Sets `m_colorBtn` |
| `2` | `Panel && Blur` | `buildPanelPage()` | Regenerates `.svgz` frames + hot-swap |
| `3` | `Bottom-Right Icons` | `buildTrayPage()` | Calls `populateTrayLists()` on `idClicked(3)` |
| `4` | `Terminal && Dolphin` | `buildTransparencyPage()` | Launches test Konsole/Dolphin with `QT_STYLE_OVERRIDE=kvantum` |
| `5` | `Tiling && Animations` | `buildTilingPage()` | Krohnkite + KWin scripts/effects |
| `6` | `GameMode && Mouse` | `buildGameModePage()` | Calls `refreshHardwareCard()` on `idClicked(6)` and every `2000ms` via `m_hwRefreshTimer` when `currentIndex() == 6` |
| `7` | `Shortcuts` | `buildShortcutsPage()` | Static reference + launches `kcmshell6 kcm_keys` |

> **Pitfall:** Always escape `&` as `&&` in `QPushButton` sidebar labels (`"Borders && Corners"`), otherwise Qt parses `&` as a keyboard mnemonic and strips it.

---

## 4. External Files, D-Bus Interfaces & Companion Ecosystem

### Files Read / Written by `ConfigBackend`
| File Path | Purpose |
| --- | --- |
| `~/.config/starfall-settings.ini` | Persists `[Theme] ActiveId` and `[Panel]` surface/opacity/radius/border/sheen values (falls back to reading `~/.config/caelestia-control.ini` if absent). |
| `~/.config/kwinrc` | `[Round-Corners]`, `[Effect-blur]`, `[Plugins]`, `[TabBox]`, `[Script-krohnkite-caelestia-v3]`, `[Effect-kwin4_effect_hyprtile]`, `[Effect-kwin4_effect_caelestia_popin]`. |
| `~/.config/kdeglobals` | `[General] accentColorFromWallpaper`, `AccentColor`, `AnimationDurationFactor`. |
| `~/.local/share/plasma/desktoptheme/LiquidGlass-Mist/` & `LiquidGlass-Mist-B/` | Dual-slot Plasma desktop themes containing gzip-compressed `widgets/panel-background.svgz`, `dialogs/background.svgz`, `widgets/tooltip.svgz`, `widgets/tasks.svgz`, and `colors`. |
| `~/.local/share/konsole/FlatMist.colorscheme` | Konsole opacity (`Opacity=`), blur (`Blur=true`), and `[Background] Color=r,g,b`. |
| `~/.config/Kvantum/FlatMist/FlatMist.kvconfig` | Dolphin Kvantum opacity (`reduce_window_opacity`), menu opacity, `transparent_dolphin_view`, `blurring`, and palette hex colors. |
| `~/.config/gamemode.ini` | `[general] desiredgov`, `renice`, `inhibit_screensaver`, `softrealtime`. |
| `~/.local/share/starfall-themes/<id>/theme.json` | Theme pack definitions + `preview.png` + optional `wallpaper.*` (legacy `~/.local/share/caelestia-themes/` also scanned). |
| `~/.local/share/liquid-glass-backup/restore.sh` | User backup restore script (**never modify or delete**). |

### D-Bus Services Used
- **`org.kde.KWin`** (`/KWin` `reconfigure`, `/Effects` `reconfigureEffect` / `loadEffect` / `unloadEffect`)
- **`org.kde.plasmashell`** (`/PlasmaShell` `org.kde.PlasmaShell.evaluateScript`) — live reads/writes of panels, system tray config, right-side widgets, and wallpapers with **zero `plasmashell` restarts**.
- **`org.kde.StatusNotifierWatcher`** (`/StatusNotifierWatcher` `RegisteredStatusNotifierItems`) + per-item `org.kde.StatusNotifierItem` (`Id`, `Title`, `IconName`) — enumerates live background tray apps.
- **`com.feralinteractive.GameMode`** (`/com/feralinteractive/GameMode` `ClientCount`) — live active game/hold count.
- **`org.freedesktop.systemd1`** (`/org/freedesktop/systemd1` `StartUnit` / `StopUnit` / `RestartUnit` + `/unit/gamemode_2dmanual_2eservice` `ActiveState`) — toggles `gamemode-manual.service`, restarts `gamemoded.service` and `m900-battery.service`.
- **`org.caelestia.M900Battery`** (`/org/caelestia/M900Battery` `Percent`, `Connected`, `Wired`, `Sleeping`, `Charging`) — live Delux M900 mouse telemetry (preserved for compatibility with existing companion daemons).

---

## 5. Critical Invariants & Known Gotchas

Follow these rules strictly when modifying or extending StarFall Settings:

1. **NEVER restart `plasma-plasmashell.service` to apply theme or tray changes.**
   - `plasma-plasmashell.service` has `StartLimitBurst=3` per `1min`. Rapid restarts trip systemd `start-limit-hit` and leave the user with no panels or wallpaper.
   - Panel themes hot-swap instantaneously by writing `.svgz` files to the inactive slot (`LiquidGlass-Mist` ↔ `LiquidGlass-Mist-B`) and running `plasma-apply-desktoptheme <otherSlot>`.
   - System tray, panel widget, and wallpaper changes use `org.kde.PlasmaShell.evaluateScript` live.

2. **Always pass JS Arrays (not comma strings) to `widget.writeConfig()` for Plasma `QStringList` keys.**
   - Keys like `hiddenItems`, `shownItems`, and `extraItems` on `org.kde.plasma.systemtray` are `QStringList`s.
   - Passing `arr.join(",")` turns the whole list into a single broken element in memory and un-hides all tray items. Always pass the JS `Array` directly (`ws[j].writeConfig('hiddenItems', hid); ws[j].reloadConfig();`).

3. **Keep SVG corner geometry stroke-free (`buildFlatFrameSvg`).**
   - `QSvgRenderer::boundsOnElement()` expands by `±stroke-width/2` if `<path>` elements use `stroke="..."`, producing a visible 1px half-alpha seam along Plasma panel corners.
   - All corners and borders in `buildFlatFrameSvg()` MUST use **zero-stroke filled annular arc paths** (enforced by `test_config_backend`).

4. **Null out widget pointers in `rebuildSettingPages()`.**
   - Whenever you store a `MainWindow` member pointer to a widget created inside any page `1..7` (such as `m_colorBtn`, `m_trayAppsLay`, `m_gmMasterToggle`), you **must** reset it to `nullptr` inside `rebuildSettingPages()` before `deleteLater()` destroys old pages—otherwise timers or signals will dereference a dangling pointer after switching themes.

5. **Escape every dynamic string interpolated into Plasma `evaluateScript` JS.**
   - Always sanitize IDs/paths through `ConfigBackend::escapeJsLiteral()` before injecting into JS literals.

6. **Respect `shownItems` vs auto-hide daemon.**
   - `m900-battery-daemon` auto-hides newly registered third-party `StatusNotifierItem`s **unless** their ID is in `shownItems` (or matches `fcitx`/`ibus`). When a user selects `Always Show` in the **Bottom-Right Icons** tab, `setTrayItemMode()` writes the ID to `shownItems` and removes it from `hiddenItems`, ensuring the daemon respects the user's choice.

---

## 6. Verification Checklist (Run After Every Change)

1. **Zero-warning build & unit tests:**
   ```bash
   cmake --build build -j"$(nproc)" && ctest --test-dir build --output-on-failure
   ```
2. **Verify no dangling pointers on theme switch:** Open the app → switch to your new tab → switch back to **Themes** → apply a theme → return to your new tab and confirm all sliders/toggles reflect the new state cleanly without crashing.
3. **Check logs:** Confirm no Qt/QDBus/Plasma errors in `journalctl --user -u plasma-plasmashell` or `plasma-kwin_wayland` after exercising live controls.
