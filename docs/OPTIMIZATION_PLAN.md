# PML 优化与设计升级计划

> 状态：执行中　|　基于：2026-07 代码快照（约 4.5 万行，398 个测试）
> 本文是 `docs/OPTIMIZATION_PLAN.md`，由项目体检结果整理而成，随实施进度更新。

## 一、目标与原则

**目标**：在保持语言语义与现有测试通过的前提下，依次消除正确性问题、统一状态模型、提升解释器与渲染性能，并补齐工程化门槛。

**原则**：

- 先建立安全网（测试 + sanitizer），再动核心代码。
- 每阶段可独立验收、可回滚，避免大爆炸式重构。
- 行为变更必须有测试覆盖；性能变更必须有基准对比。
- 优先修复「确定有证据」的问题；运行时推测项先复现再修。

## 二、现状摘要（体检结论）

架构主线（`core → frontend → evaluator → … → api` + RAII 的 `PMLContext`/`Arena`）是现代化的。技术债集中在四处：

1. **内存所有权不一致**——`define`/`lambda` 函数体未逃逸 arena，跨 `execute()` 悬垂（宏已正确处理）。
2. **全局单例兜底破坏 runtime 隔离**——进程级 `static` 模块加载器 / SourceManager / `default_context`。
3. **热路径重复查找与分配**——head 名字双重哈希、宏反复展开、逐参数/逐迭代建 `Environment`。
4. **工程化缺失**——无 `testPresets` / sanitizer、警告全局关闭、依赖无锁文件、死代码与文档漂移。

完整发现清单见文末附录。

## 三、分阶段路线图

### 阶段 0：建立安全网（前置）

- [x] 补 `testPresets`，让 `ctest --preset debug` 可用
- [x] 新增 `asan` 配置（核心库，禁用 Skia/GIF），用于复现 arena UAF
- [x] 修复 `debug-linux` 预设误指 release Skia 路径
- [x] 新增 `PML_FETCH_THIRD_PARTY=OFF` 开关，支持本地依赖完全离线配置
- [x] 修复 `PML_BUILD_SKIA=OFF` 时 `pml_layer` 仍编译 `blend_mode_skia.cpp`、`api` 仍编译 `texture_cache.cpp` 的缺陷（后者移入 Skia backend target）
- [x] 解决 poly2tri 依赖缺失：从 Gitee 镜像恢复源码；修正顶层检测路径（原路径少一层，导致每次都误触发网络克隆）
- [x] 修复 MSVC 缓存失效：清掉旧缓存后用真实工具集 14.52.37025 重新配置
- [x] `asan` 预设改用 MSVC `/fsanitize=address`（Clang 20 不满足 MSVC STL 的 Clang 22+ 要求；MinGW 无 ASan 库）
  - 预编译 Skia 无 ASan 插桩，链接报 LNK2038 → ASan 构建禁用 Skia
  - ASan DLL 由 CMake 动态推导路径并复制到测试 exe 同目录（避免 CMake 分号破坏 PATH）
  - 3 个 shader-only 测试在无 Skia 时 `GTEST_SKIP`
- [x] **基线**：`ctest --preset debug` = 417/417 通过（初始 402/402）；`ctest --preset asan` = 407 通过 + 3 跳过、0 失败（阶段 2 完成后 debug = 427/427，asan = 420 项 3 跳过、0 失败）
- [ ] `/W0` 改为分级警告：first-party `/W4`，第三方保持 `/W0`（需谨慎隔离）
- [ ] 建立最小性能基准集

**验收**：sanitizer 全绿；有可重复的基线测试报告与基准数据。✅（基线已建立）

### 阶段 1：P0 正确性与资源安全

1. **函数体逃逸**（已实施）：`define`/`lambda` 的 body 统一 `clone_expr_to_heap`，对齐 `defmacro`。改动点 `evaluator.cpp:83` 的 `make_body_from_vector`。
   - **验证**：用独立程序模拟两次 `execute()`（跨 `ArenaScope` reset），旧代码直接 segment fault（exit 139），修复后单表达式体/`begin` 多表达式体/lambda 三种场景全部 PASS；`PMLRuntimeTest.FunctionBodySurvivesArenaReset` 通过。
