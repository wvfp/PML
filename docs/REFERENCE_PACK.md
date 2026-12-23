# Reference Asset Pack & Quality Rubric

Status: **M0 target definition** (contracts in `docs/PROJECT_FORMAT.md` and
`schemas/`). The reference project lives in `examples/agent-pack/`; its
templates and generated outputs are implemented in M1–M3.

This pack is the project's visual contract: every template, style token and
validator rule must prove itself against it before being treated as stable.

## 1. Goals

- Cover the asset families an agent will actually be asked to batch-produce for
  2D games: icons, props, tiles, UI, characters and VFX.
- Demonstrate 3 intentional styles driven by style packs rather than ad-hoc
  per-asset colors.
- Exceed 30 distinct asset outputs, including variants, animated frames, a
  sprite sheet + Aseprite metadata, and a contact sheet for every family.
- Provide deterministic, reproducible golden outputs for regression testing and
  qualitative review.

## 2. Styles in the pack

| Style pack | Extends built-in | Direction | Planned palette/constraints |
| --- | --- | --- | --- |
| `forest-cel` | `cel` | Warm forest adventure: dark blue-green outline, soft cel shading, top-left light, organic leaf motifs | Palette-locked, outline 2px, margin 4px, min contrast 3.0; `palette` and `light` groups locked |
| `dungeon-pixel` | `pixel` | Crisp 16-color dungeon crawler pixel art: hard edges, no anti-alias, 1px outline, tight detail | Pixel grid 1, anti-alias off, max 16 colors, margin 2px; `palette`, `shape`, `light` locked |
| `clean-flat` | `flat` | Clean flat-shaded UI kit: readable panels, clear states, restrained strokes and rounded corners | Palette-locked, margin 4px, min contrast 4.5, corner radius 4px; `palette` and `ui` locked |

All palette values, roles and ramps are defined in the pack files under
`examples/agent-pack/styles/`. Built-in base names map to the existing
`cel`/`pixel`/`flat` style presets and are finalized in M1.

## 3. Target asset list

Template names in parentheses are built-in templates to be delivered in M3.

### 3.1 Icons — family `icons` (12 outputs, `forest-cel`)

| Asset id | Template | Size | Variants / params | Outputs |
| --- | --- | --- | --- | --- |
| `icons/potion` | `icon.item` (`kind=potion`) | 64×64 | red/fire, blue/ice, green/nature | 3 |
| `icons/sword` | `icon.item` (`kind=sword`) | 64×64 | steel, ember | 2 |
| `icons/shield` | `icon.item` (`kind=shield`) | 64×64 | oak, iron | 2 |
| `icons/key` | `icon.item` (`kind=key`) | 64×64 | — | 1 |
| `icons/gem` | `icon.item` (`kind=gem`) | 64×64 | ruby, sapphire, emerald | 3 |
| `icons/scroll` | `icon.item` (`kind=scroll`) | 64×64 | — | 1 |

Requirements: readable silhouette at 32px, centered with >=6px visual padding,
rim highlight consistent with `light.direction`, palette-only colors.

### 3.2 Props — family `props` (7 outputs, `forest-cel`)

| Asset id | Template | Size | Variants / params | Outputs |
| --- | --- | --- | --- | --- |
| `props/barrel` | `prop.object` (`kind=barrel`) | 64×80 | — | 1 |
| `props/crate` | `prop.object` (`kind=crate`) | 64×64 | — | 1 |
| `props/chest` | `prop.object` (`kind=chest`) | 64×64 | common, rare | 2 |
| `props/torch` | `prop.object` (`kind=torch`) | 48×80 | — | 1 |
| `props/bush` | `prop.object` (`kind=bush`) | 64×64 | — | 1 |
| `props/rock` | `prop.object` (`kind=rock`) | 64×64 | — | 1 |

Requirements: bottom-anchored composition (pivot around feet/base `[0.5, 1.0]`),
consistent outline/lighting with icons, readable material differentiation
(wood vs metal vs stone).

### 3.3 Tiles — family `tiles` (10 outputs, mixed styles)

