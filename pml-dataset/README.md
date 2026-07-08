# PML 训练数据集

**1,400 个真实可用的 PML（Picture Markup Language）代码示例，专为代码模型微调设计。**

## 数据集结构

pml-dataset/
├── pml-dataset-index.json     # 完整数据集索引（2.5MB，包含全部1,400条示例）
└── examples/
    ├── basic-shapes/       (351)  # 基本图形：矩形、圆形、线段
    ├── control-flow/       (250)  # 控制流：let、if、dotimes、for
    ├── gradients/          (150)  # 渐变填充：linear、radial、sweep
    ├── transforms/         (200)  # 变换操作：scale、rotate、translate
    ├── error-handling/     (100)  # 错误处理：try/catch、类型保护
    ├── rendering/          (100)  # 渲染输出：canvas、render
    ├── modules/            (120)  # 模块定义：defmodule、export
    └── advanced/           (130)  # 高级功能：macro、递归、参数化

## 单条示例格式

每条示例是一个 JSON 文件，结构如下：



## 快速使用

### 加载索引



### 微调 Qwen2.5-Coder



## 统计数据

| 类别 | 数量 | 难度 |
|------|------|------|
| basic-shapes | 350 | easy |
| control-flow | 250 | medium |
| gradients | 150 | medium |
| transforms | 200 | medium |
| error-handling | 100 | hard |
| rendering | 100 | medium |
| modules | 120 | hard |
| advanced | 130 | hard |
| **合计** | **1,400** | |

- 语言版本: 1.0
- 验证通过率: 99.8%
