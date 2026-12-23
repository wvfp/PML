# PML Preview

VS Code extension for [PML](https://github.com/wvfp/PML) (Picture Markup Language) — a C++23 S-expression DSL for code-to-image generation.

## Features

- Side-by-side preview for `.pml` files
- Live render on keystroke or manual render on save
- Unsaved buffers execute against their real path (relative imports and outputs work)
- Full-range diagnostics routed to the main file and imported files
- Click rendered nodes or outline items to reveal their source range (including imported files)
- Editor cursor/selection highlights the matching scene node in the preview
- Scene/Composition outline and inspector for shape, fill, stroke, transform, and params
- Zoom and pan controls (fit to window, actual size, Ctrl+wheel at cursor, drag to pan, double-click to fit)
- Smooth or pixelated interpolation toggle in the preview toolbar (persisted)
- Render history snapshot navigation
- Configurable `pml.exe` binary path
- Syntax highlighting
- Code completion

## Requirements

- **Windows** (the bundled `pml.exe` is Windows-only)
- Visual Studio Code 1.85+
- Skia backend for rendering (included in bundled binary)

## Extension Settings

| Setting | Description |
|---------|-------------|
| `pml.preview.autoRender` | `"live"` (render on keystroke) or `"manual"` (render only on save) |
| `pml.preview.imageRendering` | `"smooth"` (default) or `"pixelated"` for zoomed-in pixel art |
| `pml.preview.background` | Backdrop behind transparent pixels: `"checker"` (default), `"theme"`, `"white"`, or `"black"` |
| `pml.binaryPath` | Custom `pml.exe` path. Leave empty to use the bundled binary. |

## Usage

1. Open a `.pml` file
2. Press `Ctrl+Shift+P` → `PML: Open PML Preview to the Side`
3. Edit the file — the preview updates automatically (in live mode)
