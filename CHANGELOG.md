# 版本 0.4.0 - 项目资产管线、质量门禁与美术精修

**日期**: 2026-12-23
**范围**: M0–M8。把 PML 从「单文件代码到图片」扩到「manifest 驱动的游戏素材批量生产」：项目模型与构建管线、风格令牌、8 个内置模板、规则引擎与 golden 回归、图集与引擎导出、Agent 目录接口、真并行 worker、参考资产包质量清零、美术精修样板，以及自包含 VSIX 分发。

## 详细变更

- 源码范围（`SourceSpan`）：词法/语法记录 1-based 半开区间 `[start, end)`；宏生成节点映射到调用处、实参保留原位置；图形对象携带产生它的表达式范围
- 编辑器协议 `pml.editor/1`：`PMLRuntime::execute_document()`、CLI `--json --scene`、MCP `inspect_pml`，输出诊断、场景节点树、composition/layer 树与 timeline 摘要
- CLI 新增 `--stdin --filename PATH`：未保存缓冲区使用真实逻辑路径执行，import/源码范围/诊断/相对输出均按真实路径解析
- VSCode 扩展改用 `--stdin --json --scene -o <temp>`：去掉临时 `source.pml`，诊断使用完整起止范围并按 `filename` 归属到主文件或导入文件，输出直接使用返回的绝对路径
- VSCode 预览联动：点击预览节点/大纲项按 `source` 范围跳转源码（支持导入文件），编辑器光标/选区反向高亮对应节点；新增 Scene/Composition 大纲与节点属性检查器（shape/fill/stroke/transform/params 等）
- 新增 `docs/EDITOR_PROTOCOL.md`；测试增至 521 项（debug 全量通过）
- VSCode 预览显示优化：固定视口居中与「适应窗口」默认缩放（不放大超过 100%）、按原始尺寸渲染避免二次缩放模糊、Ctrl+滚轮光标处缩放、拖拽平移、双击适应、缩放提示与尺寸读数；实时渲染保留缩放/选中/侧栏滚动并原地更新；缩略图完整显示（contain）与尺寸标签；新增 `pml.preview.imageRendering`（smooth/pixelated）与 `pml.preview.background`（checker/theme/white/black）设置及工具栏平滑/像素切换
- M0 项目契约：新增 `docs/PROJECT_FORMAT.md`（`pml.project/1`、`pml.style/1`、`pml.template/1`、`pml.atlas/1`、`pml.assets/1`、CLI/MCP 接口与非目标）与 `schemas/` JSON Schema 及示例；新增 `docs/REFERENCE_PACK.md` 参考资产包范围、三个垂直样板目标与质量评审标准，并在 `examples/agent-pack/` 提供目标清单与三套风格包
- M1 风格令牌引擎：`pml_sprites` 新增 `style_pack`（`pml.style/1` 校验、`extends` 链与叶级继承、锁并集、`styleOverrides` 校验与锁定、内置 `cel`/`pixel`/`flat` 基础令牌树、遗留 `StyleDescriptor`/`Palette` 投影）与 `style_lint`（调色板外颜色、`maxColors`、硬编码颜色扫描）；新增 `style-token`/`palette-role`/`palette-ramp`/`style-name`/`asset-id`/`asset-seed`/`asset-rand`/`asset-rand-int` 及辅助 `load-style-pack`/`use-style-pack` builtin；`PMLContext` 增加资产/风格绑定与 FNV-1a 盐值确定性随机流；新增 20 项单测（含参考风格包与令牌切换渲染传播），全套 541 项测试通过
- M2 项目模型与构建管线 v1：新增 `pml_project` 静态库（manifest/模板/参数校验、隔离 runtime 模板与 source 执行、SHA-256 输出哈希、`.cache/ledger.json` 缓存与原子 staging 发布、`pml.assets/1` 报告、`_sheets` 通用 atlas/`pml.atlas/1`/Aseprite 导出、`_preview/contact-<family>.png` 联系表、`init` 脚手架）；新增内置模板 `stdlib/assets/`（`icon.item`、`prop.object`、`tile.terrain`、`ui.panel`、`ui.button`、`ui.slot`、`character.hero`、`vfx.fx`）与 `(asset-width)`/`(asset-height)`、`PMLRuntime::evaluate_raw`、`RenderBackend::read_pixels`（Skia 实现）；CLI 新增 `pml project build/validate/describe/preview/inspect/init`；MCP 新增 `describe_project`/`validate_project`/`build_project`；新增 `tests/test_project.cpp`（6 项）与 MCP 项目工具测试，参考资产包 41 资产全量构建/缓存命中/图集/联系表验证通过，全套 ctest 548 项通过
- M3 精品模板库 v1 与参考资产包视觉打磨：8 个内置模板（`icon.item`、`prop.object`、`tile.terrain`、`ui.panel`、`ui.button`、`ui.slot`、`character.hero`、`vfx.fx`）全部重写为矢量精品质感（SVG 路径 + 分段色阶 + 高光/暗角），描述符升级到 `0.2.0`；`stdlib/assets/common.pml` 新增 `rr`/`ui-radius`/`outline-px`/`ramp`/`nothing` 等共享 helper；联系表布局重写（表头、卡片描边、文本自适应宽度、`tiles` 家族 3×3 平铺预览、动画输出渲染中间帧）；`style_lint` 容忍调色板混色的抗锯齿像素并聚合为单条 warning、`maxColors` 排除混色；`RenderBackend::set_anti_alias` 接入 Skia，`shape.antiAlias` 真正生效（`dungeon-pixel` 硬边像素风）；新增 `docs/TEMPLATES.md` 模板库文档与 `docs/REFERENCE_PACK.md` §8 M3 评审记录；`tests/test_project.cpp` 夹具改为冷启动（清除 `dist`）；参考包 41 资产全量构建 `success=true`（0 error / 86 条聚合 AA warning），全套 ctest 548 项通过
- M4 校验引擎与质量闭环：新增 `pml::project` 规则引擎 `rules.{h,cpp}`（`image.coverage|grounding|seam|anti_alias`、`animation.duration|duplicate|loop|jitter`、`metadata.pivot|collision|frame_name|frame_size`，诊断 `code == rule` 并带修复 hint，可按组关闭/调阈值）；新增 golden 基线 `baseline.{h,cpp}`（`<out>/.baseline/manifest.json`，`pml.baseline/1`，`golden.drift|new|stale|baseline.invalid`）；`ProjectBuildOptions` 增加 `rules`/`golden`/`dry_run`，`pml.assets/1` 报告新增 `report.golden`；CLI 新增 `--golden off|check|update`、`pml project baseline`、`pml project validate --rendered`（dry-run 渲染 + 规则 + golden，发布前丢弃 staging）；MCP `validate_project` 支持 `render`+`golden`、`build_project` 支持 `golden`、新增 `get_contact_sheet`；预览新增 `_preview/strip-<family>.png` 动画条带（每帧带索引，长序列自动 1x）；新增 `tests/test_rules.cpp`（19 项）与 `ProjectTest.GoldenBaselineUpdateAndDriftDetection`、MCP 渲染态校验测试；参考包 41 资产构建仍为 0 error，规则首跑发现 props 落地偏差/hero 重复帧与循环缝/heal 循环缝，记录于 `docs/REFERENCE_PACK.md` §9；全套 ctest 569 项通过
- M5 Agent 体验与批量性能：新增目录类 API `project_list_styles`/`project_describe_style`/`project_list_templates`/`project_describe_template`（`pml.styles/1`、`pml.style.describe/1`、`pml.templates/1`、`pml.template.describe/1`）与对应 MCP 工具 `list_styles`/`describe_style`/`list_templates`/`describe_template`/`inspect_asset`（工具总数 15）；`build_project`/`validate_project` 默认返回 `pml.build.summary/1`（`counts`/`groups`/`hints`/`previews`/`timing`），`details: true` 才返回完整 `pml.assets/1`/`pml.validate/1`；manifest 新增 `limits{maxAssets,maxPixels,maxFrames}`（加载期 `project.quota.exceeded`）与输出模式越界校验（`project.path.invalid`）；性能方面有效风格包按 `(style, overrides)` 预解析一次（冷构建 19.3s → 7.1s）、全缓存复用 `_preview` 图（热构建 1.95s → 1.37s）、`report.timing.phases` 与每资产 `durationMs`；`pml_bench` 增加 `project-cold/warm-icons`、`project-cold/warm-pack` 基准，数值与复现步骤见 `docs/PERFORMANCE.md`；渲染抗锯齿开关由进程级改为 `thread_local`（并发正确性修复）；`--jobs` 实测后仍串行执行并给出 `project.jobs.sequential` 信息诊断（整包多线程崩溃待审计）；测试新增 9 项（配额/路径/`--jobs`、MCP 目录工具与摘要分层），全量 ctest 578 项通过
- M6 导出生态与跨平台发布：新增 `src/pml/project/exporters.{h,cpp}`（`ExportFrame`/`ExportAnimation`/`ExportSheet` + `write_texturepacker_json()` + `write_godot_spriteframes()`）；`pml.atlas/1` 帧补 `collision`/`tags`，Aseprite JSON 补 `meta.layers` 与逐帧 `rotated`/`trimmed`；`exports` 扩到 `png`/`aseprite`/`atlas`/`contact-sheet`/`godot`/`texturepacker`，构建时按需写 `_sheets/<atlas>.texturepacker.json`（纹理键 `<asset>/<frame>`、`meta.animations` 同名引用）与 `_sheets/<atlas>.godot.tres`（Godot 4 SpriteFrames，每帧 `AtlasTexture`，`duration = ms/1000*fps`）；新增 `docs/EXPORTS.md`（产物矩阵、元数据分工、Godot/Unity/Phaser 导入、CI 说明、FAQ）与 `PROJECT_FORMAT.md` §5.1–§5.3；新增 `.github/workflows/ci.yml`（Windows 全量 `ctest` + 参考包构建/渲染校验；Ubuntu/macOS `PML_BUILD_SKIA=OFF` build + CLI smoke）；VSCode 扩展 0.3.0 增加 PML 资产项目视图（按 family 分组、built/cached/failed 状态）与 Build/Validate/Open Output/Refresh 命令；测试新增 2 项导出适配器用例，全量 ctest 580 项通过
- M7 并发渲染审计：`--jobs N` 从「入口保留、内部串行」改为真正的 worker 池（`std::atomic` 任务队列 + 每 worker 独立 `PMLRuntime` 与独立 backend，backend 创建失败降级串行并给出 `project.jobs.fallback`，worker 异常转为该资产的 `render.error` 而非 abort；ledger 读路径改为只读快照）。定位并修复两处共享状态缺陷：① 字节码 VM 尾调用复用帧时先释放旧 chunk、随后仍读取其 `call_site`（use-after-free）；② `register_special_form()` 每次注册都 bump 全局 generation，而每个 `PMLRuntime` 构造都会重复注册模块 special form，导致别的线程已缓存的 chunk 全部失效、正在递归执行的 chunk 被提前释放——现改为「同名 + 同一函数目标 + 已 overridden」时直接返回。另加不变量：VM 根帧持有 `shared_ptr<BytecodeChunk>`（新增 `get_compiled_chunk_owned()` / `run_bytecode(shared_ptr, env)`）。修复后 `--jobs 4 --no-cache` 连跑 100+ 次参考包全绿（`golden matched=94 changed=0`），冷构建 jobs 阶段 6400 ms → 4565 ms（2 线程）；测试替换为 `ProjectTest.JobsRunWorkersInParallelAndMatchSerialOutput`，全量 ctest 580 项通过
- M7 参考包质量项清零：`pml project validate --rendered` 首跑遗留的 10 条真实命中全部关闭。① `prop/object.pml` 改为按 art box 等比适配（`fit-scale`/`place-box`）并把最低设计像素锚在画布底部上方 1px，投影改用输出像素坐标，六个道具（barrel/crate/chest×2/torch/bush/rock）落地偏差从 8–15px 降到 ≤1px；② `character/hero.pml` 的走路姿态原本纯由 `sin(phase)` 驱动，而 sin 关于 90°/270° 镜像对称，导致 60°/120° 与 240°/300° 各产生一对像素完全相同的关键帧——`leg` 增加 `4 * max(0, ±cos phase)` 抬脚量，镜像两侧符号相反，8 对重复帧全部消除；③ `vfx/fx.pml` 的 heal 改用周期相位 `fi/frames`，循环接缝只推进一帧，符合模板的 `loop: true`；④ `animation.loop` 规则改为按同 `state`+`direction` 的连续帧段量测，接缝与该段步进中位数×3 比较（`loop_diff_ratio` 仍为绝对下限），无多帧段时回退首末帧硬比较——跨方向比较不再产生噪声，闭合成环的动画不再误报；⑤ 新增约束豁免：`pivot.y == 1` 的资产底边不受 `constraints.margin` 约束（基线即画布底边，与 `image.grounding` 互为矛盾），左右与上边仍强制。新增 3 条循环缝单测（跨方向、对称环、单帧离群），golden 基线刷新为 94 条，参考包 `--no-cache` 构建 `success=true`、`golden matched=94 changed=0 missing=0`，仅剩 86 条 `style.check.palette` AA 聚合 warning；全量 ctest 583 项通过

