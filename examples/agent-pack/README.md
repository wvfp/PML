# Agent Reference Pack (M0 target)

Reference project for validating **unified style, polished defaults, batch
generation, exports and quality gates**.

Status: **M0 contract/target**. The manifest and style packs are complete and
schema-valid, but the referenced built-in templates (`icon.item`,
`prop.object`, `tile.terrain`, `ui.*`, `character.hero`, `vfx.fx`) and generated
outputs are delivered in M1–M3. Do not expect `pml project build` to work until
then.

## Contents

- `pml.project.json` — target manifest: 23 asset definitions across 6 families,
  41 variant outputs, 1 animated character sheet (40 frames) plus 18 VFX frames.
- `styles/forest-cel.style.json` — cel-shaded forest adventure style.
- `styles/dungeon-pixel.style.json` — 16-color pixel art dungeon style.
- `styles/clean-flat.style.json` — clean flat UI style.

## Contract and rubric

- Format specification: [`docs/PROJECT_FORMAT.md`](../../docs/PROJECT_FORMAT.md)
- Target list, three vertical slice targets and quality rubric:
  [`docs/REFERENCE_PACK.md`](../../docs/REFERENCE_PACK.md)
- JSON Schemas: [`schemas/`](../../schemas/)

## Planned outputs (M3+)

```
dist/assets/
  assets.json
  icons/*.png
  props/*.png
  tiles/*.png
  ui/*.png
  characters/hero__f00.png ...
  vfx/*.png
  _sheets/hero.png
  _sheets/hero.atlas.json
  _sheets/hero.aseprite.json
  _preview/contact-<family>.png
```

The three vertical slice targets reviewed first are `icons/potion`,
`tiles/grass`, and `characters/hero`.