2. **回归测试**（已实施）：跨 `execute()` 调用复合函数体。
3. Arena 析构：经核实，arena 对象通过 `allocate_shared` 在 arena 内分配 control block，随 AST 局部变量析构，**不是**当前主要泄漏源；贸然给 `reset()` 加析构遍历会 double-free。此项从"必改"降级为"需专项验证"。
4. **Symbol 身份**（部分实施）：`types.h` 的 `Symbol::operator==` 在双方都有 id 时同时校验 id 与 name；新增 `next_gensym_id()` 统一 `(gensym)` 与宏卫生重命名的计数器（此前各自从 0 起，id 碰撞会令不同符号判等）。
   - **验证**：`Gensym.SharesCounterWithHygienicRenaming`、`Gensym.DifferentNamesWithSameIdAreNotEqual`；回退修复后两者均失败。
   - 真正的全局 interning 表仍留在阶段 4。
5. **解析健壮性**（已实施）：`parse_atom()` 的 `stoll`/`stod` 捕获 `out_of_range`/`invalid_argument` 并转为语法错误；`#()` 的 `%n` 占位符改用 `from_chars` 并限制 1..256。
   - **验证**：`Parser.IntegerLiteralOverflowReportsError`、`Parser.FloatLiteralOverflowReportsError`、`Parser.FnLitOutOfRangePlaceholderReportsError`；回退后全部失败。
6. **渲染资源**（已实施）：
   - `SkiaBackend` 的 `shader_cache_` / `preshader_cache_` 改为有界 LRU（`kShaderCacheCapacity` / `kPreshaderCacheCapacity` = 256），`compile_shader` 按源码缓存复用（相同源码返回同一 handle）；新增 `RenderBackend::release_shader()` 显式释放。
   - 动画着色器 uniform 动画每帧生成的新 handle 现在会被正确更新（支持上一帧烘焙 handle）并及时释放，不再无界累积；帧渲染失败时也会恢复 canvas 对象。
   - GIF 导出新增流式 `GifWriter`，`SkiaBackend::save_animation` 使用单个可复用 RGBA 缓冲逐帧量化写出，移除了与原帧画面同时驻留的整份 `rgba_frames` 副本；`export_gif` 复用同一实现。
   - **验证**：`ShaderCache.*`（5 项：源码复用、容量淘汰、LRU touch、release 编译句柄/preshader）对照实验回退后 5/5 失败；`GifWriter.StreamingMatchesBulkExport` 校验流式与批量输出字节一致。
7. **`macroexpand` 与 `assert`**（已实施）：`eval_macroexpand` 用 `Expander` 真正展开宏并支持 quoted 形式；`eval_assert` 支持可选消息参数（求值后作为错误信息），删除 `builtins_io.cpp` 中不可达的重复 `assert` 注册。
   - **验证**：`Macroexpand.ExpandsMacroCall`、`Macroexpand.AcceptsQuotedForm`、`Assert.FalseAssertionUsesCustomMessage`；回退后全部失败。

**验收**：ASan 回归测试通过；各 P0 有针对性用例。

### 阶段 2：状态管理与架构一致性

- [x] `get_global_loader()` 优先用 `ctx_.module_loader`（fallback 仅保留给无 context 的独立测试）
  - 验证：`ModuleLoadersAreIsolated` 对照实验——回退后失败（模块缓存跨 runtime 泄漏），修复后通过。
- [x] 修正 `CallStack::clear` 顺序（先激活 context 再 clear，api.cpp 与 repl.cpp）
- [x] `PMLRuntime::reset()` 加 `PMLContextScope`，避免组件注册写入错误 context
- [x] `PMLContext::reset()` 补 `component_registry` 重置（惰性重建 + 重注册）
- [x] `output_files` 每次 `execute()` 清零（不再累积历史输出）
  - 验证：`ExecuteClearsStaleOutputFiles` 通过。