- M8 美术精修样板与 VSIX 自包含打包：① `stdlib/assets/prop/object.pml` 的 barrel 改纵向三段渐变柱体与铁箍（`linear-gradient` + `steel-hi` 高光线），描边按材质分色（`wood-dark`/`steel-dark`），新增顶部沿口弧光、底部 AO 暗带与脚边接触阴影；② `stdlib/assets/tile/terrain.pml` 的 `draw-grass` 由均匀随机改为聚簇分布（`ci = modulo i clusters`、双随机求和的三角分布偏移、每簇 `sc/rot/mir` 变换），新增细草叶层与随机化斑块，花下加同色底衬隔离 AA 边缘——未隔离时花朵与草叶/斑块的重叠边缘会混出调色板两色连线之外的 `#bfd482`，`paletteOnly` 直接报 error，减少细叶数量无效；③ `stdlib/assets/character/hero.pml` 的走路改用保号缓动 `1.35·s/(0.35+|s|)` 与 `pow(max(0,cos),1.4)` 抬脚（幅度 4.5），消除匀速正弦的滑步感。参考包 `--no-cache` 构建 0 error、`validate --rendered` 无 grounding/margin/loop/duplicate 回退，golden 基线刷新为 94 条（`matched=94 changed=0 missing=0`），仅剩 86 条 AA 聚合 warning，`ctest` 583/583
- M8 扩展打包：`src/pml/project/project.cpp` 的 `stdlib_assets_dir()` 改为搜索链（`PML_STDLIB_DIR` → 可执行文件同级 `stdlib/assets` → `../`/`../../` 仓库布局 → 编译期路径 → CWD），打包出去的 `pml.exe` 不再依赖开发者机器的源码绝对路径；新增 `tools/prepare-vsix.ps1`（Release 构建 → 拷 `pml.exe` + 3 个 MSVC 运行库（缺失回落 `System32`）→ 刷新 `pml-vscode/pml-bin/stdlib` 与 `schemas/` → `tsc` → `vsce package` → 归档内容校验），产出 `pml-vscode-0.3.0.vsix`（2.94 MB / 63 项，含 29 个 stdlib 文件）；`package.json` 新增 `contributes.jsonValidation` 绑定 5 个 schema，`README-PACKAGING.md` 重写并删除已不存在的 `copy-pml-bin.ps1` 说明；把 `pml-bin` 复制到临时目录、无 `PML_STDLIB_DIR` 且 CWD 为临时目录时 `project build --filter props/barrel` 成功，删掉副本模板后立即报 `project.template.unknown`，验证解析走的是可执行文件同级 stdlib

