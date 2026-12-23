; ui.button — rounded UI button with normal / hover / pressed states
;
; All three states share one silhouette so a runtime can swap sprites without
; the layout shifting: hover brightens the body and adds an inner rim, pressed
; sinks the body by 1px and drops the drop shadow.

(import "../common.pml" as c)

(define (entry &key (label #t) (state "normal"))
  (let* ((W (asset-width))
         (H (asset-height))
         (m (c/margin-px))
         (ow (c/outline-px))
         (stroke (style-token "ui.panelStroke"))
         (hl (palette-role "highlight"))
         (hover? (string=? state "hover"))
         (pressed? (string=? state "pressed"))
         (ramp-dark (c/ramp "primary" 0))
         (ramp-mid (c/ramp "primary" 1))
         (ramp-light (c/ramp "primary" 2))
         (fill (if hover? ramp-light (if pressed? ramp-dark ramp-mid)))
         (rim (if pressed? ramp-dark ramp-light))
         (x m)
         (y m)
         (w (- W (* m 2)))
         (h (- H (* m 2)))
         (rad (c/ui-radius (quotient h 2)))
         (dy (if pressed? 1 0))
         (ix (+ x ow))
         (iy (+ y ow dy))
         (iw (- w (* ow 2)))
         (ih (- h (* ow 2) dy))
         (cx (+ x (quotient w 2)))
         (cy (+ y (quotient h 2) dy))
         (bar-h (max 2 (quotient h 5)))
         (gap (max 2 (quotient h 6)))
         (top-y (- cy (quotient (+ bar-h gap) 2))))

    (group
      ; raised buttons keep a 2px shadow under the body
      (if pressed?
          (c/rr (+ x 2) (+ y h -2) (- w 2) 2 rad ramp-dark)
          (c/rr (+ x 2) (+ y 2) (- w 2) (- h 2) rad ramp-dark))
      (c/rr x (+ y dy) w (- h dy) rad stroke)
      (c/rr ix iy iw ih (- rad ow) fill)

      ; bevel: bright top edge, dark bottom edge
      (c/rr (+ ix rad) (+ iy 1) (- iw (* rad 2)) (max 1 (quotient h 16)) (quotient h 32)
            (if pressed? ramp-mid hl))
      (c/rr (+ ix rad) (+ iy ih -2) (- iw (* rad 2)) 1 (quotient h 16)
            (if pressed? ramp-mid ramp-dark))
      (if hover?
          (c/rr (+ ix rad) (+ iy 2) (- iw (* rad 2)) 1 0 ramp-light)
          (path :d "M 0 0 L 0 0 Z" :fill "none" :stroke "none" :stroke-width 0))

      (if label
          (group
            (c/rr (- cx (c/ii (* w 0.2))) top-y (c/ii (* w 0.4)) bar-h
                  (quotient bar-h 2) hl)
            (c/rr (- cx (c/ii (* w 0.13))) (+ top-y bar-h gap) (c/ii (* w 0.26)) bar-h
                  (quotient bar-h 2) hl))
          ; icon-only variant: a small chevron pair in the middle
          (group
            (path :d (string-append "M " (number->string (- cx 12)) " "
                                    (number->string (- cy 11))
                                    " L " (number->string (- cx 1)) " "
                                    (number->string cy)
                                    " L " (number->string (- cx 12)) " "
                                    (number->string (+ cy 11)))
                  :fill "none" :stroke hl :stroke-width (max 2 (quotient h 6)))
            (path :d (string-append "M " (number->string (+ cx 1)) " "
                                    (number->string (+ cy 12))
                                    " L " (number->string (+ cx 12)) " "
                                    (number->string (+ cy 1))
                                    " L " (number->string (+ cx 1)) " "
                                    (number->string (- cy 10)))
                  :fill "none" :stroke hl :stroke-width (max 2 (quotient h 6))))))))