| Asset id | Template | Size | Style | Variants / params | Outputs |
| --- | --- | --- | --- | --- | --- |
| `tiles/grass` | `tile.terrain` (`kind=grass`) | 64×64 | `forest-cel` | lush, sparse, flowers, rocky | 4 |
| `tiles/stone` | `tile.terrain` (`kind=stone`) | 64×64 | `dungeon-pixel` | floor, cracked, mossy, cobble | 4 |
| `tiles/path` | `tile.terrain` (`kind=path`) | 64×64 | `forest-cel` | dirt, cobble | 2 |

Requirements: opaque full-frame tiles, 3×3 tiled preview without visible seams,
consistent lighting direction, no border/margin clipping (tiles are exempt from
`margin` but must have no transparent pixels for terrain types), palette
coherence across variants.

### 3.4 UI — family `ui` (7 outputs, `clean-flat`)

| Asset id | Template | Size | Variants / params | Outputs |
| --- | --- | --- | --- | --- |
| `ui/panel` | `ui.panel` | 96×64 (small), 160×96 (large) | small, large | 2 |
| `ui/button` | `ui.button` | 96×32 | normal, hover, pressed | 3 |
| `ui/slot` | `ui.slot` | 48×48 | empty, filled | 2 |

Requirements: text-safe padding (room for a label of 12px font), clear state
differences (hover/pressed), high contrast, consistent corner radius and stroke
from `ui.*` tokens.

### 3.5 Character — family `characters` (1 asset, animated sprite sheet, `forest-cel`)

| Asset id | Template | Size | Pivot | Params | Outputs |
| --- | --- | --- | --- | --- | --- |
| `characters/hero` | `character.hero` | 64×96 | `[0.5, 0.958]` | 4 directions (`front/back/left/right`), idle 4 frames, walk 6 frames, fps 8; collision box `{x:18,y:64,w:28,h:30}` | 1 asset / 40 frames |

Requirements: consistent proportions and silhouette across all directions and
both animations; feet pivot stays fixed (zero drift); idle and walk loops
connect cleanly; sheet `hero` exported with generic atlas + Aseprite JSON;
outline/shading follows `forest-cel` tokens; every frame readable at 1x.

### 3.6 VFX — family `vfx` (4 assets / 18 frames)

| Asset id | Template | Size | Style | Params | Frames |
| --- | --- | --- | --- | --- | --- |
| `vfx/slash` | `vfx.fx` (`kind=slash`) | 96×96 | `forest-cel` | 5 frames, loop false | 5 |
| `vfx/hit` | `vfx.fx` (`kind=hit`) | 64×64 | `dungeon-pixel` | 4 frames, loop false | 4 |
| `vfx/heal` | `vfx.fx` (`kind=heal`) | 64×64 | `forest-cel` | 5 frames, loop true | 5 |
| `vfx/pickup` | `vfx.fx` (`kind=pickup`) | 48×48 | `clean-flat` | 4 frames, loop false | 4 |

Requirements: frame-to-frame registration stable (pivot drift 0), clear timing
arc, palette-limited, alpha edges clean on checker/dark/light backdrops.

**Pack totals:** 6 asset families, 23 asset definitions, 41 outputs, 3 styles,
1 animated character sheet (40 frames) plus 18 VFX frames. Counts include
variant outputs; frames are listed separately.

## 4. Three vertical slice targets (must be reviewed first)

These are the first hand-tuned targets for M1–M3; nothing else is promoted to
the stable template library before these pass.

### 4.1 `icons/potion` (icon)

- Outputs: `icons/potion__red.png`, `icons/potion__blue.png`,
  `icons/potion__green.png` at 64×64, style `forest-cel`.
- Composition: glass bottle silhouette centered, visible liquid level and cork,
  consistent 2px outline, top-left highlight, right/bottom shadow tint from
  tokens, small sparkle detail derived from `(asset-rand ...)`.
- Acceptance: recognizable as a potion at 32px; palette-only pass; >=4px
  margin; contrast >=3.0 on checker, dark and light backdrops; the three
  palette variants differ only in palette semantics (same silhouette/detail
  density).