- [x] 模块导入路径改为「导入文件目录优先于 CWD」（兑现文档语义）
  - 验证：`ModuleResolution.ImporterDirectoryBeatsCwd` 对照实验——回退后失败，修复后通过。
- [x] watch 模式模块缓存失效（mtime 检查 + 传递失效 + env 旧定义清理）
  - `ModuleLoader` 缓存项记录文件 mtime 与直接依赖；`invalidate_changed()` 按 mtime 找出失效模块并计算依赖闭包后从缓存移除，重载时由 `do_load` 创建全新模块环境，旧导出/旧定义不会残留。CLI watch 三个平台分支在每次重跑前调用。
  - 验证：`ModuleReload.UnchangedModuleStaysCached`、`ChangedModuleReloadsIntoFreshEnv`（含旧导出消失）、`TransitiveDependentsAreInvalidated`；临时回退后后两者失败。
- [x] 移除/显式化 `PMLContext::default_context`；统一三套 SourceManager
  - `PMLContext::fallback()` 显式暴露 thread-local 兜底上下文，`current()` 不再隐藏进程级 static；SourceManager 统一经 `PMLContext` 解析（`get_global_source_manager()`），删除 CLI `g_source_manager` 与 REPL 私有 `g_repl_source_manager`；`execute()`/`validate()` 主动把源码写入当前上下文 SourceManager，`main()` 全程激活 runtime context；`PMLRuntime::validate()` 补齐 context/arena scope。
- [x] 统一错误序列化（合并 `api.cpp` 与 `cli_errors.cpp`）
  - 以 `pml_api` 的 `error_to_dict()` 为唯一 JSON 模型，新增反向函数 `error_from_dict()`（兼容平铺与旧嵌套 `location`，递归恢复 `call_stack`/`details`）和 `error_code_from_string()`；`cli_errors.cpp`、check 模式均复用该模型，删除遗留 `error_to_json(int, type, message)` 重载及手工反向解析，并修复嵌套明细中 `PMLAssertionError` 等类型丢失。
  - 验证：`ErrorSerialization.*`（错误码全量往返、完整字段往返、旧嵌套格式、运行时错误往返）；临时回退 details 解析后往返测试失败。
- [x] REPL 改为调用 `PMLRuntime::execute()`；stdlib 加载下沉到 runtime
  - 新增 `PMLRuntime::execute_interactive()` 与 `execute()` 共用 `execute_impl()`（同一 pipeline/context/arena/source 缓存）；REPL 删除手写 lex/parse/expand/eval 循环与私有状态，经 `execute_interactive()` 逐表达式求值并在错误后继续。
  - `load_embedded_stdlib()` 移入 `PMLRuntime` 构造与 `reset()`（`init_global_env()`），CLI 不再各自加载 stdlib。
  - 验证：`PMLRuntimeInteractive.ReportsValuesAndContinuesAfterEvalError`、`StdlibLoad.*`（测试改为不显式加载）、`StdlibLoad.ResetKeepsStdlibAvailable`；临时回退后相应测试失败。
- [x] 明确 `PMLRuntime` 单线程契约或实现线程安全 + 并发测试
  - `api.h` 明确单实例不可并发，但不同线程上的独立实例可并行的契约；兜底上下文、SourceManager、CallStack、ModuleLoader fallback 全部改为 per-thread/落入 thread-local fallback context。
  - 验证：`PMLRuntimeConcurrency.SeparateRuntimesOnThreads`（4 线程各自创建 runtime 并循环执行定义/调用）。

**验证状态**：`ctest --preset debug` = **427/427 通过**；`ctest --preset asan` = 420 项中 3 项跳过、0 失败；阶段 2 全部条目完成并做了临时回退对照实验。

### 阶段 3：热路径性能优化

