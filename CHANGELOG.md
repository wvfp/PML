# 未发布 - 编辑器基础能力

- 源码范围（`SourceSpan`）：词法/语法记录 1-based 半开区间 `[start, end)`；宏生成节点映射到调用处、实参保留原位置；图形对象携带产生它的表达式范围
- 编辑器协议 `pml.editor/1`：`PMLRuntime::execute_document()`、CLI `--json --scene`、MCP `inspect_pml`，输出诊断、场景节点树、composition/layer 树与 timeline 摘要
- CLI 新增 `--stdin --filename PATH`：未保存缓冲区使用真实逻辑路径执行，import/源码范围/诊断/相对输出均按真实路径解析
- VSCode 扩展改用 `--stdin --json --scene -o <temp>`：去掉临时 `source.pml`，诊断使用完整起止范围并按 `filename` 归属到主文件或导入文件，输出直接使用返回的绝对路径
- VSCode 预览联动：点击预览节点/大纲项按 `source` 范围跳转源码（支持导入文件），编辑器光标/选区反向高亮对应节点；新增 Scene/Composition 大纲与节点属性检查器（shape/fill/stroke/transform/params 等）
- 新增 `docs/EDITOR_PROTOCOL.md`；测试增至 521 项（debug 全量通过）
- VSCode 预览显示优化：固定视口居中与「适应窗口」默认缩放（不放大超过 100%）、按原始尺寸渲染避免二次缩放模糊、Ctrl+滚轮光标处缩放、拖拽平移、双击适应、缩放提示与尺寸读数；实时渲染保留缩放/选中/侧栏滚动并原地更新；缩略图完整显示（contain）与尺寸标签；新增 `pml.preview.imageRendering`（smooth/pixelated）与 `pml.preview.background`（checker/theme/white/black）设置及工具栏平滑/像素切换
- M0 项目契约：新增 `docs/PROJECT_FORMAT.md`（`pml.project/1`、`pml.style/1`、`pml.template/1`、`pml.atlas/1`、`pml.assets/1`、CLI/MCP 接口与非目标）与 `schemas/` JSON Schema 及示例；新增 `docs/REFERENCE_PACK.md` 参考资产包范围、三个垂直样板目标与质量评审标准，并在 `examples/agent-pack/` 提供目标清单与三套风格包

---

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