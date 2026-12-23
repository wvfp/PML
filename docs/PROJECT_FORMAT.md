# PML Project Format & Agent Interfaces

Status: **M0 contract (draft for implementation)**
Scope: project manifests, style packs, asset templates, atlas exports, build reports,
CLI and MCP contracts for agent-driven batch 2D game asset generation.

This document is normative together with the JSON Schemas in [`schemas/`](../schemas/):

| Contract | Version | JSON Schema | Example |
| --- | --- | --- | --- |
| Project manifest | `pml.project/1` | `schemas/pml.project.schema.json` | `schemas/examples/pml.project.example.json` |
| Style pack | `pml.style/1` | `schemas/pml.style.schema.json` | `schemas/examples/pml.style.example.json` |
| Template metadata | `pml.template/1` | `schemas/pml.template.schema.json` | `schemas/examples/pml.template.example.json` |
| Generic atlas | `pml.atlas/1` | `schemas/pml.atlas.schema.json` | `schemas/examples/pml.atlas.example.json` |
| Asset build report / index | `pml.assets/1` | `schemas/pml.assets.schema.json` | `schemas/examples/pml.assets.example.json` |

## 0. Design principles
<!-- M1 implementation notes (style-token engine) are documented in §2.6. -->

- **One source of truth is text**: manifests, style packs, template metadata and
  PML sources are plain text, diffable and agent-editable.
- **Unified style is enforced, not suggested**: templates consume style tokens;
  palette/style constraints are checked during build and validation.
- **Deterministic by construction**: inputs (params, style tokens, seed, source,
  tool version) fully determine outputs. No wall-clock, unordered iteration or
  uncontrolled randomness may affect rendered pixels.
- **Additive within `/1`**: authoring input schemas (`pml.project/1`,
  `pml.style/1`, `pml.template/1`) reject unknown fields to catch agent typos;
  output schemas (`pml.assets/1`, `pml.atlas/1`) are additive and consumers must
  ignore unknown fields.
- **Backwards compatible**: existing PML language semantics, `pml file.pml`,
  `--check`, `--stdin`, `--json --scene`, `-o`, `--watch`, MCP tools and
  `pml.editor/1` keep their current behavior. New project functionality is
  exposed under the `pml project ...` CLI namespace and new MCP tools.

### Non-goals

PML's project layer is for offline generation of 2D game assets. It is not a
game engine/runtime, a GUI editor, a rich-text/desktop-publishing engine, a video
editor, a general 3D/rigging/physics tool, or a general-purpose programming
platform. See `docs/REFERENCE_PACK.md` for the target asset scope.

### Path rules

- The **project root** is the directory containing the manifest.
- Every path in the manifest, style pack or template metadata is relative to the
  project root unless stated otherwise (template `implementation` is resolved
  relative to the template metadata file, then project root).
- Absolute paths, drive prefixes, backslashes, `..` segments and `:`/`*`/`?`/
  `"`/`<`/`>`/`|` characters are rejected in contract paths. Paths use `/`.
- `out` must resolve inside the project root, must not be `.` or the project
  root itself, and must not be inside any source/style/template directory.
- Outputs are first written to a staging directory and atomically published only
  after a successful build. A failed build must never corrupt the last good
  output tree.

---

## 1. Project manifest — `pml.project/1`

Default filename: `pml.project.json` in the project root. A path may be passed
explicitly to CLI/MCP tools.

### 1.1 Top-level fields

| Field | Required | Type | Default | Meaning |
| --- | --- | --- | --- | --- |
| `schema` | yes | string | — | Must be `"pml.project/1"`. |
| `name` | yes | string | — | Project identifier (`[A-Za-z0-9][A-Za-z0-9._-]*`). |
| `description` | no | string | `""` | Human/agent-facing summary. |
| `version` | no | semver | — | Project content version. |
| `style` | yes | string[] | — | Style pack paths, applied in order (later overrides earlier). At least one pack. |
| `templates` | no | string[] | `[]` | Extra template metadata files/directories. Built-in templates are always available. |
| `out` | no | string | `dist/assets` | Output directory relative to project root. |
| `exports` | no | enum[] | `["png","atlas","contact-sheet"]` | `png`, `aseprite`, `atlas`, `contact-sheet`, `godot`, `texturepacker`. |
| `defaults` | no | object | see below | Defaults inherited by all assets. |
| `assets` | yes | Asset[] | — | At least one asset definition. |
| `sheets` | no | Sheet[] | `[]` | Sprite sheet / atlas groupings. |
| `limits` | no | object | see below | Batch guard rails checked before anything renders. |
| `extensions` | no | object | `{}` | Forward-compatible extension area. |

`defaults`: `seed` (integer >=0, default `1`), `padding` (integer 0..256,
default `0`), `size` (`[w,h]`), `pivot` (`[x,y]` normalized 0..1).

`limits` (all integers >= 0; `0` disables that check):

| Field | Default | Meaning |
| --- | --- | --- |
| `maxAssets` | `4096` | Max resolved jobs (variants included) in one project. |
| `maxPixels` | `268435456` | Sum of `width*height` over resolved jobs. |
| `maxFrames` | `4096` | Sum of per-job frames (template `outputs.frames`, else 1). |

Exceeding a limit is a `project.quota.exceeded` error raised during project
loading, so validate/describe/build all fail before rendering. Unknown `limits`
fields are `project.schema.invalid`.

### 1.2 Asset entry

An asset has either `template` or `source`, never both.

| Field | Required | Type | Meaning |
| --- | --- | --- | --- |
| `id` | yes | string | Lowercase path-like identifier, e.g. `icons/potion`. Unique across the project (including variants after suffixing). |
| `family` | no | string | Preview/sheet grouping; defaults to first segment of `id`. |
| `description` | no | string | Human/agent-facing summary. |
| `template` | one of | string | Template name from template metadata, e.g. `icon.item`. |
| `source` | one of | path | Escape hatch: standalone PML file executed as a normal document. |
| `params` | no | object | Template keyword parameters; merged with variant `params`. |
| `style` | no | string | Style pack name; defaults to the last pack in `style`. |
| `styleOverrides` | no | object | Dotted token overrides, e.g. `{"shape.outlineWidth": 3}`; subject to style `constraints.lock`. |
| `size` | no | `[w,h]` | Output frame size in pixels; defaults to template `defaults.size`; required if neither exists. |
| `seed` | no | integer >=0 | Base seed; defaults to `defaults.seed`. |
| `pivot` | no | `[x,y]` | Normalized pivot (0..1); defaults to template default or `[0.5,0.5]`. |
| `tags` | no | string[] | Asset tags (merged with template/bundle tags). |
| `collision` | no | Box[] | Pixel-space collision boxes `{name?, x, y, w, h}`. |
| `metadata` | no | object | Free-form metadata copied to the asset index. |
| `output` | no | path pattern | Output pattern relative to `out` (placeholders below). |
| `variants` | no | Variant[] | Parameter/style/seed/output variants of this asset. |
| `extensions` | no | object | Forward-compatible extension area. |

