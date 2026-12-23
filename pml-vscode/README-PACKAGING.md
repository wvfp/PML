# Packaging the VS Code extension

The extension ships a self-contained payload, so an installed VSIX works without
a PML source checkout:

```
pml-vscode/
├── pml-bin/
│   ├── pml.exe              # release build, Skia linked statically
│   ├── MSVCP140.dll         # MSVC runtime (x64)
│   ├── VCRUNTIME140.dll
│   ├── VCRUNTIME140_1.dll
│   └── stdlib/              # templates + assets the binary resolves beside itself
├── schemas/                 # JSON schemas wired into contributes.jsonValidation
├── out/                     # compiled extension
└── syntaxes/, media/
```

`stdlib_assets_dir()` in `src/pml/project/project.cpp` resolves in this order:

1. `PML_STDLIB_DIR` environment variable
2. `stdlib/assets` beside the executable (this is what the VSIX relies on)
3. `../stdlib/assets` and `../../stdlib/assets` (repo build layouts)
4. the build-time `PML_STDLIB_DIR` compile definition
5. `./stdlib/assets` relative to the working directory

So a packaged binary needs nothing but its own `stdlib/` folder.

## One-shot build

```powershell
pwsh -File tools/prepare-vsix.ps1              # release build + stage + tsc + vsce
pwsh -File tools/prepare-vsix.ps1 -SkipBuild   # reuse the existing release exe
pwsh -File tools/prepare-vsix.ps1 -Jobs 8
```

The script configures the `release` preset when `build/release` is missing,
builds target `pml`, copies `pml.exe` plus the three runtime DLLs (falling back
to `%SystemRoot%\System32` when they are not staged yet), refreshes
`pml-bin/stdlib` and `pml-vscode/schemas`, compiles TypeScript, runs
`vsce package`, and then verifies the resulting archive contains the binary,
templates and a schema.

## Manual equivalent

```powershell
cmake --preset release
cmake --build build/release --config Release --target pml -- /m:6
copy build\release\src\pml\cli\Release\pml.exe pml-vscode\pml-bin\pml.exe
robocopy stdlib pml-vscode\pml-bin\stdlib /E
robocopy schemas pml-vscode\schemas /E
cd pml-vscode
npx tsc -p ./tsconfig.json
npx vsce package
```

## Notes

- `pml-bin/*.dll`, `pml-bin/stdlib/` and `pml-vscode/schemas/` are generated and
  git-ignored; `pml-bin/pml.exe` is tracked so a checkout without a toolchain
  still previews files.
- The core `stdlib/*.pml` language modules are compiled into the binary
  (`src/pml/core/embedded_stdlib.h`). The staged `stdlib/` supplies the
  `*.template.json` metadata and `stdlib/assets/**` implementations used by
  `pml project build`.
- `pml.binaryPath` still overrides the bundled binary for local engine work.