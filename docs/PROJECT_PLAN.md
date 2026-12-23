# PML 项目计划：Agent 驱动的程序化 2D 游戏素材生成工具

> 状态：生效中（M0、M1 已完成，详见 [`PROJECT_FORMAT.md`](./PROJECT_FORMAT.md)、[`REFERENCE_PACK.md`](./REFERENCE_PACK.md) 与 `PROJECT_FORMAT.md` §2.6）
> 定位：结合 Agent 的代码能力，让 Agent 通过代码批量编码**统一风格、成熟、精致**的 2D 游戏素材，消除批量生成中的风格不一致、质量下限低与人工返工成本。

---

## 1. 目标与范围

### 1.1 北极星工作流

Agent 拿到任务后应在一个闭环内完成：

1. 读取项目风格包与可用模板（`list_styles` / `list_templates` / `describe_template`）。
2. 用代码编写项目清单、参数变体与必要定制。
3. 执行批量构建，得到资产文件、元数据、图集与 contact sheet。
4. 运行校验，依据结构化诊断自动修复。
5. 根据预览反复调整，直至整批素材风格统一、可直接进游戏。

人的职责是确定风格方向、审阅最终 contact sheet；Agent 负责规模化编码与迭代，而不是逐张手工修图。

### 1.2 范围（要做）

- **统一风格**：项目级风格令牌、语义调色板、描边/光照/材质/比例/网格约束，可继承、覆盖、锁定。
- **成熟精致**：资产级模板库与精选默认值，而不是让 Agent 从圆和矩形开始拼装。
- **批量与确定性**：声明式资产清单、变体展开、确定性种子、增量构建、并行执行。
- **可交付资产**：PNG 帧、精灵表、Aseprite JSON、通用图集/元数据、contact sheet。
- **质量闭环**：自动校验（尺寸、透明、调色板、锚点、边界、帧一致性等）+ 可视化预览。
- **Agent 接口**：CLI 子命令 + MCP 工具 + 结构化 JSON 报告 + 可读错误与修复建议。
- **编辑器辅助**：VSCode 中查看项目 contact sheet、单资产预览、构建/校验结果、节点/风格检查。

### 1.3 非目标（明确不做）

- 不做交互式游戏引擎、GUI/事件运行时、实时预览流。
- 不做专业修图/矢量编辑器、手绘笔刷、图层后期工具。
- 不做长视频/音频/多轨剪辑；动画聚焦帧序列与循环特效。
- 不做文档排版/出版；文字只覆盖游戏 UI、标签、短标题。
- 不把 3D、骨骼、物理作为主线；最多保留风格化预渲染补充（`skeleton/` 继续不注册）。
- 不把 PML 扩张成通用编程平台（包生态、FFI、通用服务端等）。

### 1.4 总体验收标准

- 一份风格说明 + 资产清单，Agent 单批生成 **30+ 个同风格 2D 素材**（覆盖图标/道具/地块/角色/UI/VFX 至少 4 类）。
- 修改一个风格令牌，受影响的资产自动批量重绘且风格一致。
- 输出包含正确透明通道、尺寸、pivot/碰撞/tag/frames 元数据、图集与 contact sheet。
- 校验可自动发现并解释常见问题；重复构建结果字节级确定，二次构建命中缓存。
- 现有 PML 语言、CLI、MCP、编辑器协议全部向后兼容。

### 1.5 已确认的默认决策

- 机器契约使用版本化 JSON Schema（`pml.project/1`、`pml.style/1`、`pml.template/1`、`pml.atlas/1`、`pml.assets/1`），PML 作为模板实现与逃生口。
- 默认清单文件名为 `pml.project.json`；内置模板先放在 `stdlib/assets/`，后续支持外部模板包。
- CLI 使用 `pml project <build|validate|preview|inspect|init>` 子命令，不破坏现有 `pml file.pml`。
- 导出优先通用 atlas + Aseprite（已有基础）+ 1 个目标引擎适配器（目标引擎在 M6 前确定）。
- 首批模板家族：`icon`、`prop`、`tile`、`character`，随后 `ui`、`vfx`。
- Agent 接口沿用 CLI + MCP + JSON 场景协议，默认返回摘要，详情按需展开。

---

## 2. 总体架构与模块落位

在现有求值器/渲染器之上新增**项目/资产层**，不重写底层：

```
manifest + style packs + templates
        ↓  pml_project（新）
任务展开 → 注入风格令牌 → PMLRuntime 隔离执行 → 产物元数据
        ↓
  PNG/GIF/帧 → 精灵表/图集 → contact sheet → 校验报告
        ↓
  CLI / MCP / VSCode 预览
```

### 2.1 新增与复用模块