- [x] 消除 head 双重查找（`try_lookup` 复用缓存），分派表改用 interned id
  - `Environment::try_lookup` 复用 `varref_cache_`（命中直接 `lookup(VarRef)`，未命中不缓存失败）；`ListExpr` 增加 `head_form_id`/`head_form_generation` 节点缓存，内建特殊形式注册为 interned id 直接下标调用；注册表改为不可变快照 + 原子指针（写锁、读无锁），动态 `register_special_form` 递增 generation 使缓存失效。
  - 验证：`EnvironmentLookup.TryLookupUsesAndInvalidatesVarrefCache`、`EvaluatorDispatch.DynamicSpecialFormRegistrationInvalidatesCache`；临时回退缓存失效/代数检查后两测试分别失败。
- [x] 宏展开缓存或前移；参数绑定/循环复用 `Environment`
  - `execute()` 改为逐个顶层形式 `expand` 后立即求值（模块加载/embedded stdlib 同步改为前移），宏调用在定义后的顶层形式中一次展开；`dotimes`/`for`/`for-comp` 在未被闭包捕获（`use_count()==1`）时复用迭代环境（`reset_local_scope()`），参数绑定改为单个 `Environment` 按序 `define`。
  - 验证：`PMLRuntimeMacroExpansion.TopLevelMacrosExpandBeforeEvaluation`、`LoopEnvironmentReuse.ClosuresCapturePerIterationValue`、`EvaluatorLoops.ReusedIterationEnvironmentDoesNotLeakBodyBindings`、`EvaluatorLambda.OptionalAndKeyDefaultsSeeEarlierParams`；临时回退宏前移后首个测试返回 2 而失败，回退循环闭包捕获检查后 `for-comp` 捕获测试失败。
- [x] `Result` 错误路径统一 `std::move`
  - 全 `src/pml` 289 处 `std::unexpected(X.error())` / `std::move(X.error())` 统一为 `std::unexpected(std::move(X).error())`，避免错误对象被提前拷贝。
- [x] `GraphicObject` 结构共享；`draw_text` 缓存 FontMgr
  - `Params` 内部改为 `shared_ptr<Data>` 写时复制（值语义不变、`GraphicObject` 复制 O(1) 共享约 1.1 KB 参数块，写入/`with_param` 时分离）；`draw_text` 缓存默认 `SkFontMgr` 与解析出的默认 typeface。
  - 验证：`GraphicObjectTest.ParamsUseCopyOnWriteIsolation`（复制共享指针、写入分离、`with_param` 隔离）；临时回退为深拷贝后该测试失败且 scene-graph 基准回升约 5 ms；`PMLBuiltinsSmokeTest.TextRendersWithCachedDefaultFont` 像素校验通过（asan 无 Skia 时按既有约定跳过）。
- [x] kwargs 去重；按需压栈；补齐 `and`/`or` 尾位置
  - 内建 kwarg 调用不重复 flatten/解析：`ParsedKwargs` 直接引用 evaluator 已构建的映射（`apply` 等扁平路径仍按需解析）；Builtin 调用改为仅在失败时向错误附加 `CallFrame`；`and`/`or` 最后操作数透传 `TailCall`，`or` 尾部 falsy 结果归一化为 `#f`。
  - 验证：`KwargsParsing.BuiltinKeywordArgsDirectAndViaApply`、`ErrorSerialization.BuiltinFailureRecordsCallFrameOnDemand`、`EvaluatorAndOr.IdentitiesAndResults`、`EvaluatorAndOr.TailPositionSupportsDeepRecursion`；临时回退按需压栈后错误测试失败，回退 `or` 归一化后加强后的测试失败（结果类型为 0 而非 `#f`）。回退对照实验期间 ASan 还暴露并修复了特殊形式注册表的并发竞争（`PMLRuntimeConcurrency.SeparateRuntimesOnThreads` 曾报 container-overflow）。

**基准**（`pml-bench`，debug，3 次取最小，ms）：