**Variant** fields: `id` (required), `description`, `params`, `style`,
`styleOverrides`, `size`, `seed`, `pivot`, `tags`, `collision`, `output`,
`metadata`, `extensions`. Variant fields override the asset fields; `params`
are shallow-merged (`variant.params` over `asset.params`).

**Expansion rules**
- If `variants` is absent, the asset has one implicit variant with id `""`.
- Effective seed: `variant.seed ?? asset.seed ?? defaults.seed ?? 1`.
- Effective params: `template defaults` (metadata only for docs/introspection) are
  not merged into manifest params; runtime validation applies parameter
  defaults from `params.properties[*].default`. Merged manifest params are
  `asset.params` overridden by `variant.params`.
- Effective size: `variant.size ?? asset.size ?? template.defaults.size`.
- Effective style: `variant.style ?? asset.style ?? last manifest style`.
- Effective pivot: `variant.pivot ?? asset.pivot ?? bundle.pivot ??
  template.defaults.pivot ?? [0.5, 0.5]`.

**Default output naming** (relative to `out`, `/` separators):
- Single variant: `<id>.<ext>` (for example `icons/potion.png`).
- Named variant: `<id>__<variant>.<ext>` (for example `icons/potion__red.png`).
- Multi-frame assets: `<base>__f<NN>.<ext>` (zero-padded frame index, starting at 0).
  States/directions append `__<state>` / `__<direction>` when present.
- `output` overrides the base pattern and supports placeholders `{id}`,
  `{variant}`, `{state}`, `{direction}`, `{frame}`; an omitted extension is
  filled from the asset output format (`.png` or `.gif`). A pattern resolving to
  a directory or absolute/traversal path is an error.

### 1.3 Sheets

| Field | Required | Type | Default | Meaning |
| --- | --- | --- | --- | --- |
| `id` | yes | string | — | Sheet id; also default atlas name. |
| `include` | yes | string[] | — | Asset id glob patterns (`*`, `?`, `**`); manifest order is preserved. |
| `atlas` | no | string | `id` | Atlas file base name. |
| `meta` | no | enum[] | `["generic"]` | Emit `generic` (`pml.atlas/1`) and/or `aseprite` JSON. |
| `cols` | no | integer >=1 | auto | Packing columns hint. |
| `padding` | no | integer 0..256 | manifest `defaults.padding` | Pixel padding between frames. |
| `fps` | no | number >0 | composition/template fps or `12` | Default animation fps. |

Included assets must all be single-output images or frame sequences with uniform
frame size; mismatches are build errors. Fixed-size frames are emitted in
manifest order (asset order, then frame index).

### 1.4 Example

See `schemas/examples/pml.project.example.json`; the reference target pack
manifest lives at `examples/agent-pack/pml.project.json`.

---

## 2. Style pack — `pml.style/1`

A style pack is a named collection of art-direction tokens. Names match
`[a-z0-9][a-z0-9._-]*`. Built-in base style names reserved by PML are `cel`,
`pixel`, and `flat` (derived from the existing `StyleDescriptor` presets).

### 2.1 Inheritance and resolution

- `extends` may be a style name or an ordered list of names.
- Resolution order for a pack: built-ins/base → extended packs in listed order →
  this pack's own fields. Missing leaves inherit from the nearest defined parent.
  Cycles or unknown parents are manifest errors.
- Packs listed in the manifest `style` array are loaded in order; if two packs
  share a name, the later one wins and earlier references resolve by name at
  use time.
- Effective asset style = selected pack merged with asset/variant
  `styleOverrides` (dotted token paths). A token group listed in the base pack's
  `constraints.lock` may not be overridden by assets/variants (`style.override.locked`
  error).
- Unknown token path in `styleOverrides` or `style-token` calls is an error
  (`style.token.unknown`).

### 2.2 Token groups

Fields mirror `schemas/pml.style.schema.json`:

- `palette.outline`, `palette.roles.<name>` (hex colors),
  `palette.ramps.<name>` (ordered list of >=2 hex colors).
- `shape.outlineWidth`, `shape.cornerRadius`, `shape.pixelGrid` (int >=1),
  `shape.antiAlias`.
- `light.direction` (`[x,y]` normalized direction), `light.highlight`,
  `light.shadowTint`, `light.shadowOpacity`.
- `detail.density` (0..1), `detail.noise` (0..1), `detail.motif`,
  `detail.texture`.
- `materials.<name>.{base,highlight,shadow,roughness,metalness}`.
- `ui.{panelFill,panelStroke,text,fontScale,cornerRadius}`.
- `constraints.{paletteOnly,margin,minContrast,maxColors,lock}` — enforced by
  build/validation, not templates.

All color values are `#RGB`, `#RRGGBB` or `#RRGGBBAA`.

### 2.3 Token access from PML (M1 implementation contract)

During template and asset execution the active project style is available
through these builtins (in addition to existing `define-style`, `style-ref`,
`use-style`, `define-palette`, `palette-ref`):

| Builtin | Result |
| --- | --- |
| `(style-token "path")` | Token value by dotted path (`"shape.outlineWidth"`, `"light.direction"`, `"materials.wood.base"`, ...). |
| `(palette-role "name")` | Hex color for a semantic role. |
| `(palette-ramp "name")` | List of hex colors for a ramp (use `list-ref` for a stop). |
| `(style-name)` | Active style pack name. |
| `(asset-id)` | Current asset id (with variant suffix where applicable). |
| `(asset-seed)` | Effective integer seed. |
| `(asset-rand "salt")` | Deterministic double in `[0,1)` (see below). |
| `(asset-rand-int "salt" n)` | Deterministic integer in `[0,n)`; `n > 0`. |