| 模块 | 处理方式 | 职责 |
| --- | --- | --- |
| 新 `src/pml/project/`（`pml_project` 库） | 新增，位于 `pml_api` 之上 | manifest 解析、风格包加载、模板注册/展开、构建调度、缓存、校验、contact sheet、导出、报告 |
| 风格/调色板 | 扩展 `pml_sprites` 的 `StyleDescriptor`/`StyleRegistry`/`PaletteManager`，由 `PMLContext` 持有令牌存储 | 风格包解析、继承合并、语义色阶/角色、令牌 builtin、确定性随机流 |
| 模板实现 | 新增 `stdlib/assets/` + 模板元数据注册 | 复用 `shape`/`sprites`/`tilemap`/`layer`/`filter`/`shader`，封装资产级模板 |
| 图元/渲染 | 复用 `pml_graphics`、Skia 后端、`pml_layer`、`SpriteSheetPacker`、`aseprite_writer` | 无需重写；按需补导出适配器 |
| 构建入口 | 扩展现有 CLI `pml project ...` 子命令 | 保留原 `pml file.pml` 行为不冲突 |
| Agent 接口 | 扩展 `src/pml/mcp/mcp_server.cpp` | 增加项目/风格/模板/构建/校验工具 |
| 编辑器 | 复用现有 `pml.editor/1`、预览与 WebView | 增加 project/asset 视图与 contact sheet 展示 |
| 质量体系 | 扩展现有 `tests/` 与 sprites `validator` 思路 | 新增 golden 资产、构建、校验、缓存、MCP 集成测试 |

依赖顺序保持不变；现有模块（core → frontend → evaluator → graphics → api → backend/layer/filter/sprites/animation/asset/module → cli/mcp）不变。

---

## 3. 关键数据契约

> 完整规范见 [`docs/PROJECT_FORMAT.md`](./PROJECT_FORMAT.md)；机器校验见 [`schemas/`](../schemas/)。

| 契约 | 版本 | 说明 |
| --- | --- | --- |
| 项目清单 | `pml.project/1` | `pml.project.json`：风格包、资产/变体、图集分组、输出与默认值 |
| 风格包 | `pml.style/1` | 调色板角色/色阶、形状、光照、细节、材质、UI 令牌与约束 |
| 模板元数据 | `pml.template/1` | 参数 schema、默认值、输出形态、约束、示例与黄金预览 |
| 通用图集 | `pml.atlas/1` | 引擎无关的帧矩形、pivot、tag、动画与 fps |
| 构建报告/索引 | `pml.assets/1` | 资产条目、输出、sheets、诊断与缓存统计 |

约定：

- 作者输入 schema 拒绝未知字段以捕获 Agent 拼写错误，扩展放入 `extensions`；输出 schema 允许增量字段，消费方忽略未知字段。
- 所有路径为相对项目根的 `/` 分隔路径，拒绝绝对路径、`..`、反斜杠与保留字符。
- 构建先写 staging，成功后原子发布；失败不破坏上次成功输出。
- 确定性：像素结果只由参数、风格令牌、种子、源码、尺寸与工具版本决定；禁止未受控随机/时间/遍历顺序影响输出。
- 风格包支持 `extends` 链式继承；资产/变体可覆盖令牌，但受风格 `constraints.lock` 限制。
- 种子/随机：无状态、基于盐值的哈希派生（`asset-rand` / `asset-rand-int`），不受求值顺序影响。
- 缓存键为规范 JSON 的 SHA-256；输出哈希为 `sha256:<hex>`。

---

## 4. 四大核心子系统

### 4.1 风格与设计令牌系统

现有 `StyleDescriptor` 侧重描边/明暗/像素/rough 参数，需升级为项目级美术规范：

1. **语义调色板**：颜色角色（primary/danger/outline/background 等）、色阶 ramp、派生与透明度规则。
2. **形态规范**：描边宽度随尺寸档位缩放、圆角、细节层级、比例尺、视角与像素网格。
3. **光照与材质**：统一光照方向、阴影染色、高光、渐变规则、材质预设（金属/木材/石/布）。
4. **一致性约束**：允许色集合、边框安全距、最小对比度、最大颜色数、像素网格对齐、禁止贴边、禁止硬编码颜色。
5. **可执行令牌**：模板只引用令牌与组件；变更令牌即批量重绘。
6. **风格包管理**：内置基础包（`cel`/`pixel`/`flat` 升级）+ 项目包；支持 `extends`、覆盖、`variants`。
7. **PML 访问 builtin**：`style-token`、`palette-role`、`palette-ramp`、`style-name`、`asset-id`、`asset-seed`、`asset-rand`、`asset-rand-int`，兼容现有 `define-style`/`style-ref`/`use-style`/`define-palette`/`palette-ref`。

### 4.2 项目构建管线

1. **解析与校验**：manifest + 风格包 + 模板元数据，检查 schema、引用、路径、重复 id。
2. **任务展开**：资产 × 变体 × 帧/方向/状态 → 确定性任务列表，保持清单顺序。
3. **隔离执行**：复用 `PMLRuntime`，每个任务隔离活动调色板/样式/输出状态；限制在项目根与输出根内。
4. **产物收集**：统一接管模板返回的资产包或 `source` 文档的输出，写入 staging。
5. **元数据与图集**：生成 `pml.assets/1`、通用 atlas/Aseprite JSON、sheets、按家族 contact sheet（含 1x/2x/4x、深/浅/棋盘格背景）。
6. **原子发布**：成功后替换受影响输出；失败保留旧版本并返回报告/诊断。
7. **增量缓存**：缓存键覆盖模板版本/源码哈希、解析后参数、风格令牌、种子、尺寸、导出项、PML/后端版本。
8. **并行**：独立 runtime/worker 并行，结果按清单顺序汇总，避免共享上下文竞态。

### 4.3 模板库与参考资产包

