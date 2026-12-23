; ui.slot — inventory slot frame (empty hint / filled item)
;
; A bevelled frame with an inset well. Empty shows a plus glyph, filled shows a
; lit gem silhouette plus a stack-count bead in the lower right corner.

(import "../common.pml" as c)

(define (entry &key (size "medium") (state "empty"))
  (let* ((W (asset-width))
         (H (asset-height))
         (m (c/margin-px))
         (ow (c/outline-px))
         (stroke (style-token "ui.panelStroke"))
         (hl (palette-role "highlight"))
         (accent (palette-role "accent"))
         (text-col (style-token "ui.text"))
         (frame (c/ramp "panel" 1))
         (frame-dark (c/ramp "panel" 0))
         (well (c/ramp "panel" 0))
         (gem-lo (c/ramp "primary" 0))
         (gem-mid (c/ramp "primary" 1))
         (gem-hi (c/ramp "primary" 2))
         (filled? (string=? state "filled"))
         (x m)
         (y m)
         (w (- W (* m 2)))
         (h (- H (* m 2)))
         (x2 (+ x w))
         (y2 (+ y h))
         (rad (c/ui-radius (quotient (min w h) 5)))
         (ins (max 3 (c/ii (* (min w h) 0.11))))
         (cx (+ x (quotient w 2)))
         (cy (+ y (quotient h 2)))
         (arm (max 3 (c/ii (* (min w h) 0.11))))
         (thick (max 2 (c/ii (* (min w h) 0.055)))))
    (group
      ; border ring, then the recessed well
      (c/rr x y w h rad stroke)
      (c/rr (+ x ow) (+ y ow) (- w (* ow 2)) (- h (* ow 2)) (- rad ow) frame)
      (c/rr (+ x ins) (+ y ins) (- w (* ins 2)) (- h (* ins 2)) (- rad 1) well)
      (c/rr (+ x ins) (+ y ins) (- w (* ins 2)) 2 (- rad 1) (c/ramp "neutral" 1))

      ; top-left highlight rail and bottom-right shade rail
      (c/rr (+ x ins ow) (+ y ins ow) (- w (* ins 2) (* ow 2)) 1 0 hl)
      (c/rr (+ x ins ow) (+ y ins ow) 1 (- h (* ins 2) (* ow 2)) 0 hl)
      (c/rr (+ x ins ow) (- y2 ins ow) (- w (* ins 2) (* ow 2)) 1 0 frame-dark)
      (c/rr (- x2 ins ow) (+ y ins ow) 1 (- h (* ins 2) (* ow 2)) 0 frame-dark)

      (if filled?
          (group
            ; gem: hex body, lit crown facet, shaded left flank
            (polygon (list (list (- cx arm arm) (- cy (quotient arm 2)))
                           (list (- cx arm) (- cy arm))
                           (list (+ cx arm) (- cy arm))
                           (list (+ cx arm arm) (- cy (quotient arm 2)))
                           (list cx (+ cy arm arm)))
                     :fill gem-mid :stroke gem-lo :stroke-width ow)
            (polygon (list (list (- cx arm arm) (- cy (quotient arm 2)))
                           (list cx (- cy arm))
                           (list (+ cx arm arm) (- cy (quotient arm 2)))
                           (list cx (+ cy (quotient arm 3))))
                     :fill gem-hi :stroke "none" :stroke-width 0)
            (polygon (list (list (- cx arm) (- cy arm))
                           (list cx (- cy arm))
                           (list cx (+ cy (quotient arm 3)))
                           (list (- cx arm arm) (- cy (quotient arm 2))))
                     :fill gem-lo :stroke "none" :stroke-width 0)
            ; stack bead
            (c/rr (- x2 ins thick) (- y2 ins thick) (+ thick 2) (+ thick 2)
                  (quotient thick 2) accent))
          (group
            ; empty: plus glyph in the well
            (c/rr (- cx arm) (- cy (quotient thick 2)) (* arm 2) thick
                  (quotient thick 2) text-col)
            (c/rr (- cx (quotient thick 2)) (- cy arm) thick (* arm 2)
                  (quotient thick 2) text-col))))))