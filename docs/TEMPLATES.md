# PML Built-in Template Library v1

This document is the contract for the templates shipped in `stdlib/assets/`.
It is written so an agent (or a human) can pick a template, feed it `params`,
and know exactly what comes back — without reading the PML sources first.

Status: **v0.2.0** (M3). Every template in this file builds clean against the
three reference styles (`forest-cel`, `dungeon-pixel`, `clean-flat`).

---

## 1. How templates are found

- Descriptor: `stdlib/assets/<name>.template.json` (`schema: pml.template/1`).
- Implementation: the `implementation` field, resolved relative to
  `stdlib/assets/` (for example `icon/item.pml`).
- Entry point: the `entry` field (always `entry`), called as
  `(entry &key param...)` with the asset's resolved params.
- Template root resolution order: `PML_STDLIB_DIR` env → `stdlib/assets` beside
  the executable (what a packaged binary relies on) → `../stdlib/assets` and
  `../../stdlib/assets` (repo build layouts) → the build-time `PML_STDLIB_DIR`
  compile definition → `<cwd>/stdlib/assets`. A missing root produces the
  warning `project.template.builtin-missing`.
- Manifest `templates` entries can add or override descriptors; a manifest
  template wins over a built-in with the same `name`.

Descriptor fields that matter at build time:

| Field | Meaning |
| --- | --- |
| `params` | JSON Schema for the `params` object; `defaults` fill the gaps |
| `defaults.size` / `defaults.pivot` / `defaults.seed` | used when the asset omits them |
| `outputs.kind` | `single` (one PNG) or `frames` / `states` (frame bundle) |
| `constraints` | paletteOnly / margin / minContrast / maxColors expectations |

## 2. Builtins available inside a template

| Builtin | Returns |
| --- | --- |
| `(asset-width)` / `(asset-height)` | resolved output size in px (int) |
| `(asset-id)` | asset id, e.g. `icons/potion__red` |
| `(asset-seed)` | resolved seed |
| `(asset-rand "salt")` | deterministic double in `[0,1)` |
| `(asset-rand-int "salt" n)` | deterministic int in `[0,n)` |
| `(style-token "ui.panelFill")` | resolved token value (string/number/bool) |
| `(palette-role "primary")` | role colour from the active style |
| `(palette-ramp "leaf")` | list of ramp stops, dark → light |
| `(style-name)` | active style name |

Randomness is seeded per asset **and per salt**: the same salt always yields the
same value, and different salts are independent. Use one salt per property
(`"tile-x-3"`, `"tile-y-3"`) so tweaking one property does not reshuffle others.

## 3. Shared helpers (`stdlib/assets/common.pml`)

Import with `(import "../common.pml" as c)` and call as `c/rr`, `c/ramp`, …

| Helper | Notes |
| --- | --- |
| `(c/ii v)` | round to int — use for every drawn coordinate |
| `(c/r x y w h col)` | flat rect, min 1px |
| `(c/rr x y w h rad col)` | rounded rect; `(c/rr x y w h col)` also works (rad 0) |
| `(c/clamp v lo hi)` | clamp |
| `(c/margin-px)` | `constraints.margin` as int |
| `(c/outline-px)` | `shape.outlineWidth`, at least 1 |
| `(c/ui-radius limit)` | `ui.cornerRadius` (fallback `shape.cornerRadius`), clamped |
| `(c/ramp "primary" 1)` | ramp stop with clamping |
| `(c/nothing)` | drawable no-op; use instead of `(group)` |

## 4. The templates

### 4.1 `icon.item` — item icons

- Implementation `icon/item.pml`; output `single`; default size 64×64.
- Params: `kind` (`potion` `sword` `shield` `key` `gem` `scroll`, required),
  `palette` (`auto` `fire` `ice` `nature`), `rarity` (`common` `rare` `epic`),
  `material` (`auto` `wood` `metal` `stone` `glass`).
- Design space: 64×64, scaled by `s = min(w/64, h/64)` and centered with
  `(with-transform (compose (translate ox oy) (scale s)))`; stroke widths are
  pre-divided by `s` so a 128px icon keeps a 2px rim.
- Colour: `material` picks a material ramp (wood/metal/stone/glass); `palette`
  overrides accent ramps (fire/ice/nature); `rarity=rare` adds a gem or wax seal.
- Notes: shapes are SVG `:d` paths; highlights use ramp stop 3, shadows stop 0.