模板是「精品下限」的核心，必须像产品一样建设：

**模板契约**（元数据 JSON + PML 模块）：
- 名称/版本/类别/描述/适用尺寸/pivot/默认种子/背景；
- 参数 schema（类型、枚举、默认值、范围）；
- 输出形态（单图/帧序列/状态方向组）；
- 默认参数必须直接产出可用且精致的效果；
- 提供示例、contact sheet 与对应校验规则；
- 不得绕过风格令牌与资产元数据约定。

**模板家族分期**：
- v1 优先：`icon/*`、`prop/*`、`tile/*`、`character/*`（含基础 idle/walk 帧）；
- 随后：`ui/*`、`vfx/*`（短循环特效）；
- 后续扩展：场景装饰、成套 UI kit、敌人/Boss 组件、环境地块组合与自动图集分组。

**参考资产包**：`examples/agent-pack/` 固定覆盖 6 个家族、3 套风格、23 个资产定义 / 41 个变体输出、1 个 40 帧角色图集、18 帧 VFX。模板未通过参考包 contact sheet 评审前不进入稳定库。完整清单与评审标准见 [`docs/REFERENCE_PACK.md`](./REFERENCE_PACK.md)。

**PML 模板模块契约要点**：
- `entry` 接收经校验的关键字参数，按「模板默认 → 资产 params → 变体 params」合并；
- 返回 `GraphicObject`、`Composition` 或 HashMap 资产包（`frames`、`pivot`、`collision`、`tags`、`background`）；
- 模板必须纯函数化：禁止 `render`、写文件、网络、非确定性随机；
- 元数据优先级：变体 > 资产 > 返回包 > 模板默认 > 内置默认；
- `source` 资产作为逃生口，按普通 PML 文档执行并收集输出。

### 4.4 质量校验与 Agent 闭环

**规则引擎**（统一诊断格式，见 `PROJECT_FORMAT.md` 第 6.2 节）：

| 类别 | 检查示例 |
| --- | --- |
| 结构类 | manifest/style 引用错误、重复 id、缺失模板、未知参数、路径越界 |
| 图像类 | 尺寸/宽高比、透明背景、留白/贴边、越界裁剪、像素网格、空白图 |
| 风格类 | 调色板外颜色、描边/圆角偏差、对比度不足、光照方向不一致、硬编码颜色告警 |
| 动画类 | 帧尺寸一致、pivot 漂移、循环首尾不连续、帧标签完整 |
| 元数据/交付类 | pivot/collision/tag 完整、图集矩形重叠、命名规范、孤立/过期输出 |
| 回归类 | 与 golden 快照的像素/结构差异阈值（同平台基线或容差） |

**诊断与闭环**：
- 每条诊断带 `severity`、`code`、`rule`、`message`、`hint`，以及可选 `assetId`/`file`/`line`/`column`。
- 构建报告默认返回摘要（错误/警告计数、失败项、contact sheet 路径），详情按需展开以控制 Agent 上下文。
- contact sheet 提供单图、变体并排、1x/2x/4x、深/浅/棋盘格背景、地块 3×3 平铺、动画条带、pivot/碰撞调试叠加。

---

## 5. 对外接口

### 5.1 CLI

保留现有 `pml file.pml`、`--check`、`--stdin --filename`、`--json --scene`、`-o`、`--watch`；新增：

```bash
pml project init     [DIR] [--style NAME] [--families LIST]
pml project build    [pml.project.json] [--filter GLOB] [--preview] [--json] [--no-cache] [--jobs N] [--out DIR]
pml project validate [pml.project.json] [--json] [--strict]
pml project preview  [pml.project.json] [--sheet ID] [--scale 1|2|4] [--background checker|theme|white|black]
pml project inspect  ASSET_ID [pml.project.json] [--json]
```

退出码：`0` 成功且无错误，`1` 构建/校验/运行错误，`2` 用法/IO/契约错误。

### 5.2 MCP 工具

保留现有 6 个工具（`execute_pml`、`render_sprite`、`validate`、`list_components`、`preview_params`、`inspect_pml`），新增：

- `list_styles` / `describe_style`
- `list_templates` / `describe_template`
- `describe_project`（构建前计划：资产/变体/帧计数、警告）
- `build_project`（摘要默认，`details: true` 展开）
- `validate_project`（分组诊断 + 修复提示）
- `inspect_asset`
- `get_contact_sheet`

约定：路径限制在项目根/工作区内；摘要化 token 高效；错误必带可读修复建议；工具语义与 CLI 一致。

### 5.3 VSCode 扩展

- 识别 `pml.project.json`，提供资产树（family / asset / variant）。
- 预览区切换 project / 单资产，展示 contact sheet、校验问题并可定位到 manifest/style/模板源码。
- 命令：Build Project、Validate Project、Open Contact Sheet、Open Asset Preview。
- 复用现有预览的缩放/平移/平滑-像素/热区能力；`pml.editor/1` 只做增量扩展。
- **自包含分发**：VSIX 内置 Release 版 `pml.exe`、MSVC 运行库、`pml-bin/stdlib/`（8 个模板元数据与实现）与 `schemas/`；`pml.exe` 通过 `stdlib_assets_dir()` 的可执行文件相对搜索解析自身模板，不依赖源码树。打包走 `tools/prepare-vsix.ps1`。