| 工作负载 | 改动前 | 阶段 3 后 | 变化 |
|---|---:|---:|---:|
| call-loop | 87.17 | 64.03 | -27% |
| env-loop | 88.09 | 57.24 | -35% |
| macro-expand | 36.86 | 8.00 | -78% |
| kwargs | 86.40 | 62.02 | -28% |
| scene-graph | 122.79 | 73.36 | -40% |
| draw-text | 17.05 | 13.97 | -18% |

**验证状态**：`ctest --preset debug` = **439/439 通过**；`ctest --preset asan` = **432 项中 4 项跳过（无 Skia 的 shader/文本测试）、0 失败**；阶段 3 全部条目完成并做了临时回退对照实验。

### 阶段 4：战略级设计升级

1. [x] 字节码编译（head→opcode，变量→静态 varref）
   - 新增 `src/pml/evaluator/bytecode.h/.cpp`：编译器将调用、`if`/`begin`/`and`/`or`/`when`/`unless`/`define`/`lambda`/`let`/`let*`/`let-par`/`set!` 编译为原生 opcode（`Const/GetVar/GetLocal/Jump*/Define/Set/EnterScope*/ExitScope/MakeClosure/Call/TailCall/JumpIfMacro/FallbackForm/...`）；其余特殊形式、运行时宏头、被动态覆盖的特殊形式走 `FallbackForm` 整表回退；`let*` 静态槽位 + 词法作用域栈模型；尾调用替换栈顶帧；线程局部 `VMExecState` 复用帧存储。
   - 缓存：heap AST 节点用 `ListExpr::compiled_cache`，arena 节点用 `compiled_arena/epoch/form_generation` 校验并由 `Arena::retain` 保活；`register_special_form` 递增 generation 自动失效；延迟编译（首次树路径、第二次起 VM），`Procedure` 体在 `ensure_procedure_chunk` 编译缓存。
   - 语义保持：`let-par` 在外部环境求值、`(or #f 0)` → `#f`（尾位置 `NormalizeOr`）、宏/关键字参数/`&optional`/`&key`/`&rest`、闭包捕获、动态特殊形式失效、arena reset 复用不悬垂。
   - 验证：`BytecodeCompilation.*`、`BytecodeExecution.SurvivesArenaReuseAcrossPrograms`、`BytecodeSemantics.*`（含 `TailCallsAtDepth100000`）共 10 项；临时强制 `get_compiled_chunk` 返回 nullptr 回退后 `CachesChunkOnListNode` 失败，恢复后通过。
   - 基准（同一会话干净重建 A/B，`pml-bench` debug 5 次取最小，ms）：树路径 call-loop 102.05 / env-loop 93.79 / macro-expand 12.92 / kwargs 96.27 / scene-graph 120.19 / draw-text 26.95；字节码路径 70.09 / 72.04 / 11.66 / 85.42 / 104.33 / 27.43（draw-text 为噪声；阶段 3 记录的绝对数值与当前树基线不同，以同会话 A/B 为准，call-loop -31%、env-loop -23%、kwargs -11%、scene-graph -13%）。
2. [x] 真正实现 Symbol interning
   - `Symbol` 增加 `kInternedBit` / `is_interned()` / 静态 `Symbol::interned()`；进程级 `SymbolInterner`（互斥保护 `name → id` 表）返回高位置位的规范 id；parser 与 `(string->symbol ...)` 均经 intern 表；`operator==` 对 interned 符号退化为整数 id 比较，非 interned 符号保留名字+id 语义。
   - 验证：`SymbolInterning.ReturnsCanonicalIds`、`SymbolInterning.ParserAndStringToSymbolUseInternTable`；临时将 `Symbol::interned` 改回无 id 回退后两项测试均失败（`is_interned()` 为 false），恢复后通过。
