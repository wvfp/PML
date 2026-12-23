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
| `exports` | no | enum[] | `["png","atlas","contact-sheet"]` | `png`, `aseprite`, `atlas`, `contact-sheet`. |
| `defaults` | no | object | see below | Defaults inherited by all assets. |
| `assets` | yes | Asset[] | — | At least one asset definition. |
| `sheets` | no | Sheet[] | `[]` | Sprite sheet / atlas groupings. |
| `extensions` | no | object | `{}` | Forward-compatible extension area. |

`defaults`: `seed` (integer >=0, default `1`), `padding` (integer 0..256,
default `0`), `size` (`[w,h]`), `pivot` (`[x,y]` normalized 0..1).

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
| `margin` | Non-transparent pixels must stay at least `margin` px inside the frame on all sides. |
| `minContrast` | Foreground vs backdrop contrast ratio (WCAG relative luminance) must be >= value for declared `minContrast`; checked against the configured preview backdrops. |
| `maxColors` | Number of distinct opaque colors in an asset frame must be <= value. |
| `lock` | Listed token groups cannot be overridden by asset/variant `styleOverrides`. |

Validation severity policy: violations that break hard constraints are
`error`; soft style deviations (for example anti-alias bleed colors) are
`warning`. Exact rule codes live in section 6.2.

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
  _preview/contact-<family>.png       # contact sheets (when preview enabled)
```

Aseprite export uses the existing `AsepriteMeta`/`write_aseprite_json` shape
(including frame tags, duration, columns/rows); the generic atlas is defined in
section 5.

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
- Animations are optional; when a sheet includes animated assets, one animation
  entry is emitted per asset/state/direction group, derived from frame
  `state`/`direction` metadata and `fps`.
- Aseprite JSON remains a separate file in Aseprite's own frame/tag format;
  generic metadata is the canonical format for cross-engine tooling.

---

## 6. CLI and MCP contracts

### 6.1 CLI

Existing modes are unchanged. New subcommand tree:

```
pml project build    [MANIFEST] [--filter GLOB] [--preview] [--json]
                               [--no-cache] [--jobs N] [--out DIR]
pml project validate [MANIFEST] [--json] [--strict]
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

### 6.2 Diagnostic codes (initial namespace)

| Prefix | Examples |
| --- | --- |
| `project.` | `project.schema.invalid`, `project.path.invalid`, `project.asset.duplicate`, `project.asset.unknown-template`, `project.template.missing` |
| `style.` | `style.extends.cycle`, `style.token.unknown`, `style.override.locked`, `style.palette.unmapped` |
| `render.` | `render.runtime`, `render.template.return`, `render.size.mismatch` |
| `asset.` | `asset.size.mismatch`, `asset.bounds.clip`, `asset.margin.violation`, `asset.alpha.empty` |
| `style.check.` | `style.check.palette`, `style.check.contrast`, `style.check.max-colors` |
| `frame.` | `frame.size.mismatch`, `frame.pivot.drift`, `frame.tag.missing`, `frame.loop.discontinuity` |
| `sheet.` | `sheet.include.empty`, `sheet.frame.size-mismatch`, `sheet.rect.overlap` |
| `meta.` | `meta.pivot.missing`, `meta.collision.invalid`, `meta.name.invalid` |
| `golden.` | `golden.diff`, `golden.missing` |

Each diagnostic has `severity` (`error`/`warning`/`info`), `code`, `rule`,
`message`, and optional `hint`, `assetId`, `file`, `line`, `column`.

### 6.3 MCP tools

Existing tools (`execute_pml`, `render_sprite`, `validate`, `list_components`,
`preview_params`, `inspect_pml`) remain unchanged. New tools:

| Tool | Input (summary) | Output (summary) |
| --- | --- | --- |
| `list_styles` | `manifest?` | `{ styles: [{name, description, extends, lockedGroups, tokenSummary}] }` |
| `describe_style` | `name`, `manifest?` | Full resolved style tokens, constraints, available token paths and palette roles/ramps |
| `list_templates` | `category?`, `manifest?` | `{ templates: [{name, category, title, version, summary}] }` |
| `describe_template` | `name`, `manifest?` | Metadata: params schema + defaults, outputs, constraints, examples, preview path |
| `describe_project` | `manifest?` | Plan before build: resolved asset/variant/frame counts, styles, sheets, warnings |
| `build_project` | `manifest?`, `filter?`, `preview?`, `validate?`, `noCache?`, `jobs?`, `details?` | Summary first (`success`, counts, errors/warnings, report path, sheet paths); detailed assets/diagnostics only when `details` is true |
| `validate_project` | `manifest?`, `filter?`, `strict?`, `details?` | Grouped diagnostics with `code`, `severity`, `assetId`, `file`, `line`, `hint`; zero-error summary when clean |
| `inspect_asset` | `assetId`, `manifest?` | Manifest entry + computed effective params/style/seed + last built metadata/diagnostics |
| `get_contact_sheet` | `manifest?`, `family?`, `sheet?`, `scale?`, `background?` | Paths to current contact sheets, optionally regenerated; or controlled image content for agent review |

- All paths accepted by MCP tools are resolved relative to the project root (or
  workspace root); tools must reject writes outside the project root / `out`.
- Summaries are token-efficient by default; detailed payloads are opt-in via
  `details: true` or specific query tools. Diagnostics always include fix hints.
- Tool parameters mirror CLI behavior; a successful `build_project` returns the
  same `pml.assets/1` semantics as `pml project build --json`.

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
