# 导出生态与跨平台发布

> 适用版本：PML 0.3.x（M6）  
> 相关契约：[`PROJECT_FORMAT.md`](./PROJECT_FORMAT.md) §1.1 / §4.2 / §5  
> 目标：把 `<out>/_sheets/` 下的产物直接喂给 Godot 4、Unity、Phaser/PixiJS 等消费方，不再手工数帧、手填 pivot。

---

## 1. 一次构建产出什么

清单里声明 `exports` 后，每个 sheet 会在 `<out>/_sheets/` 下生成：

| 文件 | 何时生成 | 用途 |
| --- | --- | --- |
| `<atlas>.png` | 总是 | 图集位图 |
| `<atlas>.atlas.json` | `meta` 含 `generic` | `pml.atlas/1`，跨引擎规范格式（帧 + 动画 + 碰撞 + tag） |
| `<atlas>.aseprite.json` | `meta` 含 `aseprite` | Aseprite 的 JSON 导出格式，带 frameTags / layers |
| `<atlas>.texturepacker.json` | `exports` 含 `texturepacker` | TexturePacker「JSON (Array)」格式，Phaser/Pixi/Cocos/Unity 导入器都吃 |
| `<atlas>.godot.tres` | `exports` 含 `godot` | Godot 4 `SpriteFrames` 资源，直接挂 `AnimatedSprite2D` |

`exports` 的合法值：`png`、`atlas`、`aseprite`、`contact-sheet`、`godot`、`texturepacker`。

```json
{
  "schema": "pml.project/1",
  "name": "agent-reference-pack",
  "style": ["styles/forest-cel.style.json"],
  "out": "dist/assets",
  "exports": ["png", "atlas", "aseprite", "contact-sheet", "godot", "texturepacker"],
  "sheets": [
    {
      "id": "hero",
      "include": ["characters/*"],
      "atlas": "hero",
      "meta": ["generic", "aseprite"],
      "cols": 8,
      "fps": 8
    }
  ]
}
```

```bash
pml project build --manifest pml.project.json --json
```

---

## 2. 三种元数据的分工

| 关注点 | `pml.atlas/1` | TexturePacker JSON | Godot `.tres` |
| --- | --- | --- | --- |
| 帧矩形 | `frames[].x/y/w/h` | `frames[].frame` | `region = Rect2(...)` |
| 名字 | `frames[].name` + `asset` | `frames[].filename` = `<asset>/<frame>` | 无（用 `AtlasTexture_<i>`） |
| pivot | `pivot: [x, y]`（归一化） | `pivot: {x, y}` | 不写入（Godot 用 `offset`，见 §3.1） |
| 碰撞盒 | `collision`（帧像素） | `collision` | 不写入（碰撞属于游戏侧物理体） |
| 标签 | `tags` | `tags` | 不写入 |
| 动画 | `animations[].frames`（索引） | `meta.animations`（文件名数组） | `animations[]`（duration/speed/loop） |
| 循环 | `loop` | 只能靠动画名约定 | `loop` |
| 帧时长 | `duration`（ms） | 不导出（TexturePacker 无字段） | `duration / speed`（秒） |

结论：**通用格式是真相源**。需要碰撞/标签/逐帧时长时读 `.atlas.json`；引擎适配器只做无信息损失的转换，不发明新语义。

---

## 3. Godot 4 导入

### 3.1 直接使用生成的 `.tres`

1. 把 `<out>/_sheets/` 整个目录拷到 Godot 工程的根目录（保持 `_sheets/` 这一层，因为 `ext_resource` 里写的是 `res://_sheets/hero.png`）。
2. 在 `AnimatedSprite2D` 上把 `Sprite Frames` 指向 `hero.godot.tres`。
3. 动画名形如 `characters/hero/walk/right`，在动画列表里直接可见；`speed` 已设为 sheet 的 `fps`。

生成的片段长这样：

```
[gd_resource type="SpriteFrames" load_steps=42 format=3]

[ext_resource type="Texture2D" path="res://_sheets/hero.png" id="1_atlas"]

[sub_resource type="AtlasTexture" id="AtlasTexture_0"]
atlas = ExtResource("1_atlas")
region = Rect2(0, 0, 64, 96)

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

### 3.2 注意事项

- **路径前缀**：默认 `res://` + `_sheets/<atlas>.png`。如果放到别的子目录，直接改 `.tres` 里的 `path`，或从 C++ 侧调 `write_godot_spriteframes(sheet, "res://art/assets/")`。
- **帧时长换算**：Godot 播放一帧 `duration / speed` 秒，而 PML 每帧带自己的 ms。写出的 `duration = (frameMs / 1000) * speed`（保留 4 位小数，下限 0.01），所以 `speed` 与 `duration` 必须成对修改。
- **pivot**：SpriteFrames/AtlasTexture 没有 pivot 字段。需要对齐脚底时，在 `AnimatedSprite2D` 上设 `offset`：`offset.x = 0`、`offset.y = (0.5 - pivotY) * frameHeight`（PML 的 pivot 归一化到帧，`[0.5, 0.958]` 表示脚底）。
- **碰撞**：从 `.atlas.json` 读 `collision` 生成 `CollisionShape2D`，不要指望 `.tres` 携带。

### 3.3 用 TexturePacker JSON 走第三方导入器

Godot 社区插件（如 `godot-texturepacker`）读 `hero.texturepacker.json` 也能生成 SpriteFrames；两条路径二选一，不要同时导入同一张图集。

---

## 4. Unity 导入

Unity 没有原生 TexturePacker 支持，常规做法是二选一：