3. [x] 持久化场景图（children 用 `shared_ptr` + 结构共享）
   - 新增 `GraphicChildren`（内部 `shared_ptr<const vector<GraphicObject>>`，空时不分配）作为 `GraphicObject::children` 类型；复制 O(1) 共享底层指针；`with_children`/`with_child` 共享未修改子树；写入（`push_back`/`reserve`/`mutable_vector`）经 `detach()` 在 `use_count()>1` 时写时复制；`render_channels_builtins` 使用 `mutable_vector()`。
   - 验证：`GraphicObjectTest.PersistentChildrenStructuralSharing`；临时移除 `detach()` 的 `use_count()>1` 复制回退后测试失败（修改子节点泄漏到原对象），恢复后通过。
4. [x] 渲染管线重构与后端能力协商
   - `BackendRegistry::create_best(required)` 改为在完整 16 位上按能力位数（`capability_score`）计分、同分按原始掩码比较，修复 `uint8_t` 截断丢弃 `Tilemap`/`RenderChannels` 的问题；新增 `find_best(required)` 与 `negotiate(required, operation)`（不满足时返回 `PMLException`，列出缺失能力并提示可满足的已注册后端）。
   - `capabilities.h` 增加唯一能力描述表 `kBackendCapabilities`（10 项，含 `load-image`/`tilemap`/`render-channels`）及 `capability_name`/`capability_from_name`/`has_all_capabilities`/`missing_capabilities_message`；`RenderBackend::supports()` 便捷查询；`backend-capabilities` 改由描述表生成并新增 `(backend-supports? cap)` 内建；Skia 注册与 `info()` 统一使用 `SkiaBackend::kCapabilities`（补齐 `LoadImage`/`Tilemap`/`RenderChannels`）。
   - `render.cpp` 的 `render()`/`render_animation()`/`render_set()`/`render_spritesheet()` 与 `render-channels` 统一经 `negotiate(...)` 预检（静态渲染/RasterCPU，动画/GIF 渲染需 `AnimationGIF` 且在任何时间线状态变更前检查）。
   - 验证：`BackendCapabilities.DescriptorTableCoversAllBits`、`BackendRegistry.*`（4 项，含高位能力计分/能力过滤/协商/注册与 `info()` 一致性）、`BackendBuiltins.CapabilitiesAndSupportsQueryReflectBackendInfo`、`RenderBackendNegotiation.*`（2 项）共 9 项；临时把 `create_best` 改回 `uint8_t` 截断后 `CreateBestCountsHighCapabilityBits` 失败，临时绕过动画 `negotiate` 后 `AnimationRenderRejectsBackendWithoutGifCapability` 失败，均恢复后通过。
5. [x] 单一错误模型（全链路 `Result<T>` + 完整 call_stack）
   - 移除 `src/pml` 中全部业务 `throw`：GIF 导出改为 `GifWriter::open/add_frame/finish` + `export_gif` 全部返回 `Result<void>`/`Result<GifWriter>`（错误为 `PMLException`，`ErrorCode::ResourceError`；Skia `save_animation` 移除 try/catch）；`expand_scalar`/`perturb_polygon` 返回 `Result`（无效参数为 `PMLTypeError`，`perturb-polygon` 内建与 Skia 多边形绘制直接传播错误）；`ComponentRegistry::create` 返回 `Result<Value>`。
   - 完整用户调用栈：`TailCall` 携带过程名/调用点，树路径 `trampoline` 在错误时前置当前过程帧，`apply_function` 绑定失败（如 arity）也附加过程帧；字节码 VM 的 `VMFrame` 记录 `proc_name`/`call_site`（尾调用替换帧、非尾调用压帧），所有错误出口经 `fail()` 将活动帧（外层→内层）前置到已有 `call_stack`，与内建按需帧组合为 `[a, b, c, +]` 顺序。
   - 验证：`GifWriter.*`（5 项，含错误码与消息断言）、`PerturbPolygonTest.DegenerateInputReturnsError`、`ExpandScalarTest.*`（错误路径）、`ComponentRegistryTest.UnknownComponentReturnsError`、`ErrorSerialization.UserProcedureChainRecordsFullCallStack`、`ErrorSerialization.UserProcedureArityErrorIncludesProcedureFrame`、`ErrorModel.PerturbPolygonBuiltinReturnsPmlError`、`CallStackErrors.TreeAndBytecodeUserCallChains`（树路径与字节码缓存路径各执行一次均校验完整链）；临时禁用树/VM 帧收集后两个调用链测试失败（`call_stack.size()` 为 1 而非 4），临时移除 GIF 空帧检查后 `GifWriter.ExportRejectsEmptyFrames` 失败，均恢复后通过。