Existing sprites/palette APIs remain valid; project styles are additionally
projected into the active palette/style registries so legacy components can
participate in a unified style.

### 2.4 Deterministic randomness

All per-asset randomness is stateless and keyed by a salt string so evaluation
order or macro expansion cannot change results:

```
hash64 = FNV-1a 64-bit over UTF-8 bytes of:
  "pml.rand/1\0" + assetId + "\0" + variantId + "\0" +
  styleName + "\0" + decimal(effectiveSeed) + "\0" + salt

asset-rand(salt)     = (hash64 >> 11) * (1.0 / 9007199254740992.0)   // [0,1)
asset-rand-int(salt, n) = hash64 % n                                // n > 0
```

`assetId` is the manifest asset `id`; for an implicit single variant
`variantId` is `""`; for named variants it is the variant `id`.

### 2.5 Constraints (enforced by build/validation)

| Constraint | Rule |
| --- | --- |
| `paletteOnly` | All opaque/semi-opaque pixels must belong to the effective palette set (manifest style packs' colors; if none defined, all style colors + template palette roles). Raw hex usage in template code that produces off-palette pixels is a warning/error according to severity. |
| `margin` | Non-transparent pixels must stay at least `margin` px inside the frame on the left, right and top sides. The bottom side is exempt for assets pinned to their own baseline (`pivot.y == 1`, i.e. props and characters standing on the ground line) — there the baseline *is* the frame bottom, so a bottom margin would contradict the `image.grounding` rule. |
| `minContrast` | Foreground vs backdrop contrast ratio (WCAG relative luminance) must be >= value for declared `minContrast`; checked against the configured preview backdrops. |
| `maxColors` | Number of distinct opaque colors in an asset frame must be <= value. |
| `lock` | Listed token groups cannot be overridden by asset/variant `styleOverrides`. |

Validation severity policy: violations that break hard constraints are
`error`; soft style deviations (for example anti-alias bleed colors) are
`warning`. Exact rule codes live in section 6.2.

### 2.6 M1 implementation notes (style-token engine)

The M1 engine lives in `pml_sprites` (`style_pack.h/.cpp`, `style_lint.h/.cpp`)
and is stored per runtime in `PMLContext` / `StyleRegistry`:

- **Built-in bases** `cel`, `pixel`, `flat` provide complete default token
  trees derived from the legacy `StyleDescriptor` presets (shape/light/detail/
  materials/ui/constraints). Palettes (`palette.roles`, `palette.ramps`) are
  empty in bases; `materials` ships with `wood`, `metal`, `stone`, `glass`,
  `cloth`. Built-in names are reserved and cannot be redefined by packs
  (`style.name.reserved`).
- **Leaf inheritance**: objects merge recursively; scalars/arrays are replaced
  by the child. `materials.<name>.<field>` leaves inherit individually.
  `constraints.lock` accumulates (order-preserving union) along the whole
  `extends` chain, so a child pack can add locks but not remove inherited ones.
- **Overrides**: paths in `styleOverrides` must name an existing leaf
  (`style.token.unknown`); `constraints.*` cannot be overridden; values are
  validated against the schema; locked groups fail with
  `style.override.locked`.
- **Projection**: selecting/binding a style projects the effective pack into
  the legacy `StyleRegistry` (as a `StyleDescriptor` for `use-style` /
  `style-ref`) and `PaletteManager` (active palette named after the pack with
  `outline`, roles and `<ramp>.<index>` keys for `palette-ref`).
  `define-style` still overrides a projected entry until the pack is reloaded.
- **Builtins** (registered via `register_style_tokens`): the eight contract
  builtins above, plus two M1 helper builtins for standalone documents:
  `(load-style-pack "path")` → pack name (path relative to the current source
  dir) and `(use-style-pack "name")` → activates a loaded pack.
- **Binding API** (C++): `select_style_pack(name, overrides)`,
  `begin_asset_binding(assetId, variantId, seed, styleName, overrides)`,
  `end_asset_binding()`; binding populates `PMLContext::asset_binding`
  (`style_name`, `asset_id`, `variant_id`, `seed`, `effective_pack`).
  `(asset-id)` returns `<assetId>__<variantId>` for named variants.
- **Style lint** (`style_lint.h`): `lint_image_pixels(style, rgba, w, h)`
  reports off-palette colors (`style.check.palette`, error for opaque pixels,
  warning for semi-transparent anti-alias bleed when `shape.antiAlias` is on;
  pixels with alpha < 16 are ignored) and `maxColors` overflow over distinct
  fully-opaque colors (`style.check.max-colors`). `lint_source_colors(source,
  style, filename)` scans PML text (comments ignored) for raw
  `#RGB/#RRGGBB/#RRGGBBAA` literals and reports `style.check.hardcoded-color`
  warnings with `line`/`column` and token replacement hints.

### 2.7 M2 implementation notes (project model and build pipeline v1)

The M2 pipeline lives in `src/pml/project/` (`project.h`, `project.cpp`,
`builder.cpp`; static library `pml_project`) and reuses M1 binding/lint:

- **Built-in templates** live under `stdlib/assets/` with metadata
  `<cat>.<name>.template.json` and implementations `<cat>/<name>.pml`
  (`common.pml` holds shared helpers). `PML_STDLIB_DIR` points at `stdlib`;
  `PML_STDLIB_DIR` env or manifest `templates` can add/override templates.
  Shipped v1 templates: `icon.item`, `prop.object`, `tile.terrain`, `ui.panel`,
  `ui.button`, `ui.slot`, `character.hero`, `vfx.fx` (families `icon`→`icons`,
  `prop`→`props`, `tile`→`tiles`, `ui`→`ui`, `character`→`characters`,
  `vfx`→`vfx`).
- **Template execution**: each job creates an isolated `PMLRuntime`, loads all
  manifest style packs, binds the asset with resolved width/height/seed/style,
  executes the implementation, then evaluates `(entry :k v ...)` via
  `PMLRuntime::evaluate_raw`. Templates use `(asset-width)`/`(asset-height)`,
  `style-token`, `palette-role`, `palette-ramp` and `asset-rand*`; no raw hex
  literals are allowed (linted in source assets). Implementations must not call
  `render` (`template.render-unexpected`). Return a GraphicObject, Composition,
  or bundle hash `{frames:[{image,state?,direction?,duration?,name?}], loop?,
  fps?, tags?, pivot?, collision?, background?}`.
- **Rendering & validation**: GraphicObject → backend surface at resolved size
  (background from template defaults/bundle); Composition size must match
  (`render.size.mismatch`). Pixel buffers are linted against the effective style
  pack; bounds/margin rules use non-transparent pixels (`asset.margin.violation`
  for non-tile families, bottom edge exempt when `pivot.y == 1`). Output PNGs are
  written to staging with content hashes.
- **Outputs**: single images default to `<display_id>.png`; multi-frame outputs
  default to `<display_id>__<state>__<direction>__fNN.png` (frames keep global
  indices). `output` patterns support `{id}/{variant}/{state}/{direction}/
  {frame}/{name}` and always produce `.png`; duplicate paths fail with
  `project.output.collision`. `outputs[]` has one entry per PNG with
  `role:"image"`, `width`, `height`, `frames:1`, `hash`; `frames[]` adds
  `index/name/path/rect` plus state/direction/duration.
- **Sheets & previews**: sheets glob-match asset ids, require identical frame
  sizes (`sheet.frame.size-mismatch`), pack with `SpriteSheetPacker`, and write
  `_sheets/<atlas>.png` plus `.atlas.json` (`pml.atlas/1`) and/or
  `.aseprite.json` according to `sheet.meta`; animation names are
  `<display_id>[/<state>][/<direction>]` (Aseprite tags use consecutive ranges).
  Contact sheets (`contact-sheet` export or `--preview`) are grouped by family
  into `_preview/contact-<family>.png` at scale 1/2/4 with
  checker/theme/white/black backgrounds; `preview_sheet` restricts to a sheet's
  assets or a single family. Animated families additionally get
  `_preview/strip-<family>.png` — one row per asset, every frame left to right
  with its index — so motion, loop seams and duplicate frames are reviewable
  without opening the atlas (long sequences clamp to 1x so the strip stays
  readable).
- **Cache & atomic publish**: cache keys follow §4.4 and include template
  implementation hash (or source hash), resolved params, effective style tokens
  hash, size, seed, variant and exports. Entries live in
  `<out>/.cache/ledger.json` (`pml.cache/1`); hits verify existing output hashes
  and copy outputs into staging, then report `status:"cached"`. Builds run in
  `<out>.staging` (seeded from the previous `<out>`), write `assets.json` and
  the ledger, then rename to swap; failures or `--strict` warnings discard
  staging and leave previous outputs untouched. Filtered builds only execute
  matching assets and skip sheets whose inputs are incomplete.
- **Source escape hatch**: `source` assets run via `execute_file` with
  `output_dir` set to staging; produced PNG/GIF/JPG files are collected under
  their relative paths, size-checked, pixel-linted and hashed;
  `lint_source_colors` adds hardcoded-color warnings. `sourceHash` records file
  bytes.
- **CLI/MCP**: `pml project build|preview|validate|baseline|describe|inspect|init`
  (`--json`, `--filter`, `--preview`, `--no-cache`, `--strict`, `--out`,
  `--sheet`, `--scale`, `--background`, `--jobs`, `--manifest`); exit codes
  0/1/2 (`project.manifest*`/`project.schema*`/`project.io*`/`project.path*` →
  2). MCP adds `describe_project` (`pml.describe/1`), `validate_project`
  (`pml.validate/1`, optional `strict`) and `build_project` (returns
  `pml.assets/1`; `validate:true` returns `pml.validate/1`). `init` writes
  `pml.project.json` + `styles/<pack>.style.json` and refuses to overwrite.
  M4 adds `--golden off|check|update`, `pml project baseline`, and
  `validate --rendered`.

### 2.8 M4 implementation notes (rule engine and golden baseline)

M4 turns the post-render checks into a rule engine plus a golden snapshot.

- **Rule engine** (`src/pml/project/rules.{h,cpp}`): pure functions over
  rendered RGBA8 frames (`RuleAsset` + `RuleFrame[]` in, `ProjectDiagnostic[]`
  out). `RuleSettings` can disable the image/animation/metadata groups and tune
  coverage, seam, loop, jitter and grounding thresholds. Diagnostics carry
  `code == rule`, so agents can match either field:

  | Rule | Severity | Catches |
  | --- | --- | --- |
  | `image.coverage` | warning | silhouette < 1.5% of the canvas (missed branch) or > 97% for non-tiles (no padding) |
  | `image.grounding` | warning | props/characters whose lowest pixel misses `pivot.y*height` by > 4px (floating / sunken sprites) |
  | `image.seam` | warning | tiles whose wrapped edge difference exceeds 3x the local edge gradient (+8 slack) |
  | `image.anti_alias` | warning | partially transparent pixels while the style has `shape.antiAlias: false` |
  | `animation.duration` | error | frame `duration <= 0` |
  | `animation.duplicate` | warning | consecutive frames with identical hashes (pairs aggregated) |
  | `animation.loop` | warning | `loop: true` asset whose wrap back to the first frame jumps further than the cycle itself does. Measured per run of consecutive frames sharing `state`+`direction` (one atlas holds several cycles); the wrap is compared against `3 x` the run's median step with `loop_diff_ratio` (12%) as absolute floor. Strips with no multi-frame run fall back to the strict first-vs-last comparison. |
  | `animation.jitter` | warning | bounds centre jumps > 6px between consecutive frames of one state/direction (vfx skipped) |
  | `metadata.pivot` | error | pivot outside 0..1 |
  | `metadata.collision` | error | empty or out-of-frame collision box |
  | `metadata.frame_name` | error | duplicate frame names (they become atlas keys) |
  | `metadata.frame_size` | error | frame size differs from the declared asset size |

  Rules run on freshly rendered frames only (cache hits reuse their stored
  metadata), and `ProjectBuildOptions::rules` disables the whole engine.
- **Golden baseline** (`src/pml/project/baseline.{h,cpp}`): `<out>/.baseline/
  manifest.json` (`pml.baseline/1`) records `path -> {asset, sha256, width,
  height}` for every output. `--golden update` (or `pml project baseline`)
  writes it after a successful build; `--golden check` (default, only active
  when a baseline exists) reports `golden.drift` (hash changed), `golden.new`
  (output without an entry) and `golden.stale` (entry no longer produced) as
  warnings; `--strict` escalates them. A missing baseline stays silent, so a
  fresh clone is never blocked by golden noise.
- **Rendered validation**: `pml project validate --rendered` (MCP
  `validate_project` with `render: true`) runs a full build with
  `dry_run = true` and `no_cache = true` — staging is rendered, rules and golden
  checks run on fresh pixels, then the staging tree is discarded and nothing is
  published. Builds report `report.golden` with mode, matched/changed/added/
  missing counts and never claim `published: true` in this mode.

---

### 2.9 M5 implementation notes (agent surface, quotas, batch performance)

M5 makes the project layer cheap to query and predictable to run in batches.

- **Directory tools**: `project_list_styles` / `project_describe_style` /
  `project_list_templates` / `project_describe_template` expose the resolved
  style packs and the template catalogue without rendering. Schemas are
  `pml.styles/1`, `pml.style.describe/1`, `pml.templates/1` and
  `pml.template.describe/1`; list outputs stay summary-sized (token groups,
  constraint summary, param counts) and `describe_*` carries the full tree.
  Unknown names report `project.style.unknown` / `project.template.unknown`.
- **Summary/detail layering**: MCP `build_project` and `validate_project`
  return `pml.build.summary/1` by default — `counts{assets,built,cached,failed,
  errors,warnings}`, `groups` (diagnostic count per code), one `hints` entry per
  code, `previews`, `golden`, `timing`. Pass `details: true` to get the full
  `pml.assets/1` / `pml.validate/1` payload. Static validation keeps the same
  split: compact diagnostics by default, full per-diagnostic list on request.
- **Quotas**: manifest `limits` (see §1.1) is enforced while loading the
  project, so a runaway variant expansion fails before any rendering.
- **Path safety**: output patterns are rejected at load time when they are
  absolute or climb out of the output directory (`project.path.invalid`), in
  addition to the per-frame `is_safe_output_path` check.
- **Timing**: `report.timing` carries `durationMs` plus
  `phases{jobs,sheets,previews}`; every asset entry carries `durationMs`, so an
  agent can see where a batch spends its time. A fully cached build reuses the
  existing `_preview/contact-*.png` and `strip-*.png` instead of re-rendering
  them, and reports `previews: 0` for that phase.
- **Jobs**: `--jobs N` runs the asset queue on N worker threads (default 1).
  Each worker gets its own `PMLRuntime` — hence its own `PMLContext`, arena,
  style/palette registries — and its own backend instance from
  `BackendRegistry::create()`. If that instance cannot be created the build
  falls back to serial with a `project.jobs.fallback` warning. Worker
  exceptions become per-asset `render.error` diagnostics instead of aborting
  the process. `--jobs 2..4` is the useful range: the reference pack goes from
  6.4 s to 4.6 s of `phases.jobs` at 2 threads and gains nothing beyond that
  (§PERFORMANCE.md).

---

## 3. Template contract — `pml.template/1`

Templates are the quality floor. Each template is a metadata JSON file plus a
PML module implementing `entry`. Built-in templates live under
`stdlib/assets/` (metadata next to implementation). Projects can add template
metadata via manifest `templates` (file or directory; directories are scanned
non-recursively for `*.template.json`).

### 3.1 Metadata

See `schemas/pml.template.schema.json`. Required fields: `schema`, `name`,
`version`, `title`, `category`, `implementation`, `entry`, `params`, `outputs`,
`examples`.

- `name`: namespaced lowercase (`<category>.<variant>`, e.g. `icon.item`).
- `implementation`: PML module path. Relative to the template metadata file,
  falling back to the project root.
- `entry`: exported PML procedure called with keyword arguments from resolved
  params.
- `params`: JSON-Schema subset (`type`, `enum`, `default`, `minimum`, `maximum`,
  `minItems`, `maxItems`, `description`) for agent introspection and build-time
  validation. `additionalProperties` defaults to `false`.
- `outputs.kind`: `single` | `frames` | `states`. `outputs.pivot` and
  `outputs.pixelGrid` are defaults; `outputs.channels` reserves future
  multi-channel support.
- `examples`: at least one curated example; M3 requires previews for every
  template (`preview` field points to the golden preview PNG).

### 3.2 PML module contract

- The module is imported with its declarations available; `entry` is invoked
  with the validated keyword arguments. Parameter defaults from `params` are
  applied before invocation. Unknown params error unless
  `params.additionalProperties` is true.
- During invocation: active style pack is selected, and `(asset-seed)` /
  `(asset-rand ...)` / `(asset-id)` are bound to the current asset/variant.
- Templates must be **pure functions of params + style + seed**:
  - no `(render ...)`, file writes, network, or reading non-deterministic data;
  - colors, stroke widths, lighting and material choices come from style tokens
    (raw color literals are reserved for tokens or error/escape-hatch assets);
  - randomness uses `(asset-rand ...)` / `(asset-rand-int ...)` only.
- Return contract (`entry` result):
  1. A `GraphicObject` → rendered as a single transparent-canvas frame of the
     resolved size.
  2. A `Composition` → rendered through the layer compositor; its size must
     equal the resolved size.
  3. A `HashMap` asset bundle with keys:
     - `frames` (required unless single frame): list of frame descriptors;
       each descriptor is a `GraphicObject`, a `Composition`, or a map
       `{"image": GraphicObject|Composition, "name": string?,
       "state": string?, "direction": string?, "duration": number?}`.
     - `pivot`: optional normalized `[x,y]` override.
     - `collision`: optional list of `{name?, x, y, w, h}`.
     - `tags`: optional list of strings.
     - `background`: optional hex color (default transparent).
  - A template declaring `outputs.kind = "frames"` must return 1+ frames;
    `"states"` frames should carry `state`/`direction` metadata.
- Frame rendering: each frame is rendered at the resolved `size` on a
  transparent canvas (or `background`), then exported as PNG per frame and
  optionally packed into manifest `sheets`. GIF export uses the stored frame
  sequence with template/asset fps.
- Metadata precedence (for pivot/collision/tags): manifest variant > asset >
  bundle HashMap > template defaults > built-in default (`pivot=[0.5,0.5]`,
  `tags=[]`, `collision=[]`).

### 3.3 `source` escape hatch

An asset with `source` instead of `template` executes the PML file as a normal
standalone document against the real project path (imports resolve relative to
that file), with output redirected into the staging directory. All files written
to the staging output are recorded as outputs. Manifest metadata overrides
(image size/pivot/tags/collision) are copied into the index; image dimension
validation still applies when the output is an image. Source assets are not
bound by template param validation or style token purity, but style constraints
declared by manifest/style still run as warnings where they can be evaluated.

### 3.4 Template example metadata

```json
{
  "schema": "pml.template/1",
  "name": "icon.item",
  "version": "1.0.0",
  "title": "Item Icon",
  "category": "icon",
  "implementation": "icon/item.pml",
  "entry": "render-item-icon",
  "defaults": { "size": [64, 64], "padding": 6, "pivot": [0.5, 0.5] },
  "params": {
    "type": "object",
    "required": ["kind"],
    "properties": {
      "kind": { "type": "string", "enum": ["potion", "sword", "shield", "key", "gem"] },
      "rarity": { "type": "string", "enum": ["common", "rare", "epic"], "default": "common" }
    },
    "additionalProperties": false
  },
  "outputs": { "kind": "single", "pivot": [0.5, 0.5], "pixelGrid": 1 },
  "constraints": { "paletteOnly": true, "margin": 4 },
  "examples": [
    { "title": "Common red potion", "params": { "kind": "potion", "rarity": "common" } }
  ]
}
```

---

## 4. Build pipeline, outputs and cache

### 4.1 Pipeline

1. Load and schema-check manifest, style packs, template metadata.
2. Resolve styles (inheritance, overrides, locks) and template registry.
3. Expand assets × variants × frames into deterministic jobs; validate params.
4. Execute jobs with isolated PML contexts (per-job active style/palette/output
   state), parallelizable across independent runtimes/workers; results are
   collected in manifest order.
5. Render/export to a staging directory, compute hashes, generate sheet/atlas
   files and per-family contact sheets.
6. Validate outputs, assemble the `pml.assets/1` report, then atomically publish
   outputs and `<out>/assets.json` (only when publishable; failed builds still
   return a report and diagnostics without corrupting previous outputs).
7. Cache entries are written only for fully successful jobs.

### 4.2 Output layout

```
<out>/
  assets.json                         # pml.assets/1 build report + index
  <asset id>[__<variant>].png         # single images / default pattern
  <asset id>[__<variant>]__f00.png    # frame sequences
  _sheets/<sheet id>.png
  _sheets/<sheet id>.atlas.json       # pml.atlas/1 (when meta includes generic)
  _sheets/<sheet id>.aseprite.json    # Aseprite JSON (when meta includes aseprite)
  _sheets/<sheet id>.texturepacker.json  # TexturePacker array format (exports: texturepacker)
  _sheets/<sheet id>.godot.tres       # Godot 4 SpriteFrames (exports: godot)
  _preview/contact-<family>.png       # contact sheets (when preview enabled)
```

Aseprite export uses the existing `AsepriteMeta`/`write_aseprite_json` shape
(including frame tags, duration, columns/rows, a single `layers` entry and
`rotated`/`trimmed` flags per frame); the generic atlas is defined in section 5,
the engine adapters in sections 5.1 and 5.2, and import steps for Godot, Unity
and Phaser in `docs/EXPORTS.md`.

### 4.3 Contact sheets

- One contact sheet per `family` (and per style if an asset overrides style),
  containing every asset/variant in manifest order with labels (asset id,
  variant, template, style, seed, size).
- Preview variants: default 1x/2x combined with a theme-aware backdrop;
  validation preview may also render on `checker`, dark and light backdrops to
  check contrast/readability. Contact sheets live under `_preview/` and are not
  imported as game assets.

### 4.4 Cache key

`cacheKey = lowercase hex SHA-256` of canonical JSON (UTF-8, object keys sorted
lexicographically, arrays in original order, no insignificant whitespace):

```json
{
  "schema": "pml.cache/1",
  "pmlVersion": "<runtime version>",
  "backend": "<active backend id>",
  "template": { "name": "...", "version": "...", "implementationHash": "sha256:..." },
  "params": { "...resolved params..." },
  "style": { "...effective style tokens + name..." },
  "size": [w, h],
  "seed": 1,
  "variant": "...",
  "exports": ["png", "atlas", "contact-sheet"]
}
```

Source assets use `sourceHash` instead of template metadata. On hit, the report
entry has `status: "cached"` and still lists outputs and hashes. Any change to
style tokens, params, seed, template version/implementation, size, exports or
PML version invalidates the entry. Content-addressed output hashes are
`sha256:<hex>` over file bytes.

### 4.5 Build report and diagnostics

`<out>/assets.json` conforms to `pml.assets/1`. `assets[]` contains one entry
per resolved variant (in manifest order), including failed entries with
`status: "failed"` and no or partial outputs. `diagnostics[]` carries all
errors/warnings with asset/file locations and fix hints. Contact-sheet preview
files may be present even if some assets fail (with placeholders) when
`--preview`/`contact-sheet` export is enabled.

---

## 5. Generic atlas — `pml.atlas/1`

Engine-neutral metadata emitted for sheets with `meta` including `generic`:

```json
{
  "schema": "pml.atlas/1",
  "name": "heroes",
  "image": "heroes.png",
  "width": 256,
  "height": 192,
  "style": "forest-cel",
  "sourceAssets": ["characters/hero"],
  "frames": [
    { "name": "characters/hero__f00", "asset": "characters/hero", "x": 0, "y": 0, "w": 64, "h": 96, "pivot": [0.5, 0.958], "duration": 100 }
  ],
  "animations": [
    { "name": "hero/idle/front", "frames": ["characters/hero__f00", "characters/hero__f01"], "fps": 8, "loop": true, "direction": "forward" }
  ]
}
```

- Frame names are unique within the atlas. `x/y/w/h` are sheet pixel rectangles;
  `pivot` is normalized to the frame. `image` is relative to the atlas JSON file.
- Frames carry the asset's `collision` boxes (same shape as the manifest field,
  in frame pixels) and `tags` when the manifest declares them, so engine code
  can build hitboxes without reading the manifest.
