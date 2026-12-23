# PML JSON Schemas

Machine-readable contracts for the PML project/asset layer. The normative
prose specification lives in [`docs/PROJECT_FORMAT.md`](../docs/PROJECT_FORMAT.md).

| Schema | Version | Purpose |
| --- | --- | --- |
| `pml.project.schema.json` | `pml.project/1` | `pml.project.json` manifest: styles, assets, variants, sheets |
| `pml.style.schema.json` | `pml.style/1` | Style pack tokens: palette, shape, light, detail, materials, UI, constraints |
| `pml.template.schema.json` | `pml.template/1` | Template metadata: params schema, defaults, outputs, constraints, examples |
| `pml.atlas.schema.json` | `pml.atlas/1` | Engine-neutral atlas/sprite-sheet metadata |
| `pml.assets.schema.json` | `pml.assets/1` | Build report and asset index emitted as `<out>/assets.json` |

## Conventions

- All schemas use JSON Schema Draft 2020-12 (`$schema` set accordingly).
- Schema IDs are stable `$id` URLs under `https://github.com/wvfp/PML/schemas/`.
- Authoring inputs (`pml.project/1`, `pml.style/1`, `pml.template/1`) use
  `additionalProperties: false` to catch agent typos; forward-compatible data
  goes in an explicit `extensions` object (or free-form `params`/`metadata`).
- Outputs (`pml.assets/1`, `pml.atlas/1`) are additive; consumers must ignore
  unknown fields.
- All paths are `/`-separated and relative to the project root (or stated base);
  absolute paths, `..`, backslashes and Windows-reserved characters are
  rejected by the schema patterns.

## Examples

`examples/` contains one valid fixture per schema:

- `pml.project.example.json`
- `pml.style.example.json`
- `pml.template.example.json`
- `pml.atlas.example.json`
- `pml.assets.example.json`

Validate any fixture with a Draft 2020-12 validator, for example:

```bash
python -m jsonschema -i schemas/examples/pml.project.example.json schemas/pml.project.schema.json
```

The reference target project under `examples/agent-pack/` conforms to the same
schemas and is expanded with real templates and golden outputs in M1–M3.