**基准**（`pml-bench`，debug，5 次取最小，ms，阶段 4 收尾）：call-loop 74.31、env-loop 73.95、macro-expand 12.83、kwargs 84.27、scene-graph 100.93、draw-text 26.53；与 #25 字节码路径同量级，无回退。

**验证状态**：`ctest --preset debug` = **469/469 通过**；`ctest --preset asan` = **459 项中 5 项跳过（无 Skia 的 1 项后端能力测试 + 4 项 shader/文本测试）、0 失败**；阶段 4 全部条目完成并做了临时回退对照实验。

### 阶段 5：工程卫生与文档

1. [x] 清理死代码
   - 删除未被任何 CMake 目标编译的 `src/pml/evaluator/special_forms.cpp`（`with-exception-handler`/`scene` 实际实现位于 `evaluator.cpp`，全仓无引用）。
   - 移除 CLI 无效选项 `--gif`：`main.cpp` 注释/解析分支/help 文本与 `cli_shared.h` 的 `CLIOptions::gif`；移除 `CMakePresets.json` 4 个预设中残留的 `PML_BUILD_CAIRO`；删除 `builtins_helpers.h` 中无调用者的 `make_def`。
   - 验证：`CliTest.RejectsRemovedGifFlag`、`CliTest.HelpReportsVersionAndOmitsRemovedGifOption`；临时恢复 `--gif` 解析分支后 `RejectsRemovedGifFlag` 失败（退出码 0 且无 unknown option 输出），恢复后通过。
2. [x] 版本统一与文档修正
   - 新增 `src/pml/core/version.h`，`pml::kVersion` 取自 `PROJECT_VERSION`（`pml_core` 的 `PML_VERSION` 编译定义，唯一来源 `CMakeLists.txt` 的 `VERSION 0.3.0`）；替换 CLI help、REPL 欢迎语、`render.cpp` 两处 `pml_version` 与 MCP `serverInfo.version` 的 `0.1.0` 残留。
   - README：测试数字更新为 486（中文/英文）；`skeleton/` 标注“源码存在，未注册进运行时”（中文/英文）；依赖说明更新为完整 commit SHA + URL SHA256 校验说明。
   - 验证：`MCPDispatch.InitializeReportsUnifiedVersion`、`CliTest.HelpReportsVersionAndOmitsRemovedGifOption`；临时将版本改回 `0.1.0` 后两项测试失败，恢复后通过。
3. [x] MCP 健壮性
   - `read_framed_message()` 用 `std::from_chars` 解析 `Content-Length`（拒绝负数/非数字/溢出/超过 64 MiB），不再因 `std::stoi` 抛异常终止进程；坏头跳过、零长度/短读返回 false；拆出 `handle_message()` 为可单测入口，`nlohmann::json::parse(..., false)` 非抛异常解析畸形 JSON，异常捕获返回 `-32603`。
   - asan 预设启用 CLI/MCP 并补充 `/EHsc`（MSVC ASan 构建此前缺少异常展开语义）；新增 `pml_copy_asan_runtime()` 将 ASan 运行时 DLL 复制到 `pml.exe`/`pml-mcp.exe` 目录，使 CLI 集成测试可在 ASan 下启动子进程。
   - `render_sprite` 返回真实宽高：优先渲染图像文件（跳过 `.meta.json`）并按 PNG IHDR 解析尺寸，失败时回退当前 canvas 的 `width/height`；格式取自输出文件扩展名。
   - 拆分 `src/pml/mcp/main.cpp`，`mcp_server.cpp` 编入 `pml_mcp` 静态库；`pml-mcp` 按 CLI 方式 whole-archive 链接后端（此前未链接后端导致 `render_sprite` 崩溃）。
   - 验证：`tests/test_mcp.cpp` 8 项（帧格式大小写/空白、畸形/负数/溢出头、缺头与短读、版本、解析错误与通知、初始化前拒绝、`render_sprite` 32x48、`validate`）；临时改回 `std::stoi` 后 `RejectsMalformedContentLength` 抛出 `invalid stoi argument` 失败，临时将宽高固定为 0 后 `RenderSpriteReportsCanvasDimensions` 失败（0 != 32/48），均恢复后通过；子进程探测畸形 `Content-Length` 进程退出码 0、真实渲染返回 `width=32,height=48`。