### 4.2 `tiles/grass` (tile)

- Outputs: `tiles/grass__lush.png`, `tiles/grass__sparse.png`,
  `tiles/grass__flowers.png`, `tiles/grass__rocky.png` at 64×64, style
  `forest-cel`.
- Composition: opaque grass terrain tile with seamless left/right and top/bottom
  edges; variation via deterministic motif placement; no outlines on the outer
  boundary that would create grid seams.
- Acceptance: 3×3 tiling preview has no visible seams or repeated obvious
  artifacts; palette-only pass; same average value/density across variants so
  mixed maps look cohesive; dark/light backdrop irrelevant (opaque), checker
  shows zero transparency.

### 4.3 `characters/hero` (character, animated)

- Outputs: `characters/hero` frames (4 directions × 4 idle + 6 walk) at 64×96,
  style `forest-cel`, plus `_sheets/hero.png`, `hero.atlas.json`,
  `hero.aseprite.json`; pivot `[0.5, 0.958]`; collision box
  `{x:18,y:64,w:28,h:30}`.
- Composition: front/back/left/right views of the same character design
  (silhouette, colors, proportions, equipment consistent); idle breathing/pose
  motion; walk cycle with alternating legs/arms and stable feet anchor.
- Acceptance: pivot drift = 0 across all frames; no frame clips or crosses the
  collision box unexpectedly; sheet/atlas rectangles and tags complete; loops
  have no obvious pop; contact sheet and 1x/2x/4x animation strips pass visual
  review; style token change (for example `shape.outlineWidth`) visibly
  restyles the whole set consistently.

## 5. Quality rubric

Every template/asset in the reference pack is reviewed against all categories.
Categories A/D are hard gates; B/C/E are scored 0–3 per item with a minimum
average of 2.5 and no item at 0.

### A. Style compliance (hard gate, pass/fail)

- 100% of non-transparent colors are in the effective palette
  (`paletteOnly`), no off-palette anti-alias fringe.
- Locked token groups are not overridden; raw color literals are not baked into
  template implementations (escape-hatch assets excepted and flagged).
- Outline width, corner radius, pixel grid and anti-alias behavior match the
  effective style pack.
- Light direction, highlight and shadow tint are consistent across the family.

### B. Readability (0–3, min average 2.5, no 0)

- Silhouette is recognizable at the asset's game size (1x) on dark, light and
  checker backdrops.
- Foreground/background contrast meets `constraints.minContrast`.
- Content respects margin/safe area and never clips unintentionally.
- Detail density stays readable at small sizes (icons/props/tiles/VFX).

### C. Polish and completeness (0–3, min average 2.5, no 0)

- No placeholder/flat single-shape output; intentional shading, highlight and
  material/detail treatment.
- Shape language and proportions feel deliberate and consistent within family.
- Animation timing/arc is readable; effects feel complete, not abrupt.
- UI states (hover/pressed/empty/filled) are clearly distinguishable.

### D. Technical correctness (hard gate, pass/fail)

- Output matrix matches manifest: dimensions, frame count, variant names, style,
  seed and formats.
- Transparent background for sprites/icons/props/VFX; opaque full-frame tiles;
  correct alpha and bounds.
- Pivot, collision boxes, tags, frame metadata and sheet/atlas entries complete
  and in range.
- Build is deterministic (same inputs → identical output hashes) and
  reproducible from a clean checkout.
- Naming and manifest/schema validation pass with zero errors.

### E. Batch coherence (0–3, min average 2.5, no 0)

- Contact sheet for each family reads as one art set: no outlier palette,
  outline, scale or detail density.
- Variants/animations stay recognizably in-family.
- Changing a style token updates all affected assets coherently (verified by
  the token propagation check).

## 6. Acceptance views

Reviewers and agents evaluate assets through these generated views (M3/M4):

1. **Family contact sheet**: all assets/variants in manifest order with labels
   (`id`, variant, template, style, seed, size), 1x and 2x, theme backdrop.
