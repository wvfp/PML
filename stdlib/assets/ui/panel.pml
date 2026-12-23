; ui.panel — framed panel with title band, content well and safe text rows
;
; Geometry is relative to the asset size so the small (96x64) and large
; (160x96) variants share one design. Borders are filled rings rather than
; centred strokes so the art never bleeds into the style margin.

(import "../common.pml" as c)

(define (entry &key (textSafe #t))
  (let* ((W (asset-width))
         (H (asset-height))
         (m (c/margin-px))
         (ow (c/outline-px))
         (rad (c/ui-radius 8))
         (stroke (style-token "ui.panelStroke"))
         (fill (style-token "ui.panelFill"))
         (text-col (style-token "ui.text"))
         (shadow (palette-role "shadow"))
         (hl (palette-role "highlight"))
         (primary-mid (c/ramp "primary" 1))
         (primary-dark (c/ramp "primary" 0))
         (primary-light (c/ramp "primary" 2))
         (panel-dark (c/ramp "panel" 0))
         (panel-light (c/ramp "panel" 2))
         (x m)
         (y m)
         (w (- W (* m 2)))
         (h (- H (* m 2)))
         (x2 (- (+ x w) ow))
         (y2 (- (+ y h) ow))
         (hh (c/clamp (c/ii (* h 0.26)) (+ rad 8) (- h (* 3 rad))))
         (pad (c/clamp (c/ii (* w 0.06)) 4 9))
         (line-h (max 2 (c/ii (/ h 18))))
         (gap (max 3 (c/ii (/ h 16))))
         (content-y (+ y ow hh 1 pad))
         (content-h (- (- y2 pad) content-y))
         (rows (c/clamp (quotient (+ content-h gap) (+ line-h gap)) 1 4))
         (bar-w (- w (* pad 2) (* ow 2)))
         (widths (list 0.62 1.0 0.48 0.86))
         (title-w (c/ii (* w 0.42)))
         (dot (max 4 (c/ii (/ hh 2.4)))))

    ; Rows are laid out top-down; the last one is short so the block reads as a
    ; paragraph rather than a ladder of equal bars.
    (define (text-row i)
      (let* ((frac (list-ref widths (min i 3)))
             (bw (max 8 (c/ii (* bar-w frac))))
             (by (+ content-y (* i (+ line-h gap)))))
        (c/rr (+ x pad ow) by bw line-h (quotient line-h 2)
              (if (= i 0) text-col (c/ramp "neutral" 0)))))

    (define (rows-out)
      (map text-row (range 0 rows)))

    ; Title band: rounded top strip filled with the primary ramp.
    (define band-d
      (string-append
        "M " (number->string x) " " (number->string (+ y ow hh))
        " L " (number->string x) " " (number->string (+ y rad))
        " Q " (number->string x) " " (number->string y) " "
        (number->string (+ x rad)) " " (number->string y)
        " L " (number->string (- (+ x w) rad)) " " (number->string y)
        " Q " (number->string (+ x w)) " " (number->string y) " "
        (number->string (+ x w)) " " (number->string (+ y rad))
        " L " (number->string (+ x w)) " " (number->string (+ y ow hh)) " Z"))

    (group
      ; drop shadow, border ring, body
      (c/rr (+ x 1) (+ y 2) (- w 2) (- h 2) rad shadow)
      (c/rr x y w h rad stroke)
      (c/rr (+ x ow) (+ y ow) (- w (* ow 2)) (- h (* ow 2)) (- rad ow) fill)

      ; title band sits inside the border
      (path :d band-d :fill primary-mid :stroke "none" :stroke-width 0)
      (c/rr (+ x ow rad) (+ y ow) (- w (* rad 2) (* ow 2)) 1 primary-light)
      (c/rr (+ x ow rad) (+ y ow hh -2) (- w (* rad 2) (* ow 2)) 1 primary-dark)
      ; band title bar + a round "menu" bead on the right
      (c/rr (+ x pad ow) (+ y ow (quotient (- hh (max 3 (quotient hh 3))) 2)) title-w
            (max 3 (quotient hh 3)) (quotient hh 6) hl)
      (circle (- (+ x w) ow pad (quotient dot 2)) (+ y ow (quotient hh 2))
              (quotient dot 2) :fill hl :stroke "none" :stroke-width 0)
      (circle (- (+ x w) ow pad (quotient dot 2) dot 3) (+ y ow (quotient hh 2))
              (quotient dot 4) :fill primary-dark :stroke "none" :stroke-width 0)

      ; content
      (if textSafe
          (group
            (c/rr (+ x pad) (+ content-y -3) (+ bar-w (* ow 2)) (+ content-h 5) 2 panel-light)
            (apply group (rows-out))
            (c/rr (+ x pad ow) (- y2 pad line-h) (c/ii (* bar-w 0.3)) line-h
                  (quotient line-h 2) primary-mid))
          (group
            ; empty body: inner well with inset shading
            (c/rr (+ x pad) (+ content-y -3) (+ bar-w (* ow 2)) (+ content-h 5) 2 panel-dark)
            (c/rr (+ x pad ow) (+ content-y -2) bar-w 1 0 panel-light)
            (c/rr (+ x pad ow) (+ content-y -3) 1 (+ content-h 3) 0 panel-light)
            (c/rr (+ x pad ow) (+ content-y -3 content-h 4) bar-w 1 0 panel-light))))))