4. [x] 依赖固定 commit 与 gitlink 清理
   - `CMakeLists.txt` 所有 Git 依赖 `GIT_TAG` 固定为完整不可变 commit SHA（json `55f9368`、googletest `52eb810`、zlib `51b7f2a`、libpng `3061454`、giflib `4424195`、freetype `0a0221a`、poly2tri `bf2be13`），移除与 SHA 不兼容的 `GIT_SHALLOW TRUE`；`pml_third_party(... URL ...)` 强制要求 `HASH`（SHA256）否则配置失败。
   - 放弃 gitlink：从索引移除 `third_party/{freetype,giflib,googletest,json,libpng,poly2tri,zlib}` 与 `.claude/worktrees/agent-aedab12569ec65dbd` 共 8 个 160000 条目（不删除工作树文件），`.gitignore` 忽略 `third_party/*`（保留 `third_party/skia/`）与 `.claude/worktrees/`。
   - 验证：`cmake --preset debug` 离线配置通过（全部命中本地 `third_party/`）；`git ls-files --stage | grep 160000` 无输出；工作树目录与用户改动文件仍存在。
5. [x] 测试去重与补盲
   - 核查 23 个测试源无重名 `TEST(...)`；新增 `tests/test_mcp.cpp`（8 项）、`tests/test_cli.cpp`（4 项，Windows 用 `CreateProcess` 捕获输出/退出码）、`ShaderCache.InvalidSourceReturnsError`、`PMLRuntimeConcurrency.ExecutePmlOnThreads`、`ModuleErrors.FailedLoadIsNotCached`、`ModuleErrors.MissingModuleReturnsImportError`、`ModuleResolution.NestedRelativeImportUsesDotDot`（共 17 项）；`TempModuleDir::write` 自动创建父目录。
   - 验证：`pml-tests` 448/448 通过；`ctest --preset debug` = **486/486 通过**；`ctest --preset asan` = **475 项中 5 项跳过（1 项后端能力测试 + 4 项无 Skia 的 shader/文本测试）、0 失败**（asan 预设已纳入 CLI/MCP 及其 12 项测试）；`examples/output/` 中历史元数据 `pml_version` 已同步为 `0.3.0`。

**验证状态**：`ctest --preset debug` = **486/486 通过**；`ctest --preset asan` = **475 项中 5 项跳过、0 失败**；阶段 5 全部条目完成并做了临时回退对照实验。

---

## 附：优先级矩阵

| 优先级 | 主题 | 收益 | 风险 |
|---|---|---|---|
| P0 | 函数体逃逸 / 符号 id / shader 缓存 | 消除崩溃与错误行为 | 低-中 |
| P0 | 构建可复现 / testPresets / sanitizer | 让问题可发现 | 低 |
| P1 | 状态模型统一 / 错误序列化统一 | 可维护性 | 中 |
| P1 | 热路径查找与分配优化 | 性能 | 中 |
| P2 | 字节码 / 持久化场景图 | 数量级性能 | 高 |
| P2 | 文档与工程卫生 | 长期健康 | 低 |