- Animations are optional; when a sheet includes animated assets, one animation
  entry is emitted per asset/state/direction group, derived from frame
  `state`/`direction` metadata and `fps`.
- Aseprite JSON remains a separate file in Aseprite's own frame/tag format;
  generic metadata is the canonical format for cross-engine tooling.

### 5.1 TexturePacker JSON (`.texturepacker.json`)

Emitted for every sheet when `exports` contains `texturepacker`. Array format
(`TexturePacker` "JSON (Array)" preset), which Phaser, PixiJS, Cocos and
TexturePacker itself all read:

```json
{
  "frames": [
    {
      "filename": "characters/hero/idle-front-0",
      "frame": { "x": 0, "y": 0, "w": 64, "h": 96 },
      "rotated": false,
      "trimmed": false,
      "spriteSourceSize": { "x": 0, "y": 0, "w": 64, "h": 96 },
      "sourceSize": { "w": 64, "h": 96 },
      "pivot": { "x": 0.5, "y": 0.958 },
      "state": "idle",
      "direction": "front",
      "tags": ["character", "animated"],
      "collision": [{ "name": "body", "x": 18, "y": 64, "w": 28, "h": 30 }]
    }
  ],
  "meta": {
    "app": "pml", "version": "1.0", "image": "hero.png", "format": "RGBA8888",
    "size": { "w": 526, "h": 488 }, "scale": "1", "columns": 8, "rows": 5,
    "animations": {
      "characters/hero/idle/front": ["characters/hero/idle-front-0", "…"]
    }
  }
}
```