---

## 6. 里程碑

工期为单人估算，模板美术打磨是主要不确定性；部分阶段可并行推进。

### M0 契约与参考资产定义（已完成）

- 产出 `docs/PROJECT_FORMAT.md`、`docs/REFERENCE_PACK.md`、5 个 JSON Schema、示例夹具与 `examples/agent-pack/` 目标清单和三套风格包。
- 明确三个垂直样板目标：`icons/potion`（图标）、`tiles/grass`（地块）、`characters/hero`（角色动画）。
- 出口标准：schema 可校验；参考资产清单评审通过；契约与非目标冻结。
- 实施提交：`8a2fcbb`（`docs(project): add M0 contracts, JSON schemas and reference pack`）。

### M1 风格令牌引擎（已完成）

- 风格包解析、`extends`/覆盖、语义调色板与色阶、`style-token`/`palette-role`/`palette-ramp`/`asset-seed`/`asset-rand*` 等 builtin、确定性随机流。
- 基础风格 lint（调色板外颜色、硬编码颜色告警）。
- 扩展 `StyleRegistry`/`PaletteManager`/`PMLContext`，保持 `define-style`/`palette-ref` 兼容。
- 出口：继承/覆盖/派生/确定性单测通过；切换令牌后同一模板输出批量变化且可复现；现有 sprites/style/palette 测试全绿。
- 落地：`pml_sprites/style_pack.{h,cpp}`、`style_lint.{h,cpp}`，`PMLContext::asset_binding`，`tests/test_style_pack.cpp`（20 项）；实现约定见 `PROJECT_FORMAT.md` §2.6。

### M2 项目模型与构建管线 v1（已完成）

- 新建 `pml_project` 库：manifest 解析校验、模板注册/解析、任务展开、隔离执行、staging/原子输出、`pml.assets/1` 报告、通用 atlas + Aseprite、基础 contact sheet、缓存 v1。
- CLI `pml project build/validate/preview/inspect/init`；MCP `build_project`、`validate_project`、`describe_project`。
- 出口：三个垂直样板端到端构建成功；重复构建命中缓存；元数据正确；旧 CLI/MCP/测试无回归。
- 落地：`src/pml/project/{project,builder}.{h,cpp}`，`stdlib/assets/` 内置 8 个模板（`icon.item`、`prop.object`、`tile.terrain`、`ui.panel`、`ui.button`、`ui.slot`、`character.hero`、`vfx.fx`）；`pml_project` 接入 CLI/MCP/测试；新增 `tests/test_project.cpp`（6 项）与 MCP 项目工具测试；参考包 41 资产全量构建、缓存命中、图集/Aseprite/联系表与三个垂直样板验证通过。实现约定见 `PROJECT_FORMAT.md` §2.7。

### M3 精品模板库 v1 与参考资产包（已完成）

- 实现 v1 模板家族：icon、prop、tile、ui、character（基础动画）、vfx；每个模板具备默认参数、示例、黄金预览、参数 schema 与令牌/约束绑定。
- 完成 `examples/agent-pack/` 全部目标资产（≥30 输出、3 风格、图集/动画/变体）。
- 出口：多风格 contact sheet 通过视觉评审（风格统一、无贴边/糊边、可读性达标）；修改 1 个令牌可直观重绘整批；模板文档可被 Agent 独立消费。
- 落地：8 个模板全部重写为矢量版本（描述符 `0.2.0`，`docs/TEMPLATES.md` 记录参数/令牌/实现坑）；`common.pml` 增加共享绘制 helper；联系表重写（表头、卡片、`tiles` 3×3 平铺、动画取中间帧）；`style_lint` 容忍调色板混色 AA 像素、`maxColors` 排除混色；`shape.antiAlias` 接入 Skia 后端；41 资产全量构建 `success=true`、0 error，评审记录见 `REFERENCE_PACK.md` §8；golden 基线与 backdrop matrix/动画条带留待 M4。

### M4 校验引擎与质量闭环（约 1–1.5 周）— **已完成**

- 规则引擎 + 图像/风格/动画/元数据/回归规则集；统一诊断格式与修复提示。
- golden/baseline 快照流程；contact sheet 多尺度/深浅底/平铺/动画条带预览。
- CLI `validate`、MCP `validate_project`/`get_contact_sheet` 完整接入。
- 出口：故意破坏样例能被准确捕获；Agent 仅凭报告 + contact sheet 可修复至少 3 类典型问题；无误报/漏报通过项。
- 落地：新增 `src/pml/project/rules.{h,cpp}`（12 条规则：`image.coverage|grounding|seam|anti_alias`、`animation.duration|duplicate|loop|jitter`、`metadata.pivot|collision|frame_name|frame_size`，诊断 `code == rule` 且带 hint）与 `baseline.{h,cpp}`（`<out>/.baseline/manifest.json`，`pml.baseline/1`，`golden.drift|new|stale|baseline.invalid`）；`ProjectBuildOptions` 增加 `rules`/`golden`/`dry_run`；`build` 报告新增 `report.golden`；CLI 增加 `--golden off|check|update`、`pml project baseline`、`validate --rendered`（dry-run 渲染不入库）；MCP `validate_project` 支持 `render`+`golden`、`build_project` 支持 `golden`、新增 `get_contact_sheet`；预览新增 `_preview/strip-<family>.png` 动画条带（每帧左到右、带索引，长序列自动 1x）。测试新增 `tests/test_rules.cpp`（19 项规则/基线单测）+ `ProjectTest.GoldenBaselineUpdateAndDriftDetection` + MCP 渲染态校验，全量 `ctest` 569 项通过；首次全量跑出的真实问题记录在 `REFERENCE_PACK.md` §9（props 落地偏差、hero 重复帧/循环缝、heal 循环缝），作为后续模板打磨输入。