2. **Backdrop matrix**: selected slice at 1x/2x/4x on checker, dark and light
   backgrounds for contrast and anti-alias fringe checks.
3. **Tiled preview**: 3×3 repeated preview for `tiles/*`.
4. **Animation strips**: per direction/state frame strips at 1x/2x/4x with fps
   labels and loop marker.
5. **Sheet + metadata check**: packed sheet PNG plus generic and Aseprite JSON
   rendered/debugged with pivot and collision overlays.
6. **Golden diff**: pixel/hash comparison against the committed reference
   baseline, with explicit tolerance policy per platform.

Contact sheets are written to `<out>/_preview/contact-<family>.png` by
`pml project build --preview` / `pml project preview`.

## 7. Review workflow and sign-off

1. Build the reference pack with `pml project build --preview`.
2. Run `pml project validate` — zero errors and no unexplained warnings.
3. Review all acceptance views above; record the review in the merge/release
   notes:
   - reference pack commit + PML version + backend;
   - style packs and template versions;
   - per-category rubric results (pass/score);
   - accepted deviations (if any) with owner and follow-up.
4. Once signed off, commit golden outputs/previews (or their hashes, per the
   platform policy) and update golden baselines only together with a documented
   review.
5. Any template that fails the rubric is not added to the stable built-in
   template library.

M0 completion note: this document fixes the target pack and review criteria;
the actual golden renders and visual sign-off happen in M3.

## 8. M3 review record — template v0.2.0 visual pass

- Reference pack: `examples/agent-pack` (41 outputs across 6 families, 3 styles).
- Templates: `icon.item`, `prop.object`, `tile.terrain`, `ui.panel`, `ui.button`,
  `ui.slot`, `character.hero`, `vfx.fx` — all at version `0.2.0`.
- Backend: Skia (Debug), build command
  `pml project build --preview --scale 4 --background white`.
- Result: `success=true`, 41/41 assets built, 0 lint errors, 86 aggregated
  anti-alias-blend warnings (`style.check.palette` downgraded for curve edges).

| Family | A style | B readability | C polish | D technical | E coherence |
| --- | --- | --- | --- | --- | --- |
| icons (12) | pass | 3 | 3 | pass | 3 |
| props (7) | pass | 3 | 2 | pass | 3 |
| tiles (10) | pass | 2 | 2 | pass (3×3 seam check) | 3 |
| ui (7) | pass | 3 | 2 | pass | 3 |
| characters (40 frames) | pass | 2 | 2 | pass | 2 |
| vfx (18 frames) | pass | 2 | 2 | pass | 2 |

Notes and accepted deviations:

- **Anti-aliasing:** curve-heavy templates produce palette-blend pixels on
  edges. `style_lint` classifies palette blends as warnings and excludes them
  from `maxColors`; `shape.antiAlias` now actually drives the Skia backend, so
  `dungeon-pixel` renders hard-edged.
- **Tiles:** reviewed as a 3×3 repetition (`contact-tiles.png`) — no visible
  seams; `stone`/`path` are the plainest assets in the pack and are the first
  candidates for a later detail pass.
- **Character:** 40-frame sheet; idle bob and 4-phase walk read at 1x, hands and
  boots are the weakest shapes at 1x. Sheet + atlas/Aseprite validated.
- **VFX:** contact sheets show the middle frame of each sequence; per-kind
  silhouettes are distinct (crescent slash, star impact, rising motes, shockwave).
- Still open for M4: backdrop matrix, per-direction animation strips, golden
  baselines and automated diffing.

Acceptance views implemented in M3: family contact sheet (labels + card +
3×3 tiled preview for `tiles`, middle frame for animated outputs). The
remaining views in §6 are M4 work.

## 9. M4 review record — rule engine first pass and golden baseline

M4 closes the loop with an automated rule engine, a golden baseline and the
missing acceptance views.

### 9.1 Views now generated