### 4.2 `prop.object` — environment props

- Implementation `prop/object.pml`; output `single`; default size 64×64, pivot
  bottom-center.
- Params: `kind` (`barrel` `crate` `chest` `torch` `bush` `rock`, required),
  `rarity` (`common` `rare`).
- Per-kind design boxes: barrel 64×80, torch 48×80, others 64×64; each kind
  declares its artwork box (design-space extents including the outline) and is
  fitted with `fit-scale`/`place-box`, which scales the box into the content
  rect, centres it horizontally and anchors its lowest design pixel 1px above the
  frame bottom — props stand on `pivot.y = 1`, so the art must reach the ground
  line rather than float inside a margin (`image.grounding`).
- A contact shadow ellipse is drawn first, in output pixels at the frame bottom
  so it stays under the prop whatever the artwork box scaled to; `rarity=rare`
  adds a nameplate, gem, berries or moss depending on kind.

### 4.3 `tile.terrain` — seamless terrain

- Implementation `tile/terrain.pml`; output `single`; default 64×64, pivot centre.
- Params: `kind` (`grass` `stone` `path`, required), `seamless` (bool),
  `density` (`lush` `sparse`), `accent` (bool).
- Seams: every motif is drawn nine times at `±W` / `±H` offsets (`tiled`), so a
  shape crossing an edge continues on the opposite side. Review tiles as a 3×3
  patch — the contact sheet does this automatically for `tiles`.
- Ramps are looked up **inside** each `draw-*` function, not at the top level:
  `dungeon-pixel` only ships `stone`/`dirt`/`moss`/`fire`, so a top-level
  `palette-ramp "leaf"` would fail on stone tiles.

### 4.4 `ui.panel` — framed panel

- Implementation `ui/panel.pml`; output `single`; default 96×64.
- Params: `textSafe` (bool, default true) — draws placeholder text rows and a
  footer bar; `false` draws an empty inset well instead.
- Geometry is relative to the asset size: header band ≈26% of height, side
  padding 4–9px, 1–4 text rows depending on height.
- Borders are **filled rings** (`stroke` ring + inner fill), never centred
  strokes: a centred 1px stroke bleeds 0.5px past the box and trips
  `asset.margin.violation`.

### 4.5 `ui.button` — three-state button

- Implementation `ui/button.pml`; output `single`; default 96×32.
- Params: `label` (bool), `state` (`normal` `hover` `pressed`).
- States share one silhouette: hover brightens the body and adds an inner
  highlight, pressed shifts the body down 1px, drops the shadow and darkens.
- `label=false` draws a chevron glyph instead of text bars.

### 4.6 `ui.slot` — inventory slot

- Implementation `ui/slot.pml`; output `single`; default 48×48.
- Params: `size` (`small` `medium` `large`), `state` (`empty` `filled`).
- Bevelled frame + recessed well; `empty` shows a plus glyph, `filled` shows a
  lit gem plus a stack-count bead in the lower-right corner.

### 4.7 `character.hero` — animated hero

- Implementation `character/hero.pml`; output `states`; default 64×96, pivot
  `[0.5, 0.958]`.
- Params: `directions` (array of `front` `back` `left` `right`), `idleFrames`
  (1–12), `walkFrames` (1–16), `fps`.
- Frame order: for each direction, all idle frames then all walk frames.
  Frame metadata: `name` (`<state>-<dir>-<i>`), `state`, `direction`,
  `duration` (ms).
- Drawn in a 64×96 design space and scaled by `(scale sx sy)` on the whole
  frame; limbs are rotated about their joints, so the silhouette survives any
  frame count. Walk poses combine `sin(phase)` swing with a `cos(phase)`-signed
  foot lift (`4 * max(0, ±cos phase)`): a pure sine cycle is mirror-symmetric
  about 90°/270°, which renders two frames of every walk pixel identical
  (`animation.duplicate`).
- Direction handling: `front` shows the face, `back` covers it with hair,
  `left`/`right` switch to a profile with a nose wedge and a single eye.

### 4.8 `vfx.fx` — effect sequences

- Implementation `vfx/fx.pml`; output `frames`; default 64×64.
- Params: `kind` (`slash` `hit` `heal` `pickup`, required), `frames` (1–16),
  `loop` (bool).