### M5 Agent 体验、批量性能与缓存（约 1–2 周）

- 补齐 `list_styles`/`describe_style`/`list_templates`/`describe_template`/`inspect_asset`。
- 增量缓存增强、并行 worker、摘要/详情分层输出、路径安全与配额限制。
- 性能基线：记录冷/热构建、单资产、图集、contact sheet 耗时；参考机目标为 100 个 128×128 图标冷构建分钟级内完成、无变更热构建 <1–2s、仅改一个风格参数只重建受影响资产（以实测基线校准）。
- 出口：基准测试固化；Agent 单次会话完成「发现模板 → 生成 manifest/style → 构建 → 校验 → 修复 → 交付」；重复调用无状态污染。
- **状态：已完成。** 落地：
  - 目录 API `project_list_styles`/`project_describe_style`/`project_list_templates`/`project_describe_template`（`pml.styles/1`、`pml.style.describe/1`、`pml.templates/1`、`pml.template.describe/1`），MCP 工具补齐到 15 个。
  - `build_project`/`validate_project` 默认返回 `pml.build.summary/1`（counts / groups / hints / previews / timing），`details: true` 才返回完整 `pml.assets/1`、`pml.validate/1`。
  - manifest 新增 `limits{maxAssets,maxPixels,maxFrames}`，加载期报 `project.quota.exceeded`；输出模式在加载期做绝对路径/越界校验（`project.path.invalid`）。
  - 性能：有效风格包按 `(style, overrides)` 预解析一次（冷构建 19.3s → 7.1s）；全缓存时复用 `_preview` 图（热构建 1.95s → 1.37s）；`report.timing.phases` 与每资产 `durationMs`。
  - 并行 worker：实现 worker 池后实测发现风格抗锯齿是进程级开关，≥3 线程会产出与串行不同的像素；该开关已改为 `thread_local`（正确性修复），随后 `vfx/*` 4 线程与串行逐字节一致，但整包 4 线程仍崩溃，说明解释器/资产缓存仍有共享状态。为保证「同输入同输出」，`--jobs` 保留入口但串行执行并给出 `project.jobs.sequential` 信息诊断；吞吐改由缓存 + 风格记忆化 + 预览复用达成，并发安全审计列入 M6（详见 `docs/PERFORMANCE.md` §2）。
  - 基准固化：`pml-bench` 增加 `project-cold/warm-icons`、`project-cold/warm-pack` 四项，数值与复现命令记录在 `docs/PERFORMANCE.md`；测试新增 5 项配额/路径/`--jobs` 断言、4 项 MCP 目录工具与摘要分层断言，全量 `ctest` 578 项通过。

### M6 导出生态与跨平台发布（约 1–2 周）

- 通用 atlas JSON、Aseprite（已有基础）、优先 1–2 个目标引擎适配器；动画 tags/pivot/碰撞元数据完整导出。
- 跨平台 CLI 构建/CI 矩阵；VSCode 扩展项目视图/命令与多平台分发策略。
- 发布文档、Agent 使用手册、迁移说明。
- 出口：参考包可直接导入目标引擎/工具；CLI 在至少 Windows/Linux/macOS CI 通过；发布包含示例项目与校验结果。
- **状态：已完成（并发审计顺延）。** 落地：
  - 元数据完整化：`pml.atlas/1` 的帧新增 `collision`、`tags`（继承 manifest，碰撞为帧像素）；Aseprite JSON 补 `meta.layers`（层名取 sheet id）、逐帧 `rotated`/`trimmed`。
  - 新增 `src/pml/project/exporters.{h,cpp}`：`ExportFrame`/`ExportAnimation`/`ExportSheet` 中间结构 + `write_texturepacker_json()`（TexturePacker 数组格式，纹理键 `<asset>/<frame>` 保证同图集多资产不撞名，`meta.animations` 复用同一批键）+ `write_godot_spriteframes()`（Godot 4 `SpriteFrames`，每帧一个 `AtlasTexture`，`duration = ms/1000*fps`，`speed = fps`，`res://` 前缀可配）。
  - `builder.cpp::build_sheets` 把动画分组提出 `want_generic` 分支（三种导出共用），新增 `godot`/`texturepacker` 导出分支，写 `_sheets/<atlas>.texturepacker.json` 与 `_sheets/<atlas>.godot.tres`；`exports` 允许值与 JSON Schema 同步扩到 6 个值。
  - 参考包启用 `godot`+`texturepacker`：hero 40 帧 → 40 个 `AtlasTexture`、8 条动画、`duration 1 @ speed 8`；冷构建仍 0 error。
  - 测试新增 `ProjectTest.EngineAdaptersEmitGodotAndTexturePacker`、`ProjectTest.SheetMergesSeveralAssetsWithUniqueTextureKeys`（后者用同尺寸的 12 个图标验证 `icons/*` 合并图集的键唯一性与 Godot 图集路径），全量 `ctest` **580/580** 通过。
  - 发布文档：新增 `docs/EXPORTS.md`（产物矩阵、三种元数据分工、Godot/Unity/Phaser 导入步骤、CI 说明、FAQ、Agent 要点）；`PROJECT_FORMAT.md` §1.1/§4.2/§5 增补 `godot`/`texturepacker` 与 §5.1/§5.2/§5.3。
  - CI：新增 `.github/workflows/ci.yml`——Windows 全量构建 + `ctest` + 参考包构建/渲染校验并上传 `_preview`；Ubuntu/macOS 以 `PML_BUILD_SKIA=OFF` 走 NullBackend，只做 build + CLI smoke（像素级 golden 仍只由 Windows 作业负责）。
  - VSCode 扩展 0.3.0：新增 `src/project.ts`（manifest 发现、`pml project <cmd> --json` 桥接、诊断映射、摘要）、`src/projectTree.ts`（活动栏资产树，按 family 分组，状态 built/cached/failed，Build/Validate/Open Output/Refresh 命令，`pml.project.manifest` 配置）；`tsc` 严格检查通过。
  - **未完成**：并发渲染审计（M5 遗留，整包 ≥3 线程仍崩溃）未在本阶段解决，`--jobs` 继续串行执行并给出 `project.jobs.sequential`；详见 §9 遗留项。

