# 版本 0.2.1 - PML VSCode扩展发布

## 📋 版本控制
**版本**: 0.2.1  
**日期**: $(date)  
**作者**: Claude Code  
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