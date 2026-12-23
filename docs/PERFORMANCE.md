# 批量构建性能基线

M5 的性能目标是「100 个 128×128 图标冷构建分钟级内完成、无变更热构建 < 1–2s、
只改一个风格参数时只重建受影响资产」。本文记录达成这些目标的手段、实测数值和复现命令。

基准数据来自参考包 `examples/agent-pack`（41 个资产 / 53 帧 / 3 套风格），
Debug 构建、Windows 本机、`--golden off`。绝对值随机器变化，关注**冷/热比值**与
**阶段占比**更可靠。下表第一组为 M5 时代的串行基线（`--jobs` 默认 1），
第二组为 M7 完成并发渲染后的对照。

## 1. 实测基线

`pml-bench 2 project`（每次取 2 轮中的最小值，构建对象是 `build/bench_project` 下的参考包副本）：

| 场景 | 总耗时 | jobs | sheets | previews |
| --- | --- | --- | --- | --- |
| 12 个图标 · 冷构建（`--no-cache`） | 1274 ms | 1112 ms | 0 ms | 89 ms |
| 12 个图标 · 热构建（全命中缓存） | 384 ms | 192 ms | 0 ms | 0 ms |
| 41 个资产 · 冷构建 | 6714 ms | 5805 ms | 90 ms | 573 ms |
| 41 个资产 · 热构建 | 2229 ms | 1290 ms | 101 ms | 0 ms |

CLI 端同一份参考包（`pml project build --manifest examples/agent-pack/pml.project.json`）：

| 场景 | 墙钟 | `timing.durationMs` | 说明 |
| --- | --- | --- | --- |
| 冷构建（`--no-cache --jobs 1`） | 8.0 s | 7196 ms | jobs 6400 / previews 617 / sheets 110 |
| 冷构建（`--no-cache --jobs 2`） | 6.1 s | 5398 ms | jobs 4565 / previews 655 / sheets 118 |
| 冷构建（`--no-cache --jobs 4`） | 6.2 s | 5548 ms | jobs 4757 / previews 621 / sheets 112 |
| 热构建（全命中，`--jobs 4`） | 1.5 s | 1016 ms | jobs 848 / previews 0 / sheets 113 |
| 热构建（全命中，`--jobs 1`） | 1.9 s | 1409 ms | jobs 1236 / previews 0 / sheets 118 |

单资产：41 个资产 jobs 阶段合计 5859 ms（串行），平均 143 ms、最大 1298 ms
（`characters/hero`，40 帧）。按此推算 100 个 128×128 图标冷构建约 15–20 s，
远在「分钟级」目标之内。

`--jobs` 目前是**真并发**：`--jobs 2` 冷战阶段 6400 → 4565 ms（≈1.40×），
`--jobs 4` 与 2 基本持平（≈1.35×），`--jobs 8` 反而回退到 6518 ms。
限制不在解释器而在渲染：每个 worker 持有独立 backend，Skia 光栅化本身已经吃满
单线程的重活，再加线程只会抢内存带宽。默认值仍保持 1，批量 CI 建议用 2–4。

## 2. 耗时构成与优化手段

1. **有效风格包记忆化**：每个资产原先都会新建一个 `PMLRuntime` 只为了回读
   `(style-token ...)` 解析后的包，这是冷构建最大的固定开销。现在按
   `(style, styleOverrides)` 预解析一次并复用，冷构建从 19.3 s 降到 7.1 s。
2. **全缓存时复用预览**：全部命中缓存且未要求 `--preview` 时，`_preview/contact-*.png`
   与 `strip-*.png` 直接沿用输出树中的文件，不再重建（省约 600 ms）。
   热构建 `previews` 阶段因此为 0。
3. **报告自带阶段计时**：`report.timing.phases{jobs, sheets, previews}` 与每个资产条目的
   `durationMs`，让 Agent 和人工都能定位「慢在渲染还是慢在图集/预览」。
4. **并行渲染（M7）**：资产按任务队列分发到 worker 线程，每个 worker 使用自己
   `BackendRegistry::create()` 出来的 backend 实例；ledger 读路径改为只读快照，
   worker 抛异常时降级成该资产的诊断而不是让进程 abort。并发正确性靠三条不动点：
   - 每个 job 独占 `PMLRuntime` → 独占 `PMLContext` / `Arena` / 风格与调色板注册表；
   - 解释器不共享可变状态：`skia_antialias_enabled()` 与字节码 chunk 池都是
     `thread_local`，符号驻留表与 special-form 注册表带锁/COW；
   - 执行中的字节码 chunk 由 VM 帧自己持有一份 `shared_ptr`，因此别的线程让
     缓存失效、或同一节点被递归重编译时，正在跑的 chunk 不会被释放。
   `--jobs 4` 连跑 100+ 次冷构建，输出与串行逐字节一致（`golden matched=94
   changed=0`），无 worker 异常。

## 3. 复现

```powershell
# 全量基准（解释器热路径 + 项目批构建）
.\build\debug\tests\Debug\pml-bench.exe 3

# 只看项目批构建
.\build\debug\tests\Debug\pml-bench.exe 2 project

# CLI 冷/热构建，读 report.timing
$exe = ".\build\debug\src\pml\cli\Debug\pml.exe"
& $exe project build --manifest examples/agent-pack/pml.project.json --no-cache --json > $env:TEMP\cold.json
& $exe project build --manifest examples/agent-pack/pml.project.json --json > $env:TEMP\warm.json
(Get-Content $env:TEMP\cold.json -Raw | ConvertFrom-Json).timing
(Get-Content $env:TEMP\warm.json -Raw | ConvertFrom-Json).timing
```

## 4. 增量重建范围

缓存键覆盖模板实现、参数、风格包哈希、尺寸/种子与后端名，因此只改一个风格的
一个令牌时，只有引用该风格的资产会 miss。验证方式：连续两次构建，第二次
`report.cache.hits` 应等于资产数；修改风格文件后重跑，命中数应只剩未受影响风格的资产。