- `slash`: sampled crescent arcs (three nested strokes) plus a leading spark.
- `hit`: 5-point star burst with debris diamonds.
- `heal`: ground aura rings with rising cross motes on a sine path.
- `pickup`: expanding ring with a shrinking core and four sparks.
- Timing: `prog(fi)` maps frames to `0.3 … 1.0`, so frame 0 is already visible —
  an effect sheet must not start from an empty frame. `heal` is the one looping
  kind (`loop: true`), so it drives its motes from the cyclic phase `fi / frames`
  instead of `prog`: the wrap back to frame 0 advances them by exactly one frame
  step, which is what `animation.loop` asks for. Contact sheets render the middle
  frame for animated outputs.

## 5. Rules that bite (learned the hard way)

1. **`with-transform` replaces an object's transform**, it does not compose with
   an existing one. Setting a parent transform on a part that already carries a
   joint transform teleports it to the origin. Bake the joint offset into one
   matrix instead.
2. **`compose` takes exactly two arguments.** Chain with nesting:
   `(compose a (compose b c))`.
3. **`apply` with several lists splices only the last one.** Use `(append a b)`
   for two lists, and `(apply append list-of-lists)` for flattening.
4. **`(group)` with no arguments is an arity error**, and an `if` without an
   `else` branch returns nil, which then fails `group`/`add`. Use `(c/nothing)`.
5. **Stroke width scales with the transform.** Draw in a design space and divide
   the intended pixel width by the scale factor.
6. **Margins are hard errors.** Content must stay inside `[margin, size-margin)`;
   a 1px stroke on the boundary tile at `x = margin` can still trip the check,
   so inset the outermost ring by 1px. Grounded assets (`pivot.y = 1`) are the
   exception at the bottom edge only — their baseline is the frame bottom.
7. **Palette lint is strict.** Only palette colours plus palette blends are
   allowed; anti-aliased curve edges are reported as aggregated warnings, not
   errors. `shape.antiAlias=false` styles render hard edges (honoured by the
   Skia backend).
8. **Ramp availability differs per style.** `dungeon-pixel` has no `leaf`, `ice`
   or `wood` ramp — resolve ramps inside the branch that actually draws.
9. **The M4 rule engine grades your output.** `pml project validate --rendered`
   re-renders and reports `image.grounding` (props/characters must land within
   4px of `pivot.y*height`; a `pivot.y = 1` asset therefore sits on the frame
   bottom and is exempt from the bottom style margin), `image.seam` (tile edges
   vs local edge gradient), `animation.duplicate` / `animation.loop` /
   `animation.jitter`, and the `metadata.*` group. `animation.loop` is judged per
   `state`+`direction` run and compares the wrap against that run's median step,
   so a cycle whose wrap is just another step passes even when first and last
   frames look different. Treat its hints as the checklist before calling a
   template done; golden drift (`--golden check`) catches accidental regressions.

## 6. Verifying a template

```bash
# parse + type check only
pml --check stdlib/assets/icon/item.pml

# build one family and eyeball the contact sheet (fast loop)
pml project build --manifest examples/agent-pack/pml.project.json \
  --filter "icons/*" --preview --scale 4 --background white --no-cache --json

# rules on fresh pixels + golden check, nothing published
pml project validate --manifest examples/agent-pack/pml.project.json --rendered

# full pack + tests
pml project build --manifest examples/agent-pack/pml.project.json --preview
ctest --preset debug --output-on-failure
```

Contact sheets land in `<out>/_preview/contact-<family>.png`; for `tiles` each
cell is a 3×3 repetition, animated outputs show their middle frame, and
`_preview/strip-<family>.png` lays out every frame of animated assets in order.

## 7. Adding a template

1. Write `stdlib/assets/<family>/<name>.pml` with `(define (entry &key ...))`
   returning a `GraphicObject` (`single`) or a hash with a `frames` list
   (`frames`/`states`).
2. Add `stdlib/assets/<family>.<name>.template.json`:
   `schema`, `name`, `version`, `title`, `description`, `category`, `tags`,
   `implementation`, `entry`, `defaults`, `params` (JSON Schema),
   `outputs.kind`, `constraints`, `examples`.
3. Build it through a manifest asset and check `pml project validate` + the
   contact sheet. Keep `constraints` in the descriptor and the actual
   `style` block consistent.
4. Templates that fail the rubric in `REFERENCE_PACK.md` are not added to the
   built-in library.