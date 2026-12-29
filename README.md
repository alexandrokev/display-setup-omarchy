# Display Setup

Visual display configuration tool for **Omarchy** and **Hyprland**. Arrange monitors by dragging, tune resolution, refresh rate, clean scaling, rotation, mirroring, VRR, bit depth, brightness, and layout profiles — then preview safely with a 15-second auto-revert countdown before atomically updating `~/.config/hypr/monitors.lua`.

## Features

- **Drag-and-drop arrangement** with magnetic edge/center snapping, alignment guide lines, origin marker, and offline saved displays.
- **Per-monitor controls**: enable/disable, resolution & refresh rate (Hz) from `hyprctl monitors all -j`, custom mode input, Hyprland clean-scale presets + automatic `GDK_SCALE` updates, orientation (`0°`, `90°`, `180°`, `270°`, flipped), mirror target, VRR, bit depth, and live Lua rule preview.
- **Safe apply**: live preview via `hyprctl eval` with a 15-second revert countdown, atomic `monitors.lua` updates preserving comments and `extraFields`, rolling backups with one-click restore, and `hyprctl reload` + `configerrors` checks.
- **Display Identify**: flash output names across all connected screens (`Space`).
- **Layout Profiles**: save, load, rename, and delete named setups in `~/.config/display-setup/profiles.json` (`P`).
- **Async Brightness**: adjusts internal backlights and DDC/CI external displays via `omarchy-brightness-display`.
- **Headless CLI**: inspect, validate, and apply profiles from scripts or agents with `--json`.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Identify displays |
| `Ctrl + Enter` / `Ctrl + S` | Apply & preview changes |
| `Enter` | Keep previewed changes |
| `Esc` | Revert preview or close overlay |
| `Arrow keys` | Nudge selected display 1 px |
| `Shift + Arrows` | Nudge selected display 10 px |
| `Ctrl + Z` / `Ctrl + Shift + Z` | Undo / Redo |
| `P` | Open layout profiles |
| `Ctrl + R` | Refresh from Hyprland |
| `?` | Toggle shortcuts overlay |
| `Q` | Quit (prompts if unsaved changes) |

## CLI

```sh
display-setup open
display-setup list --json
display-setup check --json
display-setup profiles --json
display-setup save-profile "Desk 3-Monitor" --json
display-setup apply-profile "Desk 3-Monitor" --dry-run --json
display-setup apply-profile "Desk 3-Monitor" --json
display-setup delete-profile "Desk 3-Monitor" --json
display-setup skill install
```

## Build, Test, Install

```sh
./bin/build
./bin/test
./bin/install
```

## License

MIT — Theme and Translator follow Omarchy app templates (Omacut / Monologue).