# 版本 0.3.0 - 性能优化、正确性修复与输出路径统一

## 📋 版本控制
**版本**: 0.3.0  
**日期**: 2026-12-22  
**作者**: wvfp  
**目的**: 发布 PML 0.3.0，包含解释器/渲染优化、正确性修复、工程化与输出路径统一

## ✨ 主要变更

### 正确性与资源安全
- 修复 `define`/`lambda` 函数体跨 `execute()` 悬垂（函数体统一逃逸到堆）
- 统一 `gensym` 与宏卫生重命名符号计数；解析整数/浮点溢出转为语法错误
- `macroexpand` 真正展开宏（支持 quoted 形式）；`assert` 支持自定义消息
- Skia shader/preshader 缓存改为有界 LRU（容量 256），动画逐帧释放 shader handle
- GIF 导出改为流式逐帧写出，移除整份 RGBA 帧副本；错误路径返回 `Result`
- 完整用户调用栈：树路径与字节码 VM 均记录过程名/调用点

### 状态模型与架构一致性
- runtime 隔离：模块加载器、SourceManager、CallStack 均落入当前 `PMLContext`/线程局部兜底
- 模块导入路径以导入文件目录优先于 CWD；watch 模式支持依赖传递失效
- 统一错误 JSON 序列化（`error_to_dict`/`error_from_dict`）与错误模型
- REPL 改为调用 `PMLRuntime::execute_interactive()`，stdlib 加载下沉到 runtime
- 明确运行时单线程契约，新增多线程独立 runtime 并发测试