- `filename` (the texture key) is `<asset id>/<frame name>`, so keys stay unique
  when several assets share one sheet.
- `meta.animations` values reuse those exact keys, so `animations` can be fed to
  a loader without post-processing.
- Nothing is trimmed or rotated: `frame` and `sourceSize` are identical.

### 5.2 Godot 4 SpriteFrames (`.godot.tres`)

Emitted for every sheet when `exports` contains `godot`:

```
[gd_resource type="SpriteFrames" load_steps=42 format=3]

[ext_resource type="Texture2D" path="res://_sheets/hero.png" id="1_atlas"]

[sub_resource type="AtlasTexture" id="AtlasTexture_0"]
atlas = ExtResource("1_atlas")
region = Rect2(0, 0, 64, 96)
…one AtlasTexture per frame…

[resource]
animations = [{
"frames": [{
"duration": 1,
"texture": SubResource("AtlasTexture_0")
}],
"loop": true,
"name": &"characters/hero/idle/front",
"speed": 8
}]
```

- Animation names are the same `<asset>/<state>/<direction>` groups as the
  generic atlas; `speed` is the sheet `fps`.
- Godot plays a frame for `duration / speed` seconds, and PML frames carry their
  own duration, so `duration` is written as `(frameMs / 1000) * speed`
  (rounded to 4 decimals, floor 0.01).
