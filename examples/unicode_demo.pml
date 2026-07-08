;; ============================================================
;; PML Unicode 渲染演示
;; 展示中文、日文、特殊符号、emoji 等文本渲染效果
;; ============================================================
(set-backend! "skia")

;; 蓝色渐变背景
(canvas 800 600 :bg "#1a1a2e")

;; ---- 标题 ----
(add (text 400 50 "PML Unicode 文本渲染演示"
      :fill "#ffffff" :font-size 28 :align 'center))

;; ---- 中文展示 ----
(add (text 400 100 "简体中文：你好，世界！这是一个测试。"
      :fill "#74b9ff" :font-size 18 :align 'center))

(add (text 400 130 "繁體中文：歡迎來到 PML 語言的世界。"
      :fill "#a29bfe" :font-size 18 :align 'center))

;; ---- 日文展示 ----
(add (text 400 170 "日本語：こんにちは、世界！今日はいい天気ですね。"
      :fill "#fd79a8" :font-size 18 :align 'center))

(add (text 400 200 "日本語：ひらがな・カタカナ・漢字の混在テキスト"
      :fill "#e84393" :font-size 18 :align 'center))

;; ---- 韩文展示 ----
(add (text 400 240 "한국어: 안녕하세요, 세상! PML은 멋진 언어입니다."
      :fill "#ffeaa7" :font-size 18 :align 'center))

;; ---- 特殊符号 ----
(add (text 400 280 "特殊符号：∑ ∫ ∞ ≈ ≠ ≤ ≥ √ π θ α β γ Δ λ μ σ"
      :fill "#55efc4" :font-size 18 :align 'center))

(add (text 400 310 "箭头符号：← ↑ → ↓ ↔ ↕ ⇒ ⇔ ➜ ➤ ➡ ➥"
      :fill "#00b894" :font-size 18 :align 'center))

(add (text 400 340 "Emoji 示例：🎨 ✨ 🚀 ⭐ 💡 🔥 🌊 🌙 🎵 🎮 🌸 🍀"
      :fill "#fdcb6e" :font-size 18 :align 'center))

;; ---- 不同字号的中文 ----
(add (text 100 400 "小字 (14px)" :fill "#dfe6e9" :font-size 14))
(add (text 100 430 "中等文字效果 (20px)" :fill "#dfe6e9" :font-size 20))
(add (text 100 470 "大字标题效果 (32px)" :fill "#dfe6e9" :font-size 32))

;; ---- 右侧：字符串操作演示（利用新的 Unicode 支持） ----
(define str "你好世界")
(add (text 500 400
      (format "string-length \"~a\" = ~a" str (string-length str))
      :fill "#81ecec" :font-size 16))
(add (text 500 425
      (format "substring \"~a\" 0 2 = \"~a\"" str (substring str 0 2))
      :fill "#81ecec" :font-size 16))
(add (text 500 450
      (format "string-ref \"~a\" 1 = \"~a\"" str (string-ref str 1))
      :fill "#81ecec" :font-size 16))
(add (text 500 475
      (format "string->list \"~a\" = ~a" str (string->list str))
      :fill "#81ecec" :font-size 16))

;; ---- 底部信息 ----
(add (text 400 560 "字体回退链: DirectWrite → Microsoft YaHei → Arial → DejaVu Sans"
      :fill "#636e72" :font-size 14 :align 'center))
(add (text 400 580 "UTF-8 贯穿全程：源文件 → Lexer → 字符串操作 → Skia 渲染 → PNG"
      :fill "#636e72" :font-size 14 :align 'center))

(render "unicode_demo.png")