1. **第三方导入包**（`TexturePackerImporter`）：把 `hero.png` + `hero.texturepacker.json` 放进 `Assets/`，导入器会切出 Sprite 并生成 `AnimationClip`。
2. **自建 ScriptedImporter**：读 `pml.atlas/1` 的 `frames` 与 `animations`，用 `Sprite.Create` 建 sprite，再按 `animations[].fps` 拼 `AnimationClip` 的关键帧。通用格式字段固定，脚本可以长期复用。

两个 Unity 侧约定：

- `pivot` 是归一化坐标，Unity 的 `Sprite.Create` 用像素 pivot：`pivotPx = (pivot.x * w, pivot.y * h)`。
- Unity 纹理坐标原点在左下，PML 图集原点在左上，导入时 `y` 需要 `atlasHeight - y - h` 翻转（TexturePacker JSON 的导入器会自动处理）。

---

## 5. Phaser / PixiJS / Cocos

三个引擎都能直接加载 TexturePacker 数组格式：

```js
// Phaser 3
this.load.atlas('hero', '_sheets/hero.png', '_sheets/hero.texturepacker.json');
this.anims.create({
  key: 'walk-right',
  frames: this.anims.generateFrameNames('hero', {
    prefix: 'characters/hero/walk-right-',
    start: 0,
    end: 5,
  }),
  frameRate: 8,
  repeat: -1,
});
```

```js
// PixiJS 8
await Assets.load([
  { alias: 'hero', src: '_sheets/hero.png' },
  { alias: 'heroData', src: '_sheets/hero.texturepacker.json' },
]);
// 或直接走 spritesheet 解析
```

- 纹理键是 `<asset id>/<frame name>`（例如 `characters/hero/walk-front-3`），同一图集里多个资产也不会撞名。
- `meta.animations` 里的数组就是同一批键，按名字批量生成本地动画定义最省事。
- `pivot` 若要在 Phaser 里生效，用 `sprite.setOrigin(pivot.x, pivot.y)`；Phaser 的 origin 也是归一化，语义一致。

---

## 6. 跨平台构建与 CI

`.github/workflows/ci.yml` 两个作业：

| 作业 | 平台 | 内容 |
| --- | --- | --- |
| `windows` | `windows-latest` | 全量构建 + `ctest`（含像素级 golden）+ 构建/校验参考包，上传 `_preview` 产物 |
| `unix` | `ubuntu-latest`、`macos-latest` | `-DPML_BUILD_SKIA=OFF` 走 NullBackend，编译全部目标 + CLI smoke（`--help`、`--check`、`project validate --json`） |

为什么 Unix 只做 build + smoke：`third_party/skia/out` 是 Windows 预编译产物，Linux/macOS 上没有可用的 Skia 二进制，渲染路径退回 `NullBackend`，像素级断言在那里没有意义。所以：

- **像素/视觉回归**以 Windows 作业为准，golden 基线也只在 Windows 维护。
- **Unix 作业保护的是可移植性**：头文件、`std::filesystem`、路径分隔符、进程启动等不依赖 Skia 的代码必须编得过、CLI 必须能跑。
- 本机等价命令：

```powershell
cmake -S . -B build/noskia -DPML_BUILD_SKIA=OFF -DPML_BUILD_TESTS=ON
cmake --build build/noskia --config Release
```

---

## 7. VSCode 扩展（0.3.0）

- 活动栏「PML」视图列出 `pml.project.json` 的全部资产，按 `family` 分组，显示模板名与最近一次运行状态（`built` / `cached` / `failed`）。
- 视图标题栏按钮：**Build Project**、**Validate Project**、**Open Build Output Folder**、**Refresh**；`pml.project.json` 右键菜单也有 Build/Validate。
- 运行结果写入 Problems 面板（独立 collection，不与 `.pml` 单文件诊断混用），摘要写进 Output 通道。
- 配置 `pml.project.manifest` 可指定非工作区根目录的清单；留空则自动查找。

---

## 8. 常见问题

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| `project.schema.invalid`：exports entries must be … | 清单里写了未支持的值 | 只用 `png`/`aseprite`/`atlas`/`contact-sheet`/`godot`/`texturepacker` |
| 只有 `.atlas.json`，没有 `.texturepacker.json` | `exports` 没写 `texturepacker` | 补 `exports`（或 `godot`）后重新构建 |
| Godot 报 `Cannot open file "res://_sheets/hero.png"` | 图集没跟 `.tres` 放在同一相对路径 | 保持 `_sheets/` 层级，或改 `.tres` 的 `path` |
| 动画在 Godot 里播得太快/太慢 | 改了 `speed` 没改 `duration` | 两者等比缩放，见 §3.2 |
| 图集里两个资产同名帧 | 已由 `<asset>/<frame>` 前缀规避 | 若自行解析 JSON，按 `filename` 而非末段匹配 |
| 帧尺寸不一致导致建表失败 | 一个 sheet 混了不同尺寸资产（`sheet.frame.size-mismatch`） | 拆成两个 sheet |
| 热构建后元数据没更新 | 资产命中缓存且未改动 | `--no-cache` 或改清单/参数触发重建；sidecar 随 sheet 阶段重写 |

---

## 9. Agent 使用要点

1. 先 `pml project describe --json`（或 MCP `describe_project`）确认模板、风格、`exports` 现状，别猜字段。
2. 引擎适配只需要改清单的 `exports`，不需要写 PML。
3. 拿到 `project build --json` 的 `report.sheets[]` 就能知道每个 atlas 有几帧、图在哪，避免再读 PNG。
4. 交付给人的是 `_preview/contact-*.png`（整批风格）+ `_sheets/*`（引擎产物）；这两类才是可验收物。