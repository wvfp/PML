# PML Language Reference — AI/Agent Guide

> **Version**: 0.4.0  
> **Pipeline**: source → Lexer → Parser → Expander → Evaluator → GraphicObject → RenderBackend → PNG/GIF  
> **Backend**: Skia (GPU) / Null (headless) / GIF  
> **Std**: C++23, S-expressions, tree-walking interpreter, tail-call optimization (trampoline)

---

## Table of Contents

1. [Language Fundamentals](#1-language-fundamentals)
2. [Special Forms](#2-special-forms)
3. [Builtin Functions](#3-builtin-functions)
   - [Arithmetic](#31-arithmetic)
   - [Comparison](#32-comparison)
   - [Type Predicates](#33-type-predicates)
   - [Type Conversion](#34-type-conversion)
   - [List Operations](#35-list-operations)
   - [Vector Operations](#36-vector-operations)
   - [HashMap Operations](#37-hashmap-operations)
   - [String Operations](#38-string-operations)
   - [IO & Output](#39-io--output)
   - [Polymorphic Accessors](#310-polymorphic-accessors)
   - [Sort & Name](#311-sort--name)
   - [Threading](#312-threading)
   - [Threading & Concurrency](#313-threading--concurrency)
   - [Backend Control](#314-backend-control)
   - [Canvas Operations](#315-canvas-operations)
   - [Shape Constructors](#316-shape-constructors)
   - [Color Functions](#317-color-functions)
   - [Gradient Functions](#318-gradient-functions)
   - [Object Style Functions](#319-object-style-functions)
   - [Transform Functions](#320-transform-functions)
   - [Clip Functions](#321-clip-functions)
   - [Shader System](#322-shader-system)
   - [Texture System](#323-texture-system)
   - [Tilemap System](#324-tilemap-system)
   - [Render Channels](#325-render-channels)
   - [Multi-Texture](#326-multi-texture)
   - [Perturb / Rough Style](#327-perturb--rough-style)
   - [Filter System](#328-filter-system)
   - [Layer / Composition System](#329-layer--composition-system)
   - [Animation System](#330-animation-system)
   - [3D Graphics](#331-3d-graphics)
   - [Sprites & Character System](#332-sprites--character-system)
   - [Asset / Bitmap I/O](#333-asset--bitmap-io)
4. [Standard Library](#4-standard-library)
5. [Syntax Sugar & Reader Macros](#5-syntax-sugar--reader-macros)
6. [Error Handling](#6-error-handling)
7. [Common Patterns & Idioms](#7-common-patterns--idioms)
8. [CLI Reference](#8-cli-reference)
   - [`pml project` subcommands](#81-pml-project-subcommands)
   - [MCP server](#82-mcp-server-pml-mcpexe)
9. [Project asset pipeline](#9-project-asset-pipeline)
10. [Documentation map](#10-documentation-map)

---

## 1. Language Fundamentals

### 1.1 Value System

`Value` is a tagged union with 5 scalar tags + 1 object tag wrapping `shared_ptr<Box>`:

| Tag | C++ type | Example |
|-----|----------|---------|
| `Nil` | `std::nullptr_t` | `nil` |
| `Int` | `int64_t` | `42`, `-7` |
| `Double` | `double` | `3.14`, `-0.5` |
| `Bool` | `bool` | `#t`, `#f` |
| `Object` | `shared_ptr<Box>` | (see Box kinds below) |

**Box Kind variants** (20+):

| Kind | Description |
|------|-------------|
| `String` | UTF-8 string |
| `List` | Cons-cell linked list (car/cdr, proper or dotted) |
| `HashMap` | `std::unordered_map<Value, Value>` |
| `Vector` | Contiguous `std::vector<Value>` |
| `Procedure` | User-defined compound procedure (lambda body + env) |
| `Builtin` | C++ native function pointer |
| `Macro` | Macro procedure |
| `Module` | Module descriptor |
| `GraphicObject` | Scene-graph node (shape, fill, stroke, xform, children) |
| `Canvas` | Drawing canvas (width, height, background, object list) |
| `Transform` | 3x2 affine transform matrix |
| `Mesh3D` | 3D mesh (vertices, faces, normals) |
| `Animation` | Timeline animation handle |
| `Skeleton` | Bone hierarchy |
| `Style` | Named style registry entry |
| `Palette` | Color palette |
| `Timeline` | Animation timeline object |
| `Layer` | Compositing layer |
| `Composition` | Layer composition |
| `ImageFilter` | Image filter object |
| `TextureBox` | Runtime-rendered texture |

**Small-string optimization:** Strings < ~16 bytes stored inline (no heap allocation). `Box` types always heap-allocated via `shared_ptr`.

### 1.2 Truthiness

Only `#f` (Bool false) is falsey. Everything else — including `nil`, `0`, `""` — is truthy.

### 1.3 Syntax

```
atom       → number | string | keyword | symbol | boolean | character
number     → int | float
int        → [+-]?[0-9]+
float      → [+-]?[0-9]+"." [0-9]+
string     → "..." (backslash escapes: \n \t \\ \")
boolean    → #t | #f
keyword    → :keyword-name
symbol     → [a-zA-Z_?!+\-*/<=>.][a-zA-Z0-9_?!+\-*/<=>.]* | |...| (pipe-quoted)
list       → (expr ...)
vector     → [expr ...]
hashmap    → {key value ...}
quote      → 'expr             (= (quote expr))
quasiquote → `expr             (= (quasiquote expr))
unquote    → ,expr              (= (unquote expr))
splice     → ,@expr             (= (unquote-splicing expr))
sugar-fn   → #(expr ...)       (= (fn [%1 %2 ...] expr ...))
```

**Pipe-quoted symbols:** Enclose in `|...|` for arbitrary names: `|my symbol|`, `|+odd-name+|`.

**Comments:**
- Line: `;` to end of line
- Block: `#| ... |#` (nestable)

### 1.4 Evaluation Model

Tree-walking interpreter with lexical scoping:

1. **Self-evaluating**: numbers, strings, booleans, keywords, nil
2. **Symbols**: variable reference (look up in lexical environment chain)
3. **Pairs** (lists): function application — first element is the operator
   - If operator is a **special form** → custom evaluation rule
   - If operator is a **macro** → expand then eval
   - If operator is a **procedure** (builtin or compound) → eval args, apply
4. **Vectors**: each element evaluated in order
5. **Hashmaps**: keys and values evaluated in order

**Tail-call optimization:** Tail-position calls in `lambda`, `let`, `define`, `if`/`cond`, `begin`, `when`/`unless`, `dotimes`, `for`, `doto`, `let-dest` use trampoline — no stack growth.

**Variable reference cache:** Environment stores a dense index per variable; lookup is O(1) after first resolution.

### 1.5 Memory Model

- `Arena` bump allocator for AST nodes during `execute()` — reset per call
- Procedures/macros that outlive execution use `make_list_heap()` (ref-counted)
- `Value` objects use `shared_ptr<Box>` for reference semantics
- Arena is thread-local; set per `execute()` via `PMLContext::current()`

---

## 2. Special Forms

27+ special forms with custom evaluation rules. Each entry: signature, parameters, semantics, examples.

### 2.1 `quote`
**Signature:** `(quote expr)`
Return the argument unevaluated. `'expr` is reader sugar.

```pml
(quote (1 2 3))   ; → (1 2 3)
'(a b c)           ; → (a b c)
'my-symbol         ; → my-symbol
```

### 2.2 `if`
**Signature:** `(if condition then-expr [else-expr])`
Evaluate condition. If truthy, evaluate and return then-expr. Otherwise evaluate and return else-expr (or nil if absent).

```pml
(if (> x 0) "positive" "non-positive")
(if (zero? x) "zero")       ; else → nil
```

### 2.3 `cond`
**Signature:** `(cond (test expr ...) ... [else expr ...])`
Evaluate each test in order. First truthy test → evaluate and return its exprs. `else` clause matches always. No test matches → nil.

```pml
(cond
  ((< x 0) "negative")
  ((> x 0) "positive")
  (else "zero"))
```

### 2.4 `define`
**Signature (value):** `(define name value-expr)`
**Signature (function):** `(define (name params...) body...)`
Define a variable or function in the current environment scope.

```pml
(define pi 3.14159)
(define (square x) (* x x))
```

### 2.5 `lambda`
**Signature:** `(lambda (params...) [docstring] body...)`
Create a compound procedure. Supports `&optional` (optional params with defaults), `&key` (keyword params), `&rest` (rest arg).

```pml
(define add (lambda (a b) (+ a b)))
(define greet (lambda (name &optional (greeting "Hello"))
  (string greeting ", " name)))
(define draw (lambda (shape &key (color "#000") (size 10))
  (shape-fn shape color size)))
(define sum (lambda args (apply + args)))
```

### 2.6 `let` / `let*` / `let-par` / `letrec`
**Signature:** `(let ((var val) ...) body...)`
Bind variables **sequentially** (each binding sees previous ones). `let*` is explicit sequential; `let` is also sequential in PML. `let-par` — parallel (no binding sees another). `letrec` — recursive (for mutually recursive procedures).

```pml
(let ((x 1) (y (+ x 1))) (+ x y))          ; x=1, y=2 → 3
(let-par ((x 1) (y (+ x 1))) y)            ; ERROR: x not bound
(letrec ((even? (lambda (n) (if (zero? n) #t (odd? (dec n)))))
         (odd?  (lambda (n) (if (zero? n) #f (even? (dec n))))))
  (even? 4))                                ; → #t
```

### 2.7 `set!`
**Signature:** `(set! variable-name value)`
Mutate an existing binding in the lexical environment.

```pml
(define x 10)
(set! x 20)   ; x is now 20
```

### 2.8 `begin`
**Signature:** `(begin expr ...)`
Evaluate all expressions sequentially; return the last value.

```pml
(begin
  (set! x 1)
  (set! y 2)
  (+ x y))     ; → 3
```

### 2.9 `and` / `or`
**Signature:** `(and expr ...)` — short-circuit AND; return first falsey or last truthy.
**Signature:** `(or expr ...)` — short-circuit OR; return first truthy or last falsey.

```pml
(and #t 42 "hi")        ; → "hi"
(and #f 42)             ; → #f
(or #f 42 "hi")         ; → 42
(or #f #f)              ; → #f
```

### 2.10 `do`
**Signature:** `(do ((var init step) ...) (test result ...) body...)`
Iteration: bind vars to init, then each iteration:
1. Evaluate step expressions, bind to vars (parallel)
2. Evaluate test — if truthy, evaluate and return result expressions
3. Otherwise evaluate body, repeat

```pml
(do ((i 0 (+ i 1)) (acc 0 (+ acc i)))
    ((> i 10) acc))      ; → 55
```

### 2.11 `quasiquote` / `unquote` / `unquote-splicing`
**Signature:** `` `template `` — quasiquote (reader macro). Use `,expr` to unquote. Use `,@expr` to splice list.

```pml
(define x 42)
`(a ,x c)                 ; → (a 42 c)
`(a ,@(list 1 2 3) b)    ; → (a 1 2 3 b)
```

### 2.12 `provide`
**Signature:** `(provide symbol ...)`
Export symbols from the current module. Other files can `import` them.

```pml
(provide square cube)
(define (square x) (* x x))
(define (cube x) (* x x x))
```

### 2.13 `import`
**Signature:** `(import "module-path" [:prefix prefix-sym] [:only (sym ...)])`
Load another PML file and make its `provide`d symbols available. Module path is relative to the importing file's directory.

```pml
(import "shapes")                           ; import all
(import "color" :prefix c)                  ; use c/lerp, c/#rgb
(import "math" :only (clamp lerp))          ; only clamp and lerp
```

### 2.14 `defmacro`
**Signature:** `(defmacro name (params...) body...)`
Define a macro — a procedure whose arguments are NOT evaluated, and whose return value is evaluated in the caller's environment.

```pml
(defmacro unless (condition body)
  `(if (not ,condition) ,body))
```

### 2.15 `macroexpand`
**Signature:** `(macroexpand macro-form)`
Expand a macro form one level without evaluating it.

```pml
(macroexpand '(unless (= x 0) (println "non-zero")))
; → (if (not (= x 0)) (println "non-zero"))
```

### 2.16 `assert`
**Signature:** `(assert condition [message])`
If condition is falsey, signal an error with optional message.

```pml
(assert (> x 0) "x must be positive")
```

### 2.17 `gensym`
**Signature:** `(gensym)`
Generate a unique symbol (for macro hygiene).

```pml
(define s (gensym))  ; → unique symbol
```

### 2.18 `with-exception-handler`
**Signature:** `(with-exception-handler handler-fn body...)`
Install a handler for errors raised during body evaluation. Handler receives the error message string.

```pml
(with-exception-handler
  (lambda (msg) (println "Caught: " msg))
  (/ 1 0))
```

### 2.19 `when` / `unless`
**Signature:** `(when condition body...)` / `(unless condition body...)`
`when` evaluates body if condition truthy, return last value (else nil). `unless` evaluates body if condition falsey.

### 2.20 `dotimes`
**Signature:** `(dotimes (var count-expr [result-expr]) body...)`
Iterate var from 0 to count-1, evaluate body each iteration. Returns result-expr (or nil).

```pml
(dotimes (i 5) (println i))   ; prints 0 1 2 3 4
(dotimes (i 5 i))             ; → 5
```

### 2.21 `for`
**Signature:** `(for (var start-expr end-expr [step-expr]) body...)`
Numeric for loop. Var goes from start to end-1 by step (default 1). Returns nil.

```pml
(for (i 0 10 2) (println i))  ; prints 0 2 4 6 8
```

### 2.22 `for-comp` (for-comprehension)
**Signature:** `(for-comp (var iterable-expr [condition-expr]) ... result-expr)`
List comprehension. Iterate over multiple dimensions, filter with optional condition, collect results into list.

```pml
(for-comp (x '(1 2 3) (> x 1)) (y '(10 20)) (+ x y))
; x=2: (+ 2 10)=12, (+ 2 20)=22
; x=3: (+ 3 10)=13, (+ 3 20)=23
; → (12 22 13 23)
```

### 2.23 `case`
**Signature:** `(case expr ((datum ...) body...) ... [else body...])`
Compare expr against datums (eq? comparison). First match → evaluate corresponding body.

```pml
(case (* 2 3)
  ((1 2 3) "small")
  ((4 5 6) "medium")
  ((7 8 9) "large")
  (else "huge"))   ; → "medium"
```

### 2.24 `scene`
**Signature:** `(scene expr ...)`
Evaluates all expressions, collecting GraphicObject values into a list for batch operations.

```pml
(scene
  (rect 0 0 100 100 :fill "#ff0000")
  (circle 50 50 30 :fill "#0000ff"))
```

### 2.25 `->` / `->>` (thread-first / thread-last)
**Signature:** `(-> expr forms...)` — thread expr as first arg. `(->> expr forms...)` — thread expr as last arg.

```pml
(-> 5 (+ 3) (* 2))           ; = (* (+ 5 3) 2) = 16
(->> '(3 1 4 1 5) (sort <))  ; = (sort < '(3 1 4 1 5))
```

### 2.26 `with-clip`
**Signature:** `(with-clip graphic-object path)`
Return a new GraphicObject clipped to the region defined by path.

```pml
(add (with-clip (circle 100 100 80 :fill "#e94560")
      (rect 50 50 100 100)))
```

### 2.27 `define-texture`
**Signature:** `(define-texture name (width height) body...)`
Define a named texture for later use with `texture-map`. First arg is literal name (NOT evaluated).

```pml
(define-texture checker (64 64)
  (group
    (rect 0  0 32 32 :fill "#e94560")
    (rect 32 0 32 32 :fill "#16213e")
    (rect 0 32 32 32 :fill "#16213e")
    (rect 32 32 32 32 :fill "#e94560")))
```

---

## 3. Builtin Functions

### 3.1 Arithmetic

All handle both Int and Double. Mixing types returns Double. Integer overflow wraps. Division by zero signals error.

| Function | Signature | Notes |
|----------|-----------|-------|
| `+` | `(+ [n ...])` | Sum; no args → 0 |
| `-` | `(- n ...)` | Negation or subtraction |
| `*` | `(* [n ...])` | Product; no args → 1 |
| `/` | `(/ n ...)` | Division; `/ n` → 1/n |
| `div` | `(div a b)` | Alias for quotient; integer division |
| `quotient` | `(quotient a b)` | Integer division (truncated) |
| `remainder` | `(remainder a b)` | Remainder (same sign as dividend) |
| `modulo` | `(modulo a b)` | Modulo (non-negative result) |
| `abs` | `(abs n)` | Absolute value |
| `min` | `(min n ...)` | Minimum |
| `max` | `(max n ...)` | Maximum |
| `inc` | `(inc n)` | `(+ n 1)` |
| `dec` | `(dec n)` | `(- n 1)` |
| `zero?` | `(zero? n)` | `(= n 0)` |
| `positive?` | `(positive? n)` | `(> n 0)` |
| `negative?` | `(negative? n)` | `(< n 0)` |
| `even?` | `(even? n)` | `(= 0 (remainder n 2))` |
| `odd?` | `(odd? n)` | `(= 1 (remainder n 2))` |
| `floor` | `(floor n)` | Round down to integer |
| `ceil` | `(ceil n)` | Round up to integer |
| `round` | `(round n)` | Round to nearest integer |
| `sqrt` | `(sqrt n)` | Square root (returns Double) |
| `expt` | `(expt base exp)` | Exponentiation (returns Double) |
| `exp` | `(exp n)` | e^n (returns Double) |
| `log` | `(log n)` | Natural log |
| `sin` | `(sin n)` | Sine (radians) |
| `cos` | `(cos n)` | Cosine (radians) |
| `tan` | `(tan n)` | Tangent (radians) |
| `asin` | `(asin n)` | Arc sine |
| `acos` | `(acos n)` | Arc cosine |
| `atan` | `(atan n)` / `(atan y x)` | Arc tangent (one or two arg) |

### 3.2 Comparison

| Function | Signature | Notes |
|----------|-----------|-------|
| `=` | `(= a b)` | Numeric equality |
| `<` | `(< a b)` | Less than |
| `>` | `(> a b)` | Greater than |
| `<=` | `(<= a b)` | Less or equal |
| `>=` | `(>= a b)` | Greater or equal |
| `eq?` | `(eq? a b)` | Identity equality (same object) |
| `equal?` | `(equal? a b)` | Deep structural equality |

### 3.3 Type Predicates

| Function | Signature | True for |
|----------|-----------|----------|
| `nil?` | `(nil? v)` | Nil values |
| `int?` | `(int? v)` | Int values |
| `double?` | `(double? v)` | Double values |
| `number?` | `(number? v)` | Int or Double |
| `bool?` | `(bool? v)` | Bool values |
| `string?` | `(string? v)` | String values |
| `symbol?` | `(symbol? v)` | Symbol values |
| `keyword?` | `(keyword? v)` | Keyword values |
| `list?` | `(list? v)` | List (proper or dotted) |
| `pair?` | `(pair? v)` | Non-empty list |
| `null?` | `(null? v)` | Empty list (nil) |
| `vector?` | `(vector? v)` | Vector values |
| `hashmap?` | `(hashmap? v)` | HashMap values |
| `procedure?` | `(procedure? v)` | Procedure or builtin |
| `graphic-object?` | `(graphic-object? v)` | GraphicObject |
| `canvas?` | `(canvas? v)` | Canvas |
| `matrix?` | `(matrix? v)` | Transform/matrix |
| `shader?` | `(shader? v)` | Shader handle |
| `texture?` | `(texture? v)` | Texture |
| `mesh3d?` | `(mesh3d? v)` | 3D mesh |
| `layer?` | `(layer? v)` | Layer |
| `composition?` | `(composition? v)` | Composition |
| `filter?` | `(filter? v)` | ImageFilter |
| `timeline?` | `(timeline? v)` | Timeline |
| `future?` | `(future? v)` | Future |

### 3.4 Type Conversion

| Function | Signature | Notes |
|----------|-----------|-------|
| `->int` | `(->int v)` | Convert to Int |
| `->double` | `(->double v)` | Convert to Double |
| `->string` | `(->string v)` | Convert to string |
| `string->number` | `(string->number s)` | Parse string as number |
| `number->string` | `(number->string n [radix])` | Number to string |
| `string->symbol` | `(string->symbol s)` | Create symbol from string |
| `symbol->string` | `(symbol->string sym)` | Get symbol's string name |
| `list->vector` | `(list->vector lst)` | List to vector |
| `vector->list` | `(vector->list vec)` | Vector to list |

### 3.5 List Operations

| Function | Signature | Notes |
|----------|-----------|-------|
| `cons` | `(cons a b)` | Pair constructor |
| `car` | `(car lst)` | First element |
| `cdr` | `(cdr lst)` | Rest (all but first) |
| `set-car!` | `(set-car! lst v)` | Mutate first element |
| `set-cdr!` | `(set-cdr! lst v)` | Mutate rest |
| `list` | `(list [v ...])` | Create list |
| `list*` | `(list* v ... last)` | Improper list (last arg becomes tail) |
| `length` | `(length lst)` | List length |
| `reverse` | `(reverse lst)` | Reverse list |
| `append` | `(append lst ...)` | Concatenate lists |
| `map` | `(map fn lst ...)` | Apply fn element-wise |
| `for-each` | `(for-each fn lst ...)` | Side effects, returns nil |
| `filter` | `(filter pred lst)` | Keep elements where pred truthy |
| `fold` | `(fold fn init lst)` | Left fold (foldl) |
| `fold-right` | `(fold-right fn init lst)` | Right fold |
| `any` | `(any pred lst)` | Any element satisfies pred? |
| `every` | `(every pred lst)` | Every element satisfies pred? |
| `find` | `(find pred lst)` | First element satisfying pred, or nil |
| `member` | `(member v lst)` | Find by equal?, returns sublist |
| `memq` | `(memq v lst)` | Like member but eq? |
| `assoc` | `(assoc key alist)` | Association list lookup |
| `assq` | `(assq key alist)` | Like assoc but eq? |
| `list-tail` | `(list-tail lst k)` | Sublist from kth |
| `list-ref` | `(list-ref lst k)` | kth element (0-indexed) |
| `take` | `(take lst n)` | First n elements |
| `drop` | `(drop lst n)` | All but first n |
| `take-while` | `(take-while pred lst)` | Prefix satisfying pred |
| `drop-while` | `(drop-while pred lst)` | Skip prefix satisfying pred |
| `concatenate` | `(concatenate lst-of-lsts)` | Flatten one level |
| `iota` | `(iota count [start] [step])` | Generate numeric range list |
| `random` | `(random [n])` | Random float [0,n) |

### 3.6 Vector Operations

| Function | Signature | Notes |
|----------|-----------|-------|
| `vector` | `(vector [v ...])` | Create vector |
| `make-vector` | `(make-vector n [fill])` | Vector of length n |
| `vector-length` | `(vector-length vec)` | Vector length |
| `vector-ref` | `(vector-ref vec idx)` | Element at index |
| `vector-set!` | `(vector-set! vec idx val)` | Mutate element |
| `vector-push!` | `(vector-push! vec val)` | Append (mutating) |
| `vector-pop!` | `(vector-pop! vec)` | Remove and return last |
| `vector-append` | `(vector-append vec ...)` | Concatenate vectors |
| `vector-map` | `(vector-map fn vec ...)` | Map over vectors, return vector |
| `vector->list` | `(vector->list vec)` | Convert to list |
| `list->vector` | `(list->vector lst)` | Convert from list |

### 3.7 HashMap Operations

| Function | Signature | Notes |
|----------|-----------|-------|
| `hashmap` | `(hashmap key val ...)` | Create hashmap |
| `hashmap-ref` | `(hashmap-ref m k [default])` | Lookup key |
| `hashmap-set!` | `(hashmap-set! m k v)` | Insert/update key |
| `hashmap-delete!` | `(hashmap-delete! m k)` | Remove key |
| `hashmap-keys` | `(hashmap-keys m)` | List of all keys |
| `hashmap-values` | `(hashmap-values m)` | List of all values |
| `hashmap->list` | `(hashmap->list m)` | List of (key . val) pairs |
| `hashmap-merge` | `(hashmap-merge m ...)` | Merge (last wins) |
| `hashmap-count` | `(hashmap-count m)` | Entry count |

### 3.8 String Operations

| Function | Signature | Notes |
|----------|-----------|-------|
| `string` | `(string [v ...])` | Create string from values |
| `string-length` | `(string-length s)` | Length in bytes |
| `string-ref` | `(string-ref s idx)` | Char at index |
| `string-append` | `(string-append s ...)` | Concatenate strings |
| `substring` | `(substring s start [end])` | Extract substring |
| `string=?` | `(string=? a b)` | String equality |
| `string-ci=?` | `(string-ci=? a b)` | Case-insensitive equality |
| `string<?` | `(string<? a b)` | Lexicographic < |
| `string>?` | `(string>? a b)` | Lexicographic > |
| `string-downcase` | `(string-downcase s)` | Lowercase |
| `string-upcase` | `(string-upcase s)` | Uppercase |
| `string-split` | `(string-split s [delim])` | Split by delimiter |
| `string-trim` | `(string-trim s)` | Strip whitespace |
| `string-contains?` | `(string-contains? s sub)` | Substring check |
| `string-prefix?` | `(string-prefix? s prefix)` | Prefix check |
| `string-suffix?` | `(string-suffix? s suffix)` | Suffix check |
| `format` | `(format template args...)` | Format string |

### 3.9 IO & Output

| Function | Signature | Notes |
|----------|-----------|-------|
| `display` | `(display v [port])` | Print (no newline) |
| `println` | `(println v ...)` | Print with newline |
| `pr` | `(pr v ...)` | Print readable |
| `prn` | `(prn v ...)` | Print readable + newline |
| `newline` | `(newline)` | Print newline |
| `read` | `(read [port])` | Read one S-expression |
| `read-line` | `(read-line [port])` | Read one line |
| `slurp` | `(slurp path)` | Read file to string |
| `current-time` | `(current-time)` | Time in seconds (float) |
| `sleep` | `(sleep seconds)` | Block |
| `exit` | `(exit [code])` | Exit process |

### 3.10 Polymorphic Accessors

| Function | Signature | Works On |
|----------|-----------|----------|
| `get` | `(get obj key [default])` | HashMap, List (by index), Vector, GO properties |
| `set-at!` | `(set-at! obj key val)` | HashMap, Vector (by index) |
| `length` | `(length obj)` | List, Vector, String, HashMap |
| `name` | `(name go)` | GraphicObject (shape type) |
| `color` | `(color go)` | GraphicObject (fill color) |

### 3.11 Sort & Name

| Function | Signature | Notes |
|----------|-----------|-------|
| `sort` | `(sort lst [less-fn])` | Stable sort; default `<` |
| `sorted?` | `(sorted? lst [less-fn])` | Check if sorted |
| `name` | `(name go)` | Get GO shape type name |
| `set-name!` | `(set-name! go symbol)` | Set GO name |

### 3.12 Threading

| Function | Signature | Notes |
|----------|-----------|-------|
| `->` | `(-> expr forms...)` | Thread-first (special form) |
| `->>` | `(->> expr forms...)` | Thread-last (special form) |

### 3.13 Threading & Concurrency

| Function | Signature | Notes |
|----------|-----------|-------|
| `future` | `(future body...)` | Execute in new thread, returns future |
| `future?` | `(future? v)` | Future predicate |
| `deref` | `(deref f)` | Block until complete, return value |
| `touch` | `(touch f)` | Alias for deref |
| `wait` | `(wait f [timeout-ms])` | Wait with optional timeout |
| `realized?` | `(realized? f)` | Check if future is done |
| `pmap` | `(pmap fn lst ...)` | Parallel map |
| `pmap-basic` | `(pmap-basic fn lst ...)` | Simplified parallel map |
| `pfor` | `(pfor (var iterable) body...)` | Parallel for comprehension |
| `thread` | `(thread body...)` | Low-level thread spawn |
| `thread-sleep` | `(thread-sleep ms)` | Sleep current thread |
| `current-thread-id` | `(current-thread-id)` | Return thread ID |
| `make-channel` | `(make-channel)` | Create channel |
| `channel?` | `(channel? v)` | Channel predicate |
| `channel-send` | `(channel-send ch val)` | Send (blocks if full) |
| `channel-recv` | `(channel-recv ch)` | Receive (blocks if empty) |
| `channel-try-send` | `(channel-try-send ch val)` | Non-blocking send |
| `channel-try-recv` | `(channel-try-recv ch)` | Non-blocking receive |
| `channel-close` | `(channel-close ch)` | Close channel |

### 3.14 Backend Control

| Function | Signature | Notes |
|----------|-----------|-------|
| `set-backend!` | `(set-backend! name)` | Set render backend (must precede canvas) |
| `current-backend` | `(current-backend)` | Return current backend name |
| `list-backends` | `(list-backends)` | List all registered backends |
| `backend-capabilities` | `(backend-capabilities)` | Return capability list |
| `backend-available?` | `(backend-available? name)` | Check if backend is available |

### 3.15 Canvas Operations

| Function | Signature | Notes |
|----------|-----------|-------|
| `canvas` | `(canvas w h [:bg color])` | Create canvas. :bg default "#FFFFFF" |
| `sprite-canvas` | `(sprite-canvas w h [:bg] [:anchor] [:padding])` | Sprite canvas for spritesheet |
| `clear-canvas` | `(clear-canvas)` | Clear objects from current canvas |
| `add` | `(add [canvas] go)` | Add object to canvas (z-order: later = above) |
| `render` | `(render filename [:fps n] [:format fmt] [:duration d])` | Render. Format from extension (.png/.gif) |
| `render-set` | `(render-set name :content go [:scales] [:base-size] [:format])` | Multi-resolution render |
| `render-spritesheet` | `(render-spritesheet fn sprites... [:cols] [:cell-w] [:cell-h] [:padding] [:bg])` | Render spritesheet |
| `render-to-texture` | `(render-to-texture w h go)` | Render GO to texture |

**Output path policy**: relative output filenames resolve against the `.pml` source directory unless `-o DIR` is given, in which case they go under `DIR` with subdirectories preserved (`..` escaping `DIR` is rejected). Absolute output paths are used as-is; relative `-o` paths resolve against the launch working directory. All render entry points create missing parent directories automatically, and `composition-render`/`composition-animate`/`project-render-all` honor `-o` unless an explicit `:output-dir` is provided.

### 3.16 Shape Constructors

Common keyword args: `:fill`, `:stroke`, `:stroke-width`, `:opacity`/`:op`, `:blend-mode`, `:roughness` (0-2), `:bowing` (0-2), `:seed`, `:fill-style`, `:stroke-align` (center/inside/outside), `:style`.

| Function | Signature | Notes |
|----------|-----------|-------|
| `circle` | `(circle cx cy r [:fill] [:stroke])` | Circle at center |
| `rect` | `(rect x y w h [:rx])` | Rectangle, optional corner radius |
| `ellipse` | `(ellipse cx cy rx ry [:fill] [:stroke])` | Ellipse |
| `line` | `(line x1 y1 x2 y2 [:stroke] [:stroke-width])` | Line segment |
| `polygon` | `(polygon points [:fill] [:stroke] [:edge-noise] [:edge-mask] [:edge-seed] [:edge-subdiv] [:corner-radius] [:corner-mask])` | Polygon. Points: `((x y)...)` or `(x1 y1 x2 y2...)` |
| `path` | `(path [:d svg-string] [:fill] [:stroke])` | SVG path |
| `text` | `(text x y content [:fill] [:font-size] [:font-family] [:align 'left\|'center\|'right])` | Text |
| `group` | `(group children...)` | Group multiple objects |
| `image` | `(image x y w h :path filepath)` | Raster image from file |
| `mesh` | `(mesh vertices triangles [:fill] [:stroke])` | Mesh from vertices + triangles |

### 3.17 Color Functions

| Function | Signature | Notes |
|----------|-----------|-------|
| `color/rgb` | `(color/rgb r g b)` | 0-255 integer components |
| `color/rgba` | `(color/rgba r g b a)` | a is 0-255 int or 0.0-1.0 float |
| `color/lerp` | `(color/lerp c1 c2 t)` | Blend between two hex colors |
| `color/lighten` | `(color/lighten c amount)` | Lighten by 0-255 |
| `color/darken` | `(color/darken c amount)` | Darken by 0-255 |
| `color/desaturate` | `(color/desaturate c amount)` | Desaturate towards gray |

### 3.18 Gradient Functions

All return Gradient objects for use with shape `:fill-gradient` keyword.

| Function | Signature | Notes |
|----------|-----------|-------|
| `linear-gradient` | `(linear-gradient '((pos color)...) [:x1] [:y1] [:x2] [:y2] [:tile-mode])` | Linear gradient (0-1 coords) |
| `radial-gradient` | `(radial-gradient '((pos color)...) [:cx] [:cy] [:r] [:tile-mode])` | Radial gradient |
| `sweep-gradient` | `(sweep-gradient '((pos color)...) [:cx] [:cy] [:start-angle] [:end-angle] [:tile-mode])` | Sweep gradient |

**:tile-mode values:** `"clamp"` (default), `"repeat"`, `"mirror"`, `"decal"`

### 3.19 Object Style Functions

All return modified copies of GraphicObjects (immutable).

| Function | Signature | Notes |
|----------|-----------|-------|
| `fill` | `(fill go color)` | Set fill color |
| `stroke` | `(stroke go color)` | Set stroke color |
| `no-fill` | `(no-fill go)` | Remove fill |
| `no-stroke` | `(no-stroke go)` | Remove stroke |
| `stroke-width` | `(stroke-width go w)` | Set stroke width |
| `opacity` | `(opacity go v)` | Set opacity (0.0-1.0) |
| `with-blend-mode` | `(with-blend-mode go mode)` | Set blend mode |
| `with-transform` | `(with-transform go [:transform matrix])` | Apply transform |
| `with-style` | `(with-style go style-name)` | Apply named style |
| `with-fill-gradient` | `(with-fill-gradient go gradient)` | Apply gradient fill |
| `with-roughness` | `(with-roughness go r [:bowing] [:seed])` | Set rough style |
| `translate-object` | `(translate-object go tx ty)` | Translate |
| `rotate-object` | `(rotate-object go angle-deg)` | Rotate (degrees) |
| `scale-object` | `(scale-object go sx [sy])` | Scale |
| `set-size` | `(set-size go w h)` | Resize |

**Blend modes:** `normal` `multiply` `screen` `overlay` `darken` `lighten` `color-dodge` `color-burn` `hard-light` `soft-light` `difference` `exclusion` `hue` `saturation` `color` `luminosity`

### 3.20 Transform Functions

| Function | Signature | Notes |
|----------|-----------|-------|
| `translate` | `(translate x y)` | Translation matrix |
| `rotate` | `(rotate deg)` | Rotation matrix (degrees) |
| `scale` | `(scale x y)` | Scale matrix |
| `shear` | `(shear shx shy)` | Skew/shear matrix |
| `identity-matrix` | `(identity-matrix)` | Identity matrix |
| `compose` | `(compose t1 t2)` | Compose: apply t2 then t1 |
| `matrix-inverse` | `(matrix-inverse t)` | Inverse (or nil if singular) |
| `matrix-apply` | `(matrix-apply t x y)` | Apply to point, returns (x' y') list |

### 3.21 Clip Functions

| Function | Signature | Notes |
|----------|-----------|-------|
| `with-clip` | `(with-clip go clip-shape)` | Special form. Clip rendering to region. |

### 3.22 Shader System

All functions operating on shader handles (opaque integer IDs managed by backend).

**Compilation & Application:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `shader` | `(shader sksl-string)` | Compile SkSL source, return handle |
| `apply-shader!` | `(apply-shader! go handle [:coordinate-space :local\|:world] [:blend-mode mode])` | Bind shader to object |
| `apply-uniforms` | `(apply-uniforms handle uniform-data)` | New handle with uniform data bound |
| `uniform-float` | `(uniform-float handle name val)` | Set single float uniform |

**Uniform Data:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `make-uniforms` | `(make-uniforms float ...)` | Pack floats into uniform data |
| `uniform-float` | `(uniform-float handle name val)` | Convenience: set one float |
| `shader-uniforms` | `(shader-uniforms handle)` | Introspect: `(name type offset size)` list |
| `shader-validate` | `(shader-validate handle uniform-data)` | Check compatibility |

**Introspection:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `shader-uniforms` | `(shader-uniforms handle)` | List uniform declarations |
| `shader-children` | `(shader-children handle)` | List child shader slots |
| `eval-shader` | `(eval-shader handle x y)` | Sample shader at pixel, returns (r g b a) |

**Noise Generators (return shader handles):**

| Function | Signature | Notes |
|----------|-----------|-------|
| `noise-fractal` | `(noise-fractal [:freq-x] [:freq-y] [:octaves] [:seed] [:tile-w] [:tile-h] [:lacunarity] [:persistence])` | Perlin fractal noise |
| `noise-turbulence` | `(noise-turbulence [:freq-x] [:freq-y] [:octaves] [:seed] [:tile-w] [:tile-h] [:lacunarity] [:persistence])` | Turbulence noise (sharper) |
| `noise-voronoi` | `(noise-voronoi [:cell-size] [:seed] [:jitter])` | Voronoi/cell noise |
| `noise-warp` | `(noise-warp base warp [:amount] [:freq])` | Domain warp |
| `noise-blend` | `(noise-blend a b [:mode] [:weight])` | Blend two noises |
| `quantize-noise` | `(quantize-noise handle :levels '((threshold color)...))` | Quantize to color bands |

**Shader Composition (GPU-side):**

| Function | Signature | Notes |
|----------|-----------|-------|
| `compose-with-child` | `(compose-with-child wrapper-sksl child [:uniforms uniform-data])` | Wrap child shader in GPU pipeline |
| `compose-with-children` | `(compose-with-children wrapper-sksl children [:uniforms uniform-data])` | Wrap multiple children |

**Uniform Animation:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `uniform-animate` | `(uniform-animate handle name from to duration [:ease] [:loop?] [:yoyo?] [:delay])` | Animate shader uniform |

### 3.23 Texture System

| Function | Signature | Notes |
|----------|-----------|-------|
| `define-texture` | `(define-texture name (w h) body...)` | Special form; named texture |
| `texture-map` | `(texture-map shape :source tex [:mode] [:wrap-x] [:wrap-y] [:filter] [:uv-vertices] [:edge-blend] [:perspective-correction])` | Apply texture to shape |
| `render-to-texture` | `(render-to-texture w h go)` | Render GO to texture |
| `texture?` | `(texture? v)` | Predicate |
| `texture-width` | `(texture-width tex)` | Width in pixels |
| `texture-height` | `(texture-height tex)` | Height in pixels |
| `texture-id` | `(texture-id tex)` | Stable cache ID |
| `texture-wrap!` | `(texture-wrap! tex :x mode :y mode)` | Modify wrap mode |
| `texture-filter!` | `(texture-filter! tex :mode :linear\|:nearest)` | Modify filter |

**texture-map mode:** `:planar`, `:harmonic` (default), `:explicit`

### 3.24 Tilemap System

| Function | Signature | Notes |
|----------|-----------|-------|
| `tilemap` | `(tilemap data tileset :tile-w :tile-h [:pos-x] [:pos-y] [:scale] [:mode :orthogonal\|:isometric])` | Create tilemap |
| `tile-info` | `(tile-info tileset x y)` | Tile metadata |
| `tile-properties` | `(tile-properties tileset id)` | Get tile properties |
| `find-tile` | `(find-tile tileset name)` | Find tile by name |
| `tileset` | `(tileset image-path :tile-w :tile-h [:cols] [:rows] [:margin] [:spacing])` | Create tileset from spritesheet |
| `tileset-image` | `(tileset-image tileset idx)` | Extract tile image |
| `tileset-tile-count` | `(tileset-tile-count tileset)` | Number of tiles |
| `dualgrid-tilemap` | `(dualgrid-tilemap data tileset :tile-w :tile-h [:pos-x] [:pos-y] [:scale])` | Dual-grid tilemap |
| `dualgrid-tileset` | `(dualgrid-tileset base-image variants... [:tile-w] [:tile-h] [:cols])` | Create dual-grid tileset |

### 3.25 Render Channels

| Function | Signature | Notes |
|----------|-----------|-------|
| `render-channels` | `(render-channels go :output prefix [:width] [:height] [:channels '(albedo specular normal)] [:bg])` | Multi-channel render |

### 3.26 Multi-Texture

| Function | Signature | Notes |
|----------|-----------|-------|
| `multi-texture-map` | `(multi-texture-map shape textures [:blend-mode] [:opacity] [:mask])` | Blend multiple textures |
| `multi-texture-layer` | `(multi-texture-layer textures [:size] [:blend-mode])` | Layered texture composition |

### 3.27 Perturb / Rough Style

| Function | Signature | Notes |
|----------|-----------|-------|
| `perturb-polygon` | `(perturb-polygon points seed [:noise-amount] [:subdivisions] [:corner-radius])` | Apply edge noise |
| `perturb-points` | `(perturb-points points seed [:noise-amount])` | Perturb individual points |

### 3.28 Filter System

All return ImageFilter objects. Chain with `filter-chain`.

| Function | Signature | Notes |
|----------|-----------|-------|
| `filter` | `(filter go image-filter)` | Apply filter to GO |
| `filter-chain` | `(filter-chain go filter ...)` | Chain multiple filters |
| `filter?` | `(filter? v)` | Predicate |
| `blur` | `(blur sigma-x [sigma-y])` | Gaussian blur |
| `drop-shadow` | `(drop-shadow dx dy sigma color [:inset])` | Drop shadow |
| `inner-shadow` | `(inner-shadow dx dy sigma color)` | Inner shadow |
| `glow` | `(glow sigma color)` | Outer glow |
| `inner-glow` | `(inner-glow sigma color)` | Inner glow |
| `bevel` | `(bevel width [:direction 'inner\|'outer])` | Bevel/emboss |
| `color-filter` | `(color-filter go brightness contrast saturation hue)` | Color adjustment (±1.0) |
| `color-curves` | `(color-curves go shadows midtones highlights)` | Tone curve |
| `color-ls` | `(color-ls go levels)` | Levels adjustment |
| `color-threshold` | `(color-threshold go threshold)` | Threshold/binarize |
| `mosaic` | `(mosaic go tile-size)` | Pixelate/mosaic |
| `noise-filter` | `(noise-filter go amount)` | Add noise |
| `edge-detect` | `(edge-detect go)` | Edge detection |
| `sharpen` | `(sharpen go amount)` | Sharpen |
| `convolution` | `(convolution go kernel [:normalize] [:bias])` | Custom convolution kernel |
| `layer-style` | `(layer-style go style-name [:filters] [:blending])` | Pre-configured layer style |

### 3.29 Layer / Composition System

| Function | Signature | Notes |
|----------|-----------|-------|
| `make-layer` | `(make-layer name go)` | Create compositing layer |
| `make-group` | `(make-group name layers...)` | Layer group |
| `make-composition` | `(make-composition name w h [:bg])` | Composition canvas |
| `composition-add` | `(composition-add comp layer [[:parent] [:index]])` | Add layer to composition |
| `layer-with` | `(layer-with layer [:blend-mode] [:opacity] [:visible] [:mask] [:filters] [:effects])` | Configure layer |
| `composition-render` | `(composition-render comp [:filename path])` | Render composition |
| `composition-animate` | `(composition-animate comp [:fps] [:duration])` | Render animation frames |
| `project-render-all` | `(project-render-all)` | Render all registered compositions |
| `layer?` | `(layer? v)` | Layer predicate |
| `composition?` | `(composition? v)` | Composition predicate |

### 3.30 Animation System

| Function | Signature | Notes |
|----------|-----------|-------|
| `animate` | `(animate target prop from to dur [:ease] [:delay] [:loop?] [:yoyo?])` | Animate object property |
| `play` | `(play [timeline])` | Start/resume timeline |
| `stop` | `(stop [timeline])` | Stop |
| `pause` | `(pause [timeline])` | Pause |
| `seek` | `(seek timeline time)` | Seek to time |
| `animation-state` | `(animation-state [timeline])` | Get state |
| `every-frame` | `(every-frame fn)` | Per-frame callback |
| `parallel` | `(parallel anims...)` | Run in parallel |
| `sequence` | `(sequence anims...)` | Run in sequence |
| `uniform-animate` | `(uniform-animate handle name from to duration...)` | Animate shader uniform |

### 3.31 3D Graphics

| Function | Signature | Notes |
|----------|-----------|-------|
| `camera` | `(camera [:pos] [:target] [:up] [:fov] [:near] [:far] [:orthographic?] [:ortho-size])` | 3D camera |
| `cube3d` | `(cube3d [:size] [:fill] [:stroke])` | 3D cube |
| `sphere3d` | `(sphere3d [:radius] [:slices] [:stacks] [:fill] [:stroke])` | 3D sphere |
| `cylinder3d` | `(cylinder3d [:radius] [:height] [:slices] [:fill] [:stroke])` | 3D cylinder |
| `cone3d` | `(cone3d [:radius] [:height] [:slices] [:fill] [:stroke])` | 3D cone |
| `plane3d` | `(plane3d [:width] [:height] [:fill] [:stroke])` | 3D plane |
| `mesh3d` | `(mesh3d vertices faces [:fill] [:stroke] [:normals])` | Custom 3D mesh |
| `rotate-x` | `(rotate-x deg)` | X-axis rotation |
| `rotate-y` | `(rotate-y deg)` | Y-axis rotation |
| `rotate-z` | `(rotate-z deg)` | Z-axis rotation |
| `translate3d` | `(translate3d x y z)` | 3D translation |
| `scale3d` | `(scale3d x y z)` | 3D scaling |
| `mesh3d?` | `(mesh3d? v)` | Predicate |
| `mesh3d-vertices` | `(mesh3d-vertices mesh)` | Get vertices |
| `mesh3d-faces` | `(mesh3d-faces mesh)` | Get face indices |
| `mesh3d-transform` | `(mesh3d-transform mesh matrix)` | Apply transform |

### 3.32 Sprites / Character System

**Style Registry:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `define-style` | `(define-style name spec)` | Define named style |
| `style-ref` | `(style-ref name)` | Look up style |
| `use-style` | `(use-style style-spec go)` | Apply style to object |

**Palette System:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `define-palette` | `(define-palette name entries)` | Define color palette |
| `palette-ref` | `(palette-ref name)` | Look up palette |

**Character Components:**

| Function | Signature | Notes |
|----------|-----------|-------|
| `head` | `(head style direction expression)` | Character head |
| `body` | `(body style pose)` | Character body |
| `eyes` | `(eyes style expression)` | Character eyes |
| `mouth` | `(mouth style expression)` | Character mouth |
| `hair` | `(hair style)` | Character hair |
| `outfit` | `(outfit style)` | Character outfit |
| `weapon` | `(weapon style type)` | Held item/weapon |
| `character` | `(character config)` | Assemble character (stdlib) |

### 3.33 Asset / Bitmap I/O

| Function | Signature | Notes |
|----------|-----------|-------|
| `load-image` | `(load-image path [:width] [:height])` | Load image from file |
| `load-image-into-canvas` | `(load-image-into-canvas path [:width] [:height])` | Load image as canvas bg |
| `bitmap->texture` | `(bitmap->texture bitmap)` | Bitmap to texture |
| `bitmap->canvas` | `(bitmap->canvas bitmap)` | Bitmap as canvas |
| `bitmap-tile` | `(bitmap-tile bitmap x y w h)` | Extract tile region |
| `bitmap-crop` | `(bitmap-crop bitmap x y w h)` | Crop bitmap |
| `bitmap-resize` | `(bitmap-resize bitmap w h)` | Resize bitmap |
| `bitmap-save` | `(bitmap-save bitmap path)` | Save to file |
| `asset-path` | `(asset-path name)` | Resolve asset path |
| `identify-bitmap` | `(identify-bitmap path)` | Get bitmap metadata |
| `image-info` | `(image-info path)` | Get image dimensions/format |

---

## 4. Standard Library

12 modules in `stdlib/`. Import relative to file location.

### 4.1 `sugar.pml`
Provides: `defn`, `defconst`, `doto`

| Function | Signature | Notes |
|----------|-----------|-------|
| `defn` | `(defn name (params...) body...)` | Shorthand for `(define (name params) body...)` |
| `defconst` | `(defconst name value)` | Shorthand for `(define name value)` |
| `doto` | `(doto val form...)` | Thread val through forms, return val |

```pml
(import "sugar")
(defn greet (name) (string "Hello, " name))
(doto (canvas 200 200)
  (add (circle 100 100 50 :fill "#f00"))
  (render "out.png"))
```

### 4.2 `color.pml`
Provides: `lerp`, `lighten`, `darken`, `desaturate`, `#rgb`, `#hsl`, `#pt`, `#rect`

| Function | Signature | Notes |
|----------|-----------|-------|
| `lerp` | `(lerp c1 c2 t)` | Blend hex colors |
| `lighten` | `(lighten c amount)` | Lighten hex color |
| `darken` | `(darken c amount)` | Darken hex color |
| `desaturate` | `(desaturate c amount)` | Desaturate hex color |
| `#rgb` | `(#rgb r g b)` | Reader macro: create hex from 0-255 RGB |
| `#hsl` | `(#hsl h s l)` | Reader macro: create hex from HSL |
| `#pt` | `(#pt x y)` | Reader macro: create point pair |
| `#rect` | `(#rect x y w h)` | Reader macro: create rectangle |

### 4.3 `math.pml`
Provides: `clamp`, `lerp`, `normalize`, `remap`, `distance`, `sign`

| Function | Signature | Notes |
|----------|-----------|-------|
| `clamp` | `(clamp v min max)` | Clamp to range |
| `lerp` | `(lerp a b t)` | Linear interpolation |
| `normalize` | `(normalize v min max)` | Map to 0.0-1.0 |
| `remap` | `(remap v from-min from-max to-min to-max)` | Remap between ranges |
| `distance` | `(distance x1 y1 x2 y2)` | 2D distance (approx) |
| `sign` | `(sign x)` | Return -1, 0, or 1 |

### 4.4 `range.pml`
Provides: `range`

`(range n)` → 0..n-1, `(range s e)` → s..e-1, `(range s e step)` → step-based

### 4.5 `easing.pml`
Provides: `linear`, `quad-in`, `quad-out`, `cubic-in`, `cubic-out`, `sin-in`, `sin-out`, `bounce`

All take float `t` (0.0-1.0), return eased value.

### 4.6 `shapes.pml`
Provides: `centered-rect`, `diamond`, `arrow`

| Function | Notes |
|----------|-------|
| `centered-rect` | `(centered-rect cx cy w h [:fill] [:stroke] [:rx])` |
| `diamond` | `(diamond cx cy size [:fill] [:stroke])` |
| `arrow` | `(arrow cx cy size dir [:fill] [:stroke])` |

### 4.7 `filter.pml`
Provides: `->filter` — filter pipeline macro

### 4.8 `composition.pml`
Provides: `with-composition` — create comp, add layers, render inline

### 4.9 `destructure.pml`
Provides: `let-dest` — flat list destructuring bind

### 4.10 `iteration.pml`, `threading.pml`
Re-export C++ builtins.

### 4.11 `sprites/character.pml`
Provides: `character` — assemble full character from config

---

## 5. Syntax Sugar & Reader Macros

| Sugar | Expansion | Notes |
|-------|-----------|-------|
| `'expr` | `(quote expr)` | Prevent evaluation |
| `` `expr `` | `(quasiquote expr)` | Template with unquote holes |
| `,expr` | `(unquote expr)` | Evaluate inside quasiquote |
| `,@expr` | `(unquote-splicing expr)` | Splice list inside quasiquote |
| `#(body...)` | `(lambda (%1 %2 ...) body...)` | Anonymous fn shorthand |
| `#rgb r g b` | (reader macro) | Hex color from RGB (color.pml) |
| `#hsl h s l` | (reader macro) | Hex color from HSL (color.pml) |
| `#pt x y` | (reader macro) | Point pair (color.pml) |
| `#rect x y w h` | (reader macro) | Rectangle tuple (color.pml) |
| `#t` | boolean true | |
| `#f` | boolean false | |
| `nil` | `'()` | Empty list / null |

---

## 6. Error Handling

### 6.1 Error Types

| Error | Description |
|-------|-------------|
| `type_error(msg)` | Wrong argument type |
| `syntax_error(msg)` | Invalid syntax |
| `unbound_error(msg)` | Unbound variable |
| `arity_error(msg)` | Wrong argument count |
| `import_error(msg)` | Module import failure |

### 6.2 Handling

**`with-exception-handler`** — catch and handle:
```pml
(with-exception-handler
  (lambda (msg) "handled")
  (/ 1 0))  ; → "handled"
```

**`assert`** — guard conditions:
```pml
(assert (number? x) "x must be a number")
```

---

## 7. Common Patterns & Idioms

### Basic Image
```pml
(set-backend! "skia")
(canvas 400 300 :bg "#1a1a2e")
(add (circle 200 150 100 :fill "#e94560" :stroke "#fff" :stroke-width 3))
(render "output.png")
```

### Iterative Drawing (dotimes)
```pml
(dotimes (i 12)
  (let ((angle (* i 30)))
    (add (with-transform (rect -2 -80 4 80 :fill "#ffe066")
           :transform (compose (translate 200 200) (rotate angle))))))
```

### List Comprehension
```pml
(for-comp (x (range 4)) (y (range 4))
  (circle (+ 40 (* x 80)) (+ 40 (* y 80)) 30
    :fill (color/rgb (* x 60) (* y 60) 200)))
```

### Module Organization
```pml
;; shapes.pml
(provide rounded-box)
(defn rounded-box (x y w h)
  (rect x y w h :rx 8 :fill "#74b9ff"))

;; main.pml
(import "shapes" :prefix s)
(set-backend! "skia") (canvas 400 400)
(add (s/rounded-box 50 50 100 100))
(render "out.png")
```

### Threading Pipeline
```pml
(import "sugar") (import "math")
(-> 5 (+ 3) (* 2) (clamp 0 10))  ; → 10
```

### Shader + Noise
```pml
(define base (noise-fractal :seed 42 :octaves 6 :freq-x 0.008))
(define warp (noise-turbulence :seed 99 :octaves 3))
(define warped (noise-warp base warp :amount 40.0 :freq 0.006))
(add (apply-shader! (rect 0 0 400 400) warped))
```

### Animation Loop
```pml
(define c (canvas 400 400 :bg "#1a1a2e"))
(define ball (circle 50 200 30 :fill "#e94560"))
(add c ball)
(animate ball "x" 50 350 2.0 :ease "ease-in-out")
(animate ball "y" 200 100 1.0 :yoyo? #t)
(render "animation.gif" :fps 30 :duration 3.0)
```

### Layer Composition
```pml
(let ((bg (make-layer "bg" (rect 0 0 400 400 :fill "#2d3436")))
      (fg (make-layer "fg" (circle 200 200 80 :fill "#e94560")))
      (comp (make-composition "scene" 400 400)))
  (composition-add comp bg)
  (composition-add comp fg)
  (composition-render comp :filename "composited.png"))
```

### Filter Pipeline
```pml
(-> (circle 200 200 100 :fill "#e94560")
  (filter-chain
    (drop-shadow 4 4 8 "#00000080")
    (glow 8 "#ff6b6b")
    (blur 2)))
```

---

## 8. CLI Reference

```
pml.exe [file] [options]
```

| Option | Description |
|--------|-------------|
| *(no args)* | Start REPL |
| `file.pml` | Execute file |
| `-o, --output-dir DIR` | Output directory for rendered files |
| `-w, --watch` | Watch file for changes and auto-re-render |
| `--json` | JSON result document on stdout |
| `--scene` | Emit the editor-protocol scene document (implies `--json`) |
| `--stdin` | Read PML source from standard input |
| `--filename PATH` | Logical filename for `--stdin` (imports, spans, diagnostics resolve against it) |
| `--check` | Parse and evaluate for errors without rendering |
| `-h, --help` | Print usage and the version banner |

There is no `--version` flag; the banner in `--help` prints the version.

### 8.1 `pml project` subcommands

```
pml project <command> [options]
```

| Command | Purpose | Notable options |
|---------|---------|-----------------|
| `build` | Render every asset in a manifest, publish atomically | `--filter GLOB`, `--out DIR`, `--no-cache`, `--jobs N`, `--preview`, `--strict`, `--golden off\|check\|update` |
| `validate` | Diagnostics only; `--rendered` re-renders into staging and runs the quality rules | `--filter GLOB`, `--rendered`, `--strict` |
| `baseline` | Accept the current renders as the new golden baseline | `--filter GLOB` |
| `describe` | Expanded job list (template, params, size, outputs) | `--filter GLOB` |
| `inspect` | Fully resolved view of one asset | `ASSET_ID` |
| `preview` | Build plus `_preview` contact sheets / strips | `--sheet NAME\|FAMILY`, `--scale N`, `--background MODE` |
| `init` | Scaffold a new project | `--style NAME`, `--families LIST` |

All subcommands accept `--manifest PATH` (default `pml.project.json`) and `--json`. Exit code is non-zero when any diagnostic has `severity == "error"`.

### 8.2 MCP server (`pml-mcp.exe`)

15 tools: `build_project`, `validate_project`, `describe_project`, `inspect_asset`, `get_contact_sheet`, `list_styles`, `describe_style`, `list_templates`, `describe_template`, `inspect_pml`, `execute_pml`, `render_sprite`, `validate`, `list_components`, `preview_params`. Build/validate default to a `pml.build.summary/1` summary; pass `details: true` for the full `pml.assets/1` report.

---

## 9. Project asset pipeline

A manifest (`pml.project.json`, `schema: pml.project/1`) drives asset batches through the built-in templates in `stdlib/assets/`:

```
manifest → template descriptors → resolved jobs → render (jobs) → rules → golden → publish
                                                            ↘ atlases, contact sheets, engine metadata
```

- Template root resolution: `PML_STDLIB_DIR` env → `stdlib/assets` beside the executable → `../stdlib/assets` / `../../stdlib/assets` → build-time path → `<cwd>/stdlib/assets`. A packaged binary therefore needs nothing but its own `stdlib/` folder.
- Built-in templates: `icon.item`, `prop.object`, `tile.terrain`, `ui.panel`, `ui.button`, `ui.slot`, `character.hero`, `vfx.fx`.
- Outputs land under `out/`: `<family>/<asset>.png`, `_preview/contact-<family>.png`, `_preview/strip-<family>.png`, `_sheets/<atlas>.*` (PNG + `pml.atlas/1` + Aseprite + TexturePacker + Godot `SpriteFrames`), `assets.json`, `.cache/ledger.json`, `.baseline/manifest.json`.
- Rule groups: `image.*`, `animation.*`, `metadata.*`, plus `style.check.palette`, `asset.margin.violation`, `project.*` and `golden.*`.

---

## 10. Documentation map

| Topic | Document |
|-------|----------|
| Manifest / style / template / atlas / assets contracts | `docs/PROJECT_FORMAT.md`, `schemas/*.schema.json` |
| Built-in template parameters and implementation conventions | `docs/TEMPLATES.md` |
| Atlas, Aseprite, Godot / TexturePacker import | `docs/EXPORTS.md` |
| Reference asset pack scope and art review rubric | `docs/REFERENCE_PACK.md` |
| Build and parallelism performance numbers | `docs/PERFORMANCE.md` |
| Editor protocol `pml.editor/1` | `docs/EDITOR_PROTOCOL.md` |
| Milestones and current status | `docs/PROJECT_PLAN.md` |
| VSIX packaging and binary distribution | `pml-vscode/README-PACKAGING.md`, `tools/prepare-vsix.ps1` |
| Agent skill (pipeline-first walkthrough) | `.claude/skills/pml-image/SKILL.md` |

---

*End of PML v0.4.0 Reference. For implementation details, see source under `src/pml/` and tests under `tests/`.*
