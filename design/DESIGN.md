# GlassOS design system

The running code is the reference: tokens in `shell/qml/Theme.qml`, material in
`shell/shaders/glass.frag`. Change this file and the code together.

## Colours

| Token | Light | Dark | Use |
|---|---|---|---|
| text | `#16181D` | `#F5F6F8` | primary text, icons |
| textSecondary | `#16181D` 65 % | `#F5F6F8` 65 % | captions, inactive |
| glass | `#F4F7FC` 50 % | `#1A1D23` 55 % | dock, menus, panels |
| glassThin | `#F4F7FC` 35 % | `#1A1D23` 40 % | menu bar |
| glass, reduced transparency | `#F3F5F9` 97 % | `#202329` 97 % | no GPU, or switched off by the user |
| rim (edge light) | white 85 % | white 35 % | 1 px edge highlight |
| separator | black 10 % | white 12 % | lines |
| hover / pressed | black 6 % / 12 % | white 8 % / 16 % | list rows, buttons |
| danger | `#E5484D` | `#FF6369` | destructive actions |
| success | `#2E9E5B` | `#4CC38A` | done states |

Accents (the user picks one, default Blue): Blue `#2F7CF6`, Violet `#7A5CF0`, Pink `#E5559B`,
Red `#E5484D`, Orange `#F0803C`, Yellow `#E2AC1B`, Green `#2E9E5B`, Graphite `#7C8494`.

Text on an accent fill is always white. Body text needs a contrast of 4.5:1 or more.

## Glass

1. Backdrop: compositor blur plus saturation x1.6, only inside the panel outline.
2. Tint: one flat colour from the table. No gradients, no noise.
3. Edge light: 1 px rim, brightest at the top left, echoed at the bottom right (light comes from
   (-0.45, -0.9)), and a 7 px inner glow at 16 %.
4. Shadow: soft, offset down, 24 % in light and 42 % in dark.

Never put glass on glass: controls inside a panel use hover/pressed fills, not their own blur.

## Shape

Corners are squircles: superellipse with exponent 2.6, not circular arcs.

| Token | Radius | Use |
|---|---|---|
| radiusS | 10 | buttons, fields, rows, tooltips |
| radiusM | 16 | windows, cards, menus |
| radiusL | 26 | dock, Start menu, Control Center |

Nested corners: inner radius = outer radius - padding.
App icons are tiles with a corner radius of 24 % of their width.

## Type

Inter, sizes in logical px: 11 caption, 12 tooltip, 13 body and menu bar, 15 section title,
20 page title, 28 hero, 88 lock screen clock. Weights: 400 body, 500 labels, 600 titles.
Numbers that change use tabular figures (`tnum`).

## Spacing

4 px grid: 4, 8, 12, 16, 24, 32, 48. Controls are 32 high, list rows 36, menu rows 28.

## Motion

| Token | Value | Use |
|---|---|---|
| fast | 140 ms, OutCubic | hover, press, magnification |
| normal | 240 ms, OutCubic | fades, indicators, page changes |
| spring | `SpringAnimation { spring: 4.5; damping: 0.42 }` | things that move or scale |

Panels open from 96 % scale and 0 opacity, and close in 140 ms without a spring.
With animations switched off, everything is instant.

## Icons

- Symbols: 24 x 24 viewBox, 1.75 stroke, round caps and joins, `#16181D`, no fill.
- Apps: 128 x 128 viewBox, squircle tile with a two-stop gradient, a white or light glyph,
  glass rim light from the top left.
- Never use or imitate Apple or Microsoft logos, icons or product names.

## Where the tokens live

- Shell: `shell/qml/Theme.qml` (glass, dock, menu bar)
- Apps: `ui/GlassStyle/Theme.qml`, the Qt Quick Controls style that every app gets automatically
- Window title bars: `decoration/decoration.cpp`

## Extra parts of GlassStyle

- `Toast`: one per window, `toast.show(text)`. For things that went well or can be undone.
- `SwatchPopup`: a small palette, `colors`, `noneText`, signals `picked(color)` and `cleared()`.
- `Symbol`: a one-colour SVG in the text colour.
- `FileChooser`: open and save inside the window, in place of FileDialog: `saving`, `several`,
  `nameFilters`, `suggestion`, then `selectedFile(s)` in `onAccepted`. It asks before it replaces.