### M7 并发渲染审计与参考包质量清零

- 入口：M6 交付后遗留的两组问题——`--jobs` 名存实亡（整包 ≥3 线程崩溃）、参考包 7 个 props 落地偏差 + hero 重复帧/循环缝 + heal 循环缝。
- **状态：完成（并发 + 参考包质量项）。** 落地：
  - **根因一（use-after-free）**：尾调用复用帧时先 `fr.owned_chunk = std::move(callee_chunk)`，随后仍用 `spec.location`——`spec` 指向的正是刚被释放的旧 chunk。修复：在丢弃旧 chunk 前把 `call_site` 与 `proc_name` 拷出。
  - **根因二（缓存失效竞态）**：`register_special_form()` 每次调用都 `++generation`，而每个 `PMLRuntime` 构造都会重复注册模块级 special form；于是任一线程新建 runtime 就会让全进程已缓存的字节码 chunk 全部失效。若某个节点正在递归执行，重编译会替换 `ListExpr::compiled_cache`，释放正在运行的 chunk。修复：`set()` 在「同名 + 同一函数目标 + 已标记 overridden」时直接返回，不再 bump generation（顺带止住了 `versions` 快照永久增长）。
  - **根因三（不变量加固）**：VM 根帧改用 `run_bytecode(shared_ptr<BytecodeChunk>, env)`，自己持有一份 chunk；`get_compiled_chunk_owned()` 提供带所有权的取用路径。这样即使缓存被并发失效，正在执行的 chunk 也不会被释放。
  - **并行落地**：`builder.cpp` 的 `--jobs N` 用 `std::atomic` 任务队列 + `std::thread` 池真正并行；每个 worker 用 `BackendRegistry::create()` 建独立 backend（失败降级串行 + `project.jobs.fallback`）；ledger 读路径改成只读快照避免 nlohmann `operator[]` 并发插节点；worker 异常转为该资产的 `render.error` 诊断而不是 abort。
  - **验证**：`--jobs 4` + `--no-cache` 连跑 100+ 次参考包全绿，`golden matched=94 changed=0`；`ctest` **580/580**（新增 `ProjectTest.JobsRunWorkersInParallelAndMatchSerialOutput`，串行/并行产物数量一致且无 `project.jobs.*` 降级诊断）。
  - **性能**：冷构建 jobs 阶段 6400 ms（1 线程）→ 4565 ms（2 线程）→ 4757 ms（4 线程）；热构建 1409 → 848 ms。默认仍为 1，建议批量 CI 用 2–4（详见 `docs/PERFORMANCE.md` §1/§2）。
  - **质量项清零**（`pml project validate --rendered` 的 10 条真实命中全部关闭）：
    - `image.grounding` ×7（props 全部）：`prop/object.pml` 改为按「art box」等比适配（`fit-scale`/`place-box`），并把最低设计像素锚到画布底部上方 1px；投影改用输出像素坐标，跟随 art box 缩放。六个道具全部落在 `pivot.y*height` 1px 内。
    - `animation.duplicate` ×1（hero 8 对）：走路姿态全部由 `sin(phase)` 驱动，而 sin 关于 90°/270° 镜像对称，60° 与 120°（240°/300°）两帧像素完全相同。`leg` 增加抬脚偏移 `4 * max(0, ±cos phase)`，镜像两侧符号相反，8 对全部区分开。
    - `animation.loop` ×2：规则改为按「同 state+direction 的连续帧段」量测循环缝，并与该段步进的**中位数**×3 比较（`loop_diff_ratio` 仍作绝对下限），无多帧段时回退到首末帧硬比较；`vfx/heal` 的 mote 相位改成 `fi/frames` 的周期量，不再 `0.3 → 1.0` 单向推进，与模板的 `loop: true` 一致。
    - 顺带修掉一个被 grounding 顶出来的约束冲突：`pivot.y == 1` 的资产无法同时满足底部 `constraints.margin`（基线就是画布底边），`asset.margin.violation` 的底边检查对这类资产豁免，左右与上边仍然强制。
  - **验证**：`--jobs 4` + `--no-cache` 连跑 100+ 次参考包全绿，`golden matched=94 changed=0 missing=0`；`ctest` **583/583**（新增 `ProjectTest.JobsRunWorkersInParallelAndMatchSerialOutput` 与 3 条循环缝规则单测）；剩余诊断只有 86 条 `style.check.palette`（AA 聚合，属既定基线）。

