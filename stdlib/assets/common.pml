;; Shared helpers for built-in PML project templates (M1-M3).
;; The palette lint is strict, so every template draws with palette colours plus
;; their anti-aliased blends; geometry helpers here stay style-agnostic.

(define (ii v) (->int (round v)))

(define (r x y w h col)
  (let ((x0 (ii x))
        (y0 (ii y))
        (w0 (max 1 (ii w)))
        (h0 (max 1 (ii h))))
    (rect x0 y0 w0 h0 :fill col)))

(define (clamp v lo hi)
  (if (< v lo) lo (if (> v hi) hi v)))

(define (margin-px)
  (let ((m (style-token "constraints.margin")))
    (if (number? m) (ii m) 0)))

;; Rounded rectangle: rx comes from the style pack, capped to half the box.
;; Called as (rr x y w h col) for square corners or (rr x y w h rad col).
(define (rr x y w h rad &optional (col #f))
  (let* ((has-col (string? col))
         (radv (if has-col rad 0))
         (colv (if has-col col rad))
         (x0 (ii x))
         (y0 (ii y))
         (w0 (max 1 (ii w)))
         (h0 (max 1 (ii h)))
         (rad0 (max 0 (min (ii radv) (quotient (min w0 h0) 2)))))
    (rect x0 y0 w0 h0 :rx rad0 :fill colv)))

;; Corner radius for UI chrome: prefer ui.cornerRadius, fall back to shape.*
(define (ui-radius limit)
  (let* ((u (style-token "ui.cornerRadius"))
         (s (style-token "shape.cornerRadius"))
         (v (if (number? u) u (if (number? s) s 0))))
    (clamp (ii v) 0 (max 0 (ii limit)))))

;; Outline width as an integer at least 1px.
(define (outline-px)
  (let ((v (style-token "shape.outlineWidth")))
    (if (number? v) (max 1 (ii v)) 1)))

;; nth entry of a ramp token, clamped to the available stops.
(define (ramp path index)
  (let* ((stops (palette-ramp path))
         (n (length stops))
         (i (clamp index 0 (- n 1))))
    (list-ref stops i)))

;; A drawable no-op so conditional branches can stay 1:1 without (group).
(define (nothing)
  (path :d "M 0 0 L 0 0 Z" :fill "none" :stroke "none" :stroke-width 0))

(provide ii r rr clamp margin-px ui-radius outline-px ramp nothing)