### 性能优化
- 消除 head 双重查找、复用 varref 缓存；内建特殊形式改为 interned id 分派
- 顶层宏前移展开；循环环境复用（未捕获闭包时）
- `GraphicObject::Params` 写时复制与 `GraphicChildren` 结构共享（持久化场景图）
- 真正实现 Symbol interning（interned 符号按 id 比较）
- 新增字节码 VM（`src/pml/evaluator/bytecode.*`），热点路径编译为原生 opcode，保留整表回退
- 预置微基准优化幅度：call-loop 约 -27%、env-loop 约 -35%、macro-expand 约 -78%、kwargs 约 -28%、scene-graph 约 -40%、draw-text 约 -18%（debug，3 次取最小）

### 渲染与输出路径
- 后端能力协商：`backend-capabilities`、`backend-supports?`，渲染入口统一经 `negotiate`/`find_best` 预检
- 修复 `BackendRegistry` 能力位截断（`uint8_t` → 完整掩码计分）
- 输出路径统一解析（`src/pml/graphics/output_path.*`）：
  - 相对输出文件名无 `-o` → 源文件所在目录；`-o` 保留子目录并拒绝 `..` 逃逸
  - 绝对路径始终按原样使用；相对 `-o` 以 CWD 解析
  - 所有渲染入口（render/render-set/render-spritesheet/render-animation/composition）自动创建父目录
  - composition 内建支持 `-o` 并避免 CLI 重复自动渲染