### M8 美术精修样板与扩展打包

- **状态：完成（三样板 + VSIX 自包含）。** 入口：参考包「统一但偏平」的观感评审，先做三个样板验证手法，再决定是否批量推开。
  - **样板一 `props/barrel`**（`stdlib/assets/prop/object.pml`）：柱体与铁箍改纵向 `linear-gradient`（`-9.6` → `220` 的明暗跨度由 `wood-light/wood/wood-dark` 三段渐变承担），描边从近黑改用材质深色 `wood-dark`/`steel-dark`，铁箍叠 `steel-hi` 高光线，顶部沿口加内开口微调与 `highlight` 弧光，底部加 `wood-dark` AO 暗带与脚边椭圆接触阴影——解决「所有体积靠纯色块 + 近黑描边」的问题。
  - **样板二 `tiles/grass`**（`stdlib/assets/tile/terrain.pml` 的 `draw-grass`）：草簇从均匀随机改为按 `ci = modulo i clusters` 聚簇，簇内用两次随机求和得到三角分布偏移，每簇独立 `sc`(0.72–1.22)/`rot`(±7°)/`mir`(±1)，新增细草叶层与 5 个随机化斑块；花下加同色底衬（`blob` + 位移）把花朵 AA 边缘与斑块/草叶边缘隔开。**踩坑记录**：不做隔离时 64px 格子里花朵旋转后的边缘会与 tuft、斑块边缘叠出三色 AA 混合，产生 1 个既不在调色板、也不在两色调色板连线上的不透明像素（`#bfd482`），`paletteOnly` 直接报 error；减少细叶数量无效，最后靠底衬隔离解决。
  - **样板三 `characters/hero` 走路**（`stdlib/assets/character/hero.pml`）：摆腿/摆臂改用保号缓动 `e = 1.35·s/(0.35+|s|)`（归一化后接触端减速、中段加速），抬脚量由 `cos` 改为 `pow(max(0,cos),1.4)`、幅度 4.5——消除匀速正弦带来的滑步感；M7 的非对称抬脚与循环缝规则仍然成立。
  - **验收**：`pml project build --no-cache --jobs 4` 成功，`validate --rendered` 无 error（无 grounding/margin/loop/duplicate 回退），29 条 `golden.drift` 全部来自这三个样板的预期像素变化；`build/polish-review/compare-*.png` 留档 4× 新旧对比；确认后 golden 基线刷新为 94 条，`matched=94 changed=0 missing=0`，仅剩 86 条 `style.check.palette` AA 聚合 warning。
  - **扩展打包（自包含 VSIX）**：`src/pml/project/project.cpp` 的 `stdlib_assets_dir()` 改为搜索链——`PML_STDLIB_DIR` 环境变量 → 可执行文件同级 `stdlib/assets` → `../`、`../../` 两种仓库构建布局 → 编译期 `PML_STDLIB_DIR` → CWD。这样打包出去的 `pml.exe` 靠自身旁边的 `stdlib/` 就能解析 8 个内置模板，不再依赖开发者机器的源码绝对路径。
  - **打包脚本**：新增 `tools/prepare-vsix.ps1`——Release 预设（必要时自动 configure）构建 `pml` → 拷 `pml.exe` + `MSVCP140/VCRUNTIME140/140_1.dll`（缺失时回落 `System32`）→ 刷新 `pml-vscode/pml-bin/stdlib` 与 `pml-vscode/schemas` → `tsc` → `vsce package` → 校验归档内含二进制、模板与 schema。`pml-vscode/package.json` 增加 `contributes.jsonValidation`（`pml.project.json`、`*.style.json`、`*.template.json`、`*assets.json`、`*.atlas.json` 对应 5 个 schema）；`README-PACKAGING.md` 重写（原指向的 `copy-pml-bin.ps1` 已不存在）。
  - **打包验证**：产物 `pml-vscode-0.3.0.vsix` 2.94 MB / 63 项，含 `pml-bin/stdlib` 29 个文件与 5 个 schema；把 `pml-bin` 整体复制到临时目录、在无 `PML_STDLIB_DIR`、CWD 为临时目录的条件下跑 `project build --filter props/barrel` 成功，删掉副本里的 `icon.item.template.json` 后立刻报 `project.template.unknown`，证明解析确实命中可执行文件同级的 stdlib。
  - **回归**：`ctest` **583/583** 通过。

---

## 7. 测试与质量门禁

