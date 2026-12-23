## PML VSCode Extension Packaging

### Overview
This repository contains the VSCode extension for PML (Picture Markup Language) that provides live preview functionality for `.pml` files.

### Key Features
- Side-by-side preview for `.pml` files
- Live render on keystroke or manual render on save
- Zoom and pan controls
- Render history snapshot navigation
- Configurable `pml.exe` binary path
- Syntax highlighting
- Code completion
- **Asset project view**: `pml.project.json` assets grouped by family, with per-asset build status
- **Project commands**: Build Project, Validate Project, Open Build Output Folder

### Installation
1. Open VSCode
2. Go to Extensions (Ctrl+Shift+X)
3. Search for "PML Preview"
4. Install the extension

### Usage
1. Open a `.pml` file
2. Press `Ctrl+Shift+P` → `PML: Open PML Preview to the Side`
3. Edit the file — the preview updates automatically (in live mode)

### Requirements
- **Windows** (the bundled `pml.exe` is Windows-only)
- Visual Studio Code 1.85+
- Skia backend for rendering (included in bundled binary)

### Technical Details
**PML Version**: 0.3.0 (includes full UTF-8 support)
**Extension Version**: 0.2.3 (this packaging)
**PML Binary Size**: 13.01 MB (vs 4.91 MB pre-packaging)

The extension bundles the latest `pml.exe` which includes Unicode support fixes from:
- Commit 3909e8b: "fix(unicode): add full UTF-8 support (skia text + lexer + string builtins)"
- Commit 1a25ec4: "docs(examples): add Unicode rendering examples and refresh text preview"

### Configuration
Extension Settings:
| Setting | Description |
|---------|-------------|
| `pml.preview.autoRender` | `"live"` (render on each keystroke) or `"manual"` (render only on save) |
| `pml.preview.imageRendering` | `"smooth"` (default) or `"pixelated"` interpolation when zoomed in |
| `pml.preview.background` | Backdrop behind transparent pixels: `"checker"`, `"theme"`, `"white"`, `"black"` |
| `pml.binaryPath` | Custom `pml.exe` path. Leave empty to use the bundled binary. Reload window after changing. |
| `pml.project.manifest` | Manifest used by Build/Validate Project. Empty = auto-detect `pml.project.json` in the workspace root. |

### Asset project view
1. Open a folder that contains `pml.project.json`.
2. The PML activity-bar view lists every asset grouped by `family`, with the
   template name and the status of the last run (`built` / `cached` / `failed`).
3. Header buttons run **Build Project** (`pml project build`), **Validate
   Project** (`pml project validate --rendered` is available from the CLI), open
   the output folder, and refresh the tree.
4. Diagnostics from the run land in the Problems panel; click an asset to jump
   to its `source` file when it declares one.

### Building
```bash
# Configure (uses Visual Studio 18 2026 generator)
cmake --preset debug

# Build
cmake --build --preset debug

# Run all tests
ctest --preset debug

# Run specific test binary directly (fastest for iteration)
./build/debug/tests/Debug/pml-tests.exe
```

### Packaging (Development)
```bash
# Copy the latest pml.exe to pml-bin directory
cp "build/debug/src/pml/cli/Debug/pml.exe" "pml-vscode/pml-bin/pml.exe"

# Update extension version
npm version patch  # Or manually edit package.json

# Compile TypeScript
cd pml-vscode
npm run compile

# Create extension package
vsce package
```

### GitHub Release
1. Tag the release with the version number
2. Upload the generated `*.vsix` file to the release
3. Update the release notes with changes made

### License
MIT © wvfp