- `path="res://_sheets/hero.png"` assumes the exported folder is copied to the
  Godot project root; pass `res_prefix` to `write_godot_spriteframes()` when
  generating from C++ code directly.

### 5.3 Aseprite JSON additions

`.aseprite.json` keeps Aseprite's own shape and now also emits
`meta.layers = [{ "name": "<sheet id>", "opacity": 255 }]` plus
`rotated`/`trimmed: false` per frame, so re-importing into Aseprite or
Aseprite-compatible tooling keeps the layer name instead of inventing one.

---

## 6. CLI and MCP contracts

### 6.1 CLI

Existing modes are unchanged. New subcommand tree:

```
pml project build    [MANIFEST] [--filter GLOB] [--preview] [--json]
                               [--no-cache] [--jobs N] [--out DIR]
                               [--golden off|check|update]
pml project validate [MANIFEST] [--json] [--strict] [--rendered]
pml project baseline [MANIFEST] [--filter GLOB] [--json]
pml project preview  [MANIFEST] [--sheet ID] [--scale 1|2|4]
                               [--background checker|theme|white|black]
pml project inspect  ASSET_ID [MANIFEST] [--json]
pml project init     [DIR] [--style NAME] [--families LIST]
```

- Default `MANIFEST` is `pml.project.json` in the current directory.
- Exit codes: `0` success and no errors; `1` build/validation/runtime errors;
  `2` usage/IO/contract errors (invalid CLI args, missing manifest, unreadable
  file).
