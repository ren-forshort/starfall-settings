# StarFall Settings — Theme Authoring Guide

Each theme lives in its own folder under `~/.local/share/starfall-themes/<theme-id>/` (legacy `~/.local/share/caelestia-themes/` is also scanned automatically).

## Folder Structure

```text
~/.local/share/starfall-themes/<theme-id>/
├── theme.json        # Required: palette, panel, border, app transparency, optional gaps
├── preview.png       # Recommended: 640x360 desktop preview card image
└── wallpaper.png     # Optional: wallpaper image applied when selecting the theme
```

## `theme.json` Schema

```json
{
  "id": "starfall-midnight",
  "name": "StarFall Midnight",
  "description": "Deep cosmic indigo glass with luminous starlight borders.",
  "author": "StarFall",
  "preview": "preview.png",
  "wallpaper": "",
  "palette": {
    "surface": "#0f121b",
    "surface_alt": "#161b29",
    "text": "#eef2fa",
    "accent": "#8fa8ff",
    "adapt_accent_from_wallpaper": false
  },
  "panel": {
    "opacity": 48,
    "radius": 8,
    "border_color": "#c6d8ff",
    "border_opacity": 12,
    "sheen_opacity": 4,
    "popup_opacity": 72,
    "popup_radius": 10,
    "blur_strength": 6,
    "blur_noise": 0
  },
  "borders": {
    "enabled": true,
    "window_radius": 10,
    "thickness": 1.75,
    "alpha": 225,
    "color_mode": "accent",
    "custom_color": "#8fa8ff",
    "rim_thickness": 0.75,
    "rim_alpha": 60,
    "glow_size": 22,
    "glow_alpha": 60
  },
  "apps": {
    "konsole_opacity": 52,
    "konsole_blur": true,
    "konsole_bg": "#0f121b",
    "dolphin_transparency": 64,
    "dolphin_menu_transparency": 22,
    "dolphin_transparent_view": true,
    "kvantum_blur": true,
    "dolphin_bg": "#0f121b",
    "dolphin_accent": "#8fa8ff"
  },
  "gaps": {
    "between": 10,
    "outer": 10,
    "bottom": 20
  }
}
```

## Notes
- `border.color_mode` supports `"wallpaper"`, `"accent"`, or `"custom"`.
- The `"gaps"` block is optional; omit it if the theme should leave the user's current tiling gaps untouched.
- After adding or editing a folder, click **Refresh** in the **Themes** tab of StarFall Settings.