### 工程化与文档
- 版本号唯一来源 `CMakeLists.txt`（`0.3.0`），新增 `src/pml/core/version.h`（`pml::kVersion`）
- 测试：`ctest --preset debug` **496/496 通过**；`ctest --preset asan` **483 项中 6 项跳过、0 失败**（ASan 纳入 CLI/MCP）
- 新增 `tests/test_mcp.cpp`、`tests/test_cli.cpp`、`tests/test_output_paths.cpp` 等补盲测试
- 第三方依赖固定完整 commit SHA / URL SHA256；移除失效 gitlink，忽略本地 `third_party/*` 与 worktree
- 清理死代码：移除 `special_forms.cpp` 与 CLI 无效 `--gif` 选项
- MCP 健壮性：`Content-Length` 严格解析（拒绝溢出/超限）、畸形 JSON 返回 `-32603`、`render_sprite` 返回真实宽高
- 新增 `docs/OPTIMIZATION_PLAN.md` 记录阶段 0-5 实施与验证；README/参考文档同步更新

### 发布产物
- `pml-v0.3.0-win64.exe`（Windows x64，含 Skia/GIF 支持）

---

# 版本 0.2.1 - PML VSCode扩展发布

## 📋 版本控制
**版本**: 0.2.1  
**日期**: 2026-07-08  
**作者**: wvfp  
**目的**: 发布包含更新PML二进制的VSCode扩展，提供完整的UTF-8支持

## 📝 修改摘要

### 文件变更
- `package.json` - 扩展版本从0.2.0更新到0.2.1
- `pml-vscode/pml-bin/pml.exe` - 从13.01MB更新 (包含完全UTF-8支持)
- `pml-vscode/README-EXTENSION.md` - 扩展文档
- `pml-vscode/README-PACKAGING.md` - 打包指南

### 核心变更
1. **版本升级**: 扩展版本从0.2.0更新到0.2.1
2. **PML二进制更新**: 部署新的13.01MB pml.exe，包含完整的UTF-8支持
3. **文档补充**: 添加扩展使用文档和打包指南

## 🔧 技术变更

### Unicode支持改进
- **源**: 新的pml.exe包含来自以下关键提交的UTF-8支持:
  - `3909e8b fix(unicode): add full UTF-8 support (skia text + lexer + string builtins)`
  - `1a25ec4 docs(examples): add Unicode rendering examples and refresh text preview`

- **影响**: 
  - Skia后端现在完全支持Unicode文本渲染
  - 改进了词法分析器对Unicode字符串的处理
  - 新增了Unicode字符串内置函数
  - 更新了示例文档以展示Unicode功能

### 二进制大小变化
- **新版本**: 13.01 MB
- **旧版本**: 4.91 MB  
- **增长率**: ~2.65x（主要由Unicode支持和示例改进引起）