- **单元测试**：schema 解析、风格继承/令牌解析、确定性种子、缓存键、规则引擎、命名/路径校验、元数据生成。
- **CLI 集成测试**：复用 `tests/test_cli.cpp` 的进程启动方式，覆盖 build/validate/preview/inspect、退出码、JSON 输出、失败回滚、缓存命中。
- **MCP 测试**：`tests/test_mcp.cpp` 增加工具请求/响应与错误契约测试。
- **视觉回归**：`examples/agent-pack` golden 产物与 contact sheet；同平台哈希/像素容差比较；令牌传播范围测试。
- **确定性测试**：同输入重复构建哈希一致；不同任务顺序并行执行结果一致。
- **性能测试**：`pml_bench` 增加批构建/缓存基准；关注缓存命中率与增量范围。
- **兼容性门禁**：现有 521+ 测试全绿；`skeleton/` 保持未注册；现有编辑器协议字段不删改。
- **模板准入门禁**：每个新模板必须带参数 schema、默认示例、golden 预览与至少一条对应校验规则。

---

## 8. 主要风险与应对

| 风险 | 影响 | 应对 |
| --- | --- | --- |
| **模板默认效果不够精致**（最大风险） | 批量产出「统一但难看」，Agent 无法靠代码补救美术下限 | 先做垂直样板与参考资产包；模板作为产品资产投入美术/技术美术打磨；未过 contact sheet 评审不发布 |
| **风格约束可被绕开** | 跑色、描边/光照不一致 | 模板只暴露令牌；`paletteOnly`/`maxColors`/`lock` 等在构建与校验强制执行；lint 硬编码颜色；反例测试 |
| **Agent 上下文与成本** | 模板库变大后单次返回过多 | 工具摘要化 + 按需详情；模板 schema 短小；contact sheet 提供全局视图；报告默认只返回问题与摘要 |
| **批量性能下降** | 批量生成时间/资源成本高 | 增量缓存 + 并行独立 runtime/worker + 热路径测量；控制图集与 contact sheet 尺寸 |
| **契约过早僵化或过重** | 难用、后续修改成本高 | v1 保持最小必需字段；`extensions` 扩展区；M0 先做样板演练；版本号与增量字段策略 |
| **导出格式与引擎差异** | 元数据无法直接落地 | 先稳定通用 `pml.assets/1`/`pml.atlas/1`；引擎适配器只做薄转换；参考包做导入 smoke test |
| **平台差异导致像素/字体不一致** | golden 噪声、结果不可复现 | 统一字体/后端配置；golden 按平台或容差管理；固定种子与渲染参数；记录构建环境信息 |
| **范围膨胀** | 资源被 3D/视频/编辑器功能分散 | 非目标清单 + 阶段出口强制收敛；新增需求必须说明服务哪个北极星指标 |

---

## 9. 当前状态与下一步

- **已完成**：预览显示优化、源码/节点联动（`9f7a6b9` 之前）；M0 契约/JSON Schema/参考资产包目标定义（`8a2fcbb`）；M1 风格令牌引擎（`style_pack`/`style_lint`、令牌 builtin、确定性随机流与单测）；M2 项目模型与构建管线 v1（`pml_project`、CLI `pml project`、MCP 项目工具、模板库 v1 初版、缓存/原子发布/图集/联系表与测试）；M3 精品模板库 v1（8 个模板矢量重写、模板文档、联系表评审视图、AA/调色板 lint 调优）；M4 校验引擎与质量闭环（`rules` 12 条规则、golden 基线、dry-run 渲染态校验、动画条带预览、`validate --rendered`/`get_contact_sheet`）；M5 Agent 体验与批量性能（5 个目录类 MCP 工具、摘要/详情分层、`limits` 配额、路径安全、风格记忆化、预览复用、`pml-bench` 项目基准与 `docs/PERFORMANCE.md`）；M6 导出生态与跨平台发布（`exporters` 适配器、TexturePacker/Godot 产物、Aseprite 元数据补全、`docs/EXPORTS.md`、CI 矩阵、VSCode 项目视图）；M7 并发渲染审计与参考包质量清零。
- **当前阶段**：M0–M8 全部完成（`--jobs` 真正并行、参考包质量命中清零、三个美术样板落地、VSIX 自包含打包，golden 94 条基线已刷新）。
- **下一步**：评估 v1.0 发布范围（示例项目、`vsix` 分发、文档站）；把 `--strict` 接入参考包 CI 门禁；把 M8 的三样板手法推开到其余 prop/tile/hero 帧（UI 皮肤、tile 变体系统、VFX ease-out/additive、9-slice 与帧标签导出）。
- **遗留项**：
  - Unix CI 只做 build/smoke（NullBackend），像素 golden 仍由 Windows 作业维护。
  - `hero` 的走路由 4 方向 × 10 帧组成，8 方向需要改 manifest 的 `directions` 参数（模板已支持，参考包未用满）。

相关文档：
- 格式与接口契约：[`docs/PROJECT_FORMAT.md`](./PROJECT_FORMAT.md)
- 导出与引擎导入：[`docs/EXPORTS.md`](./EXPORTS.md)
- 参考资产包与评审标准：[`docs/REFERENCE_PACK.md`](./REFERENCE_PACK.md)
- 内置模板库（参数/令牌/实现约定）：[`docs/TEMPLATES.md`](./TEMPLATES.md)
- JSON Schema 与示例：[`schemas/README.md`](../schemas/README.md)
- 编辑器协议：[`docs/EDITOR_PROTOCOL.md`](./EDITOR_PROTOCOL.md)