- `--json` prints the `pml.assets/1` report to stdout (for `build`) or a JSON
  envelope `{ "schema": "pml.project/1", "success": ..., "diagnostics": ...,
  ... }` for validate/inspect/preview. Source code diagnostics still use the
  existing error JSON fields (`type`, `message`, `hint`, `filename`, `line`,
  `column`, `call_stack`).
- `project build` normally also writes `<out>/assets.json`; `--json` additionally
  streams it to stdout.
- `--filter` accepts asset-id glob patterns and restricts expansion after
  validation; `--preview` generates contact sheets even if `contact-sheet` is
  not in `exports`; `--no-cache` forces `status: "built"`.
- `project preview` writes/returns preview PNG paths; without `--sheet` it
  produces previews for all families; `--scale`/`--background` control the
  contact-sheet rasterization and default to the project/preview settings.
- `project inspect` does not render; it reads the manifest and either the last
  `assets.json` or computed job metadata and prints one asset's entry.
- `project validate --rendered` renders into staging first (rules + golden), then
  throws the staging tree away; `--golden` selects off/check/update for build and
  baseline commands. `pml project baseline` is shorthand for a build with
  `--golden update`.

### 6.2 Diagnostic codes (initial namespace)

| Prefix | Examples |
| --- | --- |
| `project.` | `project.schema.invalid`, `project.manifest.missing`, `project.path.invalid`, `project.quota.exceeded`, `project.jobs.fallback`, `project.asset.duplicate`, `project.asset.unknown-template`, `project.template.missing`, `project.template.unknown`, `project.template.invalid`, `project.param.missing`, `project.param.unknown`, `project.param.invalid`, `project.source.missing`, `project.output.collision`, `project.filter.empty`, `project.io.exists` |
| `style.` | `style.extends.cycle`, `style.extends.unknown`, `style.pack.unknown`, `style.pack.missing`, `style.token.unknown`, `style.override.locked`, `style.palette.unmapped`, `style.schema.invalid`, `style.name.reserved` |
| `render.` | `render.error`, `render.runtime`, `render.template.return`, `render.template.invalid`, `render.size.mismatch` |
| `template.` | `template.render-unexpected` |
| `asset.` | `asset.size.mismatch`, `asset.bounds.clip`, `asset.margin.violation`, `asset.alpha.empty`, `asset.output.empty` |
| `style.check.` | `style.check.palette`, `style.check.contrast`, `style.check.max-colors`, `style.check.hardcoded-color` |
| `frame.` | `frame.size.mismatch`, `frame.pivot.drift`, `frame.tag.missing`, `frame.loop.discontinuity` |
| `sheet.` | `sheet.include.empty`, `sheet.frame.size-mismatch`, `sheet.load-failed`, `sheet.pack-failed`, `sheet.empty`, `project.sheet.duplicate`, `sheet.rect.overlap` |
| `meta.` | `meta.pivot.missing`, `meta.collision.invalid`, `meta.name.invalid` |
| `image.` | `image.coverage`, `image.grounding`, `image.seam`, `image.anti_alias` (M4 rules) |
| `animation.` | `animation.duration`, `animation.duplicate`, `animation.loop`, `animation.jitter` (M4 rules) |
| `metadata.` | `metadata.pivot`, `metadata.collision`, `metadata.frame_name`, `metadata.frame_size` (M4 rules) |
| `golden.` | `golden.drift`, `golden.new`, `golden.stale`, `golden.baseline.invalid` |