## 📦 扩展功能

### 基本功能
- 侧边预览 `.pml` 文件
- 实时渲染（支持按键自动渲染）
- 缩放和平移控制
- 渲染历史快照导航
- 可配置的pml.exe二进制路径
- 语法高亮显示
- 代码补全

### PML语言支持
- **形状**: 圆、矩形、椭圆、线、多边形、路径、文字、图片
- **画布**: 多画布、精灵画布、组、变换
- **颜色与样式**: RGB/RGBA、渐变、填充/描边、描边对齐、透明度、混合模式
- **粗糙样式**: 手绘渲染（Rough.js算法）、噪声填充、随机种子
- **图层**: 图层、组、复合、混合模式、阴影/发光
- **滤镜**: 颜色调整、曲线、色度、后冲、白平衡
- **Shader**: SkSL shaders、多纹理绑定、细分噪声、域扭曲
- **3D图形**: 立方体、球体、圆锥体、平面、3D变换、透视/正交相机
- **动画**: 时间线、插值、并行/序列、逐帧控制

### 配置选项
| 设置 | 描述 |
|---------|-------------|
| `pml.preview.autoRender` | `"live"`（每个按键渲染）或 `"manual"`（仅在保存时渲染） |
| `pml.binaryPath` | 自定义pml.exe路径。留空则使用捆绑的二进制。重启窗口后更改。 |

## 🛠️ 构建说明

### 先决条件
- Windows环境
- Visual Studio Code 1.85+
- Skia后端用于渲染（捆绑在二进制中）

### 开发构建
```bash
# 配置 (使用Visual Studio 18 2026生成器)
cmake --preset debug

# 构建
cmake --build --preset debug

# 运行所有测试
ctest --preset debug

# 运行特定测试二进制 (最快迭代)
./build/debug/tests/Debug/pml-tests.exe
```

### 扩展打包
```bash
# 复制最新的 pml.exe 到 pml-bin 目录
cp "build/debug/src/pml/cli/Debug/pml.exe" "pml-vscode/pml-bin/pml.exe"

# 确保 pml-vscode/package.json 版本已更新为 0.2.1

# 编译 TypeScript
cd pml-vscode
npm run compile

# 创建扩展包
vsce package
```

## 🚀 GitHub发布

### 发布流程
1. **标签**: 使用版本号 (v0.2.1) 打标签
2. **上传**: 上传生成的 `*.vsix` 文件到发布
3. **更新**: 更新发布说明（记录变更）

### 当前提交
```bash
# 添加所有变更
cd G:\Project\PML
git add pml-vscode/package.json
# 如果需要确认更改，还需要:
git add pml-vscode/pml-bin/pml.exe

# 提交变更
git commit -m "feat(vscode): bump extension to 0.2.1 with updated pml.exe (v0.3.0 Unicode fixes)"

# 推送到远程仓库
git push origin dev-cpp
```

## 📋 Git状态

### 变更跟踪
```
modified:   pml-vscode/package.json
modified:   pml-vscode/pml-bin/pml.exe
added:      pml-vscode/README-EXTENSION.md
added:      pml-vscode/README-PACKAGING.md
added:      pml-vscode/compile-script.js
```

### 修改摘要
- `package.json`: 版本更新为0.2.1，script使用npx
- `pml-bin/pml.exe`: 更新为包含Unicode支持的v0.3.0版本 (13.01MB)
- 新增文档文件：扩展文档和打包指南

## ✅ 验证检查

### 前置条件已满足
- [x] PML二进制已更新为v0.3.0 (包含UTF-8支持)
- [x] 扩展版本已更新为0.2.1
- [x] TypeScript脚本更新为使用npx
- [x] 文档已创建

### 下一步骤
1. **类型检查**: `cd pml-vscode && npx tsc --noEmit`
2. **编译**: `cd pml-vscode && npx tsc -p ./tsconfig.json`
3. **打包**: `cd pml-vscode && vsce package`
4. **发布**: 创建GitHub Release v0.2.1

## 🎯 发布目标

发布目标是更新VSCode扩展，使其使用最新的PML二进制，提供:
- 完整的Unicode 8 UTF-8支持
- 改进的Skia文本渲染
- 增强的词法分析器
- 更新的示例文档

这将使用户能够使用最新的PML功能进行图形创作，包括Unicode文本渲染。