| View (§6) | Status | Output |
| --- | --- | --- |
| 1. Family contact sheet | done (M3) | `_preview/contact-<family>.png`, scale 1/2/4, checker/theme/white/black |
| 2. Backdrop matrix | covered by `--background checker|theme|white|black` + `--scale` | same contact sheet regenerated per backdrop |
| 3. Tiled preview | done (M3) | tiles cells drawn 3×3 |
| 4. Animation strips | **done (M4)** | `_preview/strip-<family>.png` — every frame in order with its index, one row per asset, `N frames · loop/one-shot` label; sequences over 16 frames clamp to 1x |
| 5. Sheet + metadata check | done (M2) | `_sheets/*.atlas.json`, `*.aseprite.json` |
| 6. Golden diff | **done (M4)** | `<out>/.baseline/manifest.json`, `--golden check` |

Golden workflow:

```bash
pml project build --manifest examples/agent-pack/pml.project.json --preview
pml project baseline --manifest examples/agent-pack/pml.project.json   # accept current renders
pml project validate --manifest examples/agent-pack/pml.project.json --rendered  # rules + golden, no publish
```

### 9.2 First rule pass — real findings (all cleared in M7)

`pml project build --no-cache` on the pack (rules on, golden off for the first
run) reported, besides the 86 aggregated AA warnings:

| Rule | Assets | Reading | Resolution (M7) |
| --- | --- | --- | --- |
| `image.grounding` | `props/barrel` (9px), `crate` (8), `chest__common`/`chest__rare` (8), `torch` (9), `bush` (11), `rock` (15) | Props were centred inside their design box, so the bottom edge sat 8–15px above `pivot.y*height`. On a grid they floated. | `prop/object.pml` now fits each artwork by its *art box* (`fit-scale` / `place-box`) and anchors the lowest design pixel 1px above the canvas bottom; all six props land within 1px of `pivot.y*height`. The cast shadow moved to output pixels so it lines up with whatever the art box scaled to. |
| `animation.duplicate` | `characters/hero` 8 pairs (5=6, 8=9, 15=16, 18=19, 25=26, 28=29, 35=36, 38=39) | Every walk pose was driven by `sin(phase)`, which is mirror-symmetric about 90°/270° — frames at 60° and 120° (and 240°/300°) came out pixel identical. | `leg` takes a lift offset; the swinging leg lifts by `4 * max(0, ±cos phase)`, which has opposite signs across that mirror. All 8 pairs are distinct now. |
| `animation.loop` | `characters/hero` (70% of pixels differed last→first), `vfx/heal` (41%) | Two different causes: the rule compared the last frame of one direction against the first frame of the next (meaningless across directions), and `heal` ramped its mote phase `0.3 → 1.0` so the wrap was a real jump. | The rule now measures the seam per run of frames sharing `state`+`direction` and only flags a wrap that is bigger than `3 x` the run's median step. `heal` uses a cyclic phase (`fi / frames`), so wrapping advances the motes by exactly one frame step as the template's `loop: true` promises. |
| `image.seam` | none after the local-gradient baseline | `tiles/*` edges differ no more than the neighbouring interior columns, so the 3×3 tiling holds. | unchanged |
| `image.anti_alias` | none | `dungeon-pixel` renders hard edges as intended. | unchanged |

Clearing grounding surfaced one more constraint conflict, which the build
flagged as an error rather than a warning: `asset.margin.violation` for every
prop. A sprite pinned to `pivot.y = 1` cannot keep a bottom style margin — the
baseline *is* the frame bottom — so the margin check now exempts the bottom edge
only for `pivot.y == 1` (left/right/top stay enforced).

Current state: `pml project build --no-cache` is green with `golden matched=94
changed=0 missing=0` and the only diagnostics left are the 86 `style.check.palette`
warnings (allowed AA blends on `forest-cel`/`clean-flat`). `--strict` is the gate
from here on.

### 9.3 Golden baseline state

`examples/agent-pack/dist/assets/.baseline/manifest.json` currently holds 94
entries (41 assets, 53 animation frames). Re-running
`pml project validate --rendered` right after the baseline build reports
`matched=94 changed=0 added=0 missing=0`. Any intentional template/style change
must be followed by `pml project baseline`; otherwise the next build reports
`golden.drift` for the affected outputs.