Each diagnostic has `severity` (`error`/`warning`/`info`), `code`, `rule`,
`message`, and optional `hint`, `assetId`, `file`, `line`, `column`.

### 6.3 MCP tools

Existing tools (`execute_pml`, `render_sprite`, `validate`, `list_components`,
`preview_params`, `inspect_pml`) remain unchanged. New tools:

| Tool | Input (summary) | Output (summary) |
| --- | --- | --- |
| `list_styles` | `manifest?` | `pml.styles/1`: `styles: [{name, description, version, base, extends, lockedGroups, tokenGroups, paletteColors, antiAlias, constraints, default}]` |
| `describe_style` | `name`, `manifest?` | `pml.style.describe/1`: full token tree, flattened `tokenPaths`, constraints, palette roles/ramps/colors, `antiAlias` |
| `list_templates` | `category?`, `manifest?` | `pml.templates/1`: `templates: [{name, category, title, version, summary, outputs, params (count), requiredParams, tags}]` |
| `describe_template` | `name`, `manifest?` | `pml.template.describe/1`: metadata, params schema + defaults, `requiredParams`, outputs, implementation paths |
| `describe_project` | `manifest?` | Plan before build: resolved asset/variant/frame counts, styles, sheets, warnings |
| `build_project` | `manifest?`, `filter?`, `preview?`, `validate?`, `noCache?`, `jobs?`, `golden?`, `details?` | `pml.build.summary/1` by default (`counts`, `groups`, `hints`, `previews`, `timing`); full `pml.assets/1` when `details: true` |
| `validate_project` | `manifest?`, `filter?`, `strict?`, `render?`, `golden?`, `details?` | Compact grouped diagnostics with `code`, `severity`, `assetId`, `file`, `line`, `hint`; `details: true` returns `pml.validate/1`; `render:true` runs a dry-run build and returns `pml.build.summary/1` (full report with `details`) |
| `inspect_asset` | `assetId`, `manifest?` | Manifest entry + computed effective params/style/seed + last built metadata/diagnostics |
| `get_contact_sheet` | `manifest?`, `family?`, `sheet?`, `scale?`, `background?` | Paths to current contact sheets, optionally regenerated; or controlled image content for agent review |

- All paths accepted by MCP tools are resolved relative to the project root (or
  workspace root); tools must reject writes outside the project root / `out`.
- Summaries are token-efficient by default; detailed payloads are opt-in via
  `details: true` or specific query tools. Diagnostics always include fix hints.
- Tool parameters mirror CLI behavior; a successful `build_project` returns the
  same `pml.assets/1` content as `pml project build --json` when `details: true`.
- **M2/M4 status**: `describe_project`, `validate_project` and `build_project`
  are implemented; `validate_project` accepts `render` + `golden` (dry-run
  build), `build_project` accepts `golden`, and `get_contact_sheet` builds
  previews and returns absolute paths plus diagnostics.
- **M5 status**: the tool list is complete (15 tools).
  `list_styles`/`describe_style`/`list_templates`/`describe_template`/
  `inspect_asset` are implemented on top of the project directory APIs, and
  `build_project`/`validate_project` default to `pml.build.summary/1` with
  `details: true` as the opt-in escape hatch. A repeated call in one session is
  stateless: each call reloads the project, rebuilds into staging and publishes
  atomically, so no state leaks between calls.

### 6.4 Editor protocol / VSCode extension (additive)

`pml.editor/1` remains the per-document scene protocol. Project extensions are
additive: a separate `project` payload/command may expose manifest summary,
style pack list, asset index and diagnostics; existing scene fields are
untouched. VSCode commands planned: Build Project, Validate Project, Open
Contact Sheet, Open Asset Preview; the existing preview WebView reuses its
zoom/pan/smooth-pixel display for contact-sheet images. None of these are part
of M0 implementation.

---

## 7. Acceptance checklist for M0

- [x] Schemas exist under `schemas/` and are syntactically valid JSON Schema
  2020-12 documents.
- [x] Example fixtures under `schemas/examples/` validate against their schemas
  and cover every required field and enum family used by the contracts.
- [x] `docs/PROJECT_FORMAT.md` defines manifest, style, template, atlas, report,
  CLI and MCP contracts plus non-goals.
- [x] `docs/REFERENCE_PACK.md` defines the reference asset pack scope, target
  asset list, three vertical slice targets and the quality rubric.
- [x] `examples/agent-pack/` contains the target manifest and style packs used as
  the M1+ reference project (templates and generated outputs land in later
  milestones).
- [x] Existing PML/CLI/MCP/tests remain untouched by M0 (no runtime behavior
  changes yet).
