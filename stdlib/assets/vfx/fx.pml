; vfx.fx — short effect sequences (slash / hit / heal / pickup)
;
; Effects are drawn from sampled polygons and arcs rather than stacked bars, so
; every kind keeps a readable silhouette at 48-96px. Fades are implied by ramp
; steps because the palette lint forbids alpha blending.

(import "../common.pml" as c)

(define (entry &key (kind "slash") (frames 5) (loop #f))
  (let* ((W (asset-width))
         (H (asset-height))
         (m (c/margin-px))
         (ow (c/outline-px))
         (cx (/ W 2.0))
         (cy (/ H 2.0))
         (outline (style-token "palette.outline"))
         (accent (palette-role "accent"))
         (danger (palette-role "danger"))
         (neutral (palette-role "neutral"))
         (primary (palette-role "primary"))
         (duration 100.0))

    (define (prog fi)
      (if (<= frames 1) 0.6 (/ (+ 0.3 (* 0.7 fi)) (- frames 1.0))))

    ; sampled crescent: outer arc a0->a1 at r, inner arc back at r-tau
    (define (crescent r tau a0 a1)
      (let* ((n 12)
             (outer (map (lambda (i)
                           (let ((a (+ a0 (* (- a1 a0) (/ i (- n 1.0))))))
                             (list (+ cx (* r (cos a))) (+ cy (* r (sin a))))))
                         (range 0 n)))
             (inner (map (lambda (i)
                           (let ((a (+ a1 (* (- a0 a1) (/ i (- n 1.0))))))
                             (list (+ cx (* (- r tau) (cos a))) (+ cy (* (- r tau) (sin a))))))
                         (range 0 n))))
        (append outer inner)))

    (define (crescent-at r tau a0 a1 fill)
      (polygon (crescent r tau a0 a1) :fill fill :stroke "none" :stroke-width 0))

    ; n-point star with alternating outer / inner radii
    (define (star-poly x y ro ri points rot)
      (let* ((n (* points 2))
             (fire-lo (c/ramp "fire" 1))
             (pts (map (lambda (i)
                         (let* ((a (+ rot (* i (/ 6.2831853 n))))
                                (r (if (= (modulo i 2) 0) ro ri)))
                           (list (+ x (* r (cos a))) (+ y (* r (sin a))))))
                       (range 0 n))))
        (polygon pts :fill fire-lo :stroke outline :stroke-width ow)))

    (define (diamond x y r fill)
      (polygon (list (list x (- y r)) (list (+ x r) y) (list x (+ y r)) (list (- x r) y))
               :fill fill :stroke "none" :stroke-width 0))

    ; --- slash: a sweeping crescent with a bright core ----------------------
    (define (draw-slash fi)
      (let* ((t (prog fi))
             (highlight (palette-role "highlight"))
             (ice-lo (c/ramp "ice" 1))
             (ice-mid (c/ramp "ice" 2))
             (ice-hi (c/ramp "ice" 3))
             (sweep (* 180.0 (- t 0.5)))
             (half (* 1.0 (+ 40 (* 45 (sin (* 3.14159 t))))))
             (a0 (/ (* (- sweep half) 3.14159) 180.0))
             (a1 (/ (* (+ sweep (* half 0.6)) 3.14159) 180.0))
             (r (* (/ (min W H) 2.0) 0.78))
             (thick (+ 4 (* 5 (sin (* 3.14159 t)))))
             (tipx (+ cx (* r (cos a1))))
             (tipy (+ cy (* r (sin a1)))))
        (group
          (crescent-at r (+ thick 4) a0 a1 ice-lo)
          (crescent-at (- r 1.5) thick a0 a1 ice-mid)
          (crescent-at (- r 3.5) (* thick 0.45) (+ a0 0.12) a1 ice-hi)
          (crescent-at (- r 5.0) 1.6 (+ a0 0.25) (- a1 0.05) highlight)
          ; leading spark + trailing debris
          (circle tipx tipy (+ 1.5 (* 1.5 (sin (* 3.14159 t)))) :fill highlight :stroke "none"
                  :stroke-width 0)
          (diamond (+ tipx (* 6 (cos (- a1 1.2)))) (+ tipy (* 6 (sin (- a1 1.2)))) 2 accent)
          (diamond (+ cx (* (* r 0.9) (cos (+ a0 0.2)))) (+ cy (* (* r 0.9) (sin (+ a0 0.2))))
                   1.5 ice-hi))))

    ; --- hit: star burst with debris ---------------------------------------
    (define (draw-hit fi)
      (let* ((t (prog fi))
             (highlight (palette-role "highlight"))
             (fire-mid (c/ramp "fire" 2))
             (fire-hi (c/ramp "fire" 3))
             (s (sin (* 3.14159 (min 1.0 (* t 1.1)))))
             (ro (+ 5 (* (/ (min W H) 2.0) 0.62 s)))
             (ri (+ 2.5 (* (/ (min W H) 2.0) 0.24 s)))
             (core (+ 2 (* (/ (min W H) 2.0) 0.10 s))))
        (group
          (star-poly cx cy ro ri 5 (/ 3.14159 2.0))
          (star-poly cx cy (* ri 0.9) (* ri 0.35) 5 (/ 3.14159 2.0))
          (circle cx cy core :fill fire-hi :stroke "none" :stroke-width 0)
          (diamond (+ cx (* 18 (+ 0.4 t)) ) (- cy (* 14 (+ 0.3 t))) 2 fire-mid)
          (diamond (- cx (* 16 (+ 0.4 t))) (+ cy (* 10 (+ 0.3 t))) 1.8 fire-hi)
          (diamond (+ cx (* 8 (+ 0.4 t))) (+ cy (* 20 (+ 0.3 t))) 1.6 fire-mid)
          (diamond (- cx (* 17 (+ 0.4 t))) (- cy (* 16 (+ 0.3 t))) 1.6 fire-hi))))

    ; --- heal: rising motes over a soft aura ------------------------------
    ; The mote phase wraps at the sequence length instead of ramping 0.3 -> 1.0,
    ; so the strip is a real cycle: the wrap from the last frame back to the
    ; first advances motes by exactly one frame step (the template advertises
    ; heal as `loop: true`).
    (define (draw-heal fi)
      (let* ((t (/ fi (max 1 frames)))
             (leaf-mid (c/ramp "leaf" 2))
             (leaf-hi (c/ramp "leaf" 3))
             (highlight (palette-role "highlight"))
             (base (- H m 11))
             (span (- base (+ m 10))))
        (group
          ; aura ring on the ground
          (ellipse cx base (* (/ W 2.0) 0.62) (* (/ W 2.0) 0.18) :fill "none" :stroke leaf-mid
                   :stroke-width 2)
          (ellipse cx base (* (/ W 2.0) 0.40) (* (/ W 2.0) 0.11) :fill "none" :stroke leaf-hi
                   :stroke-width 1)
          ; motes: cross sparkles rising on a sine path
          (apply group
                 (map (lambda (i)
                        (let* ((p (modulo (+ t (* i 0.2)) 1.0))
                               (y (- base (* span p)))
                               (x (+ cx (* 15 (sin (* 6.2831853 (+ p (* i 0.3)))))))
                               (s (+ 1.6 (* 2.2 (- 1.0 p))))
                               (col (if (< p 0.5) highlight (if (< p 0.8) leaf-hi leaf-mid))))
                          (group
                            (rect (- x s) (- y 0.9) (* s 2) 1.8 :fill col :stroke "none" :stroke-width 0)
                            (rect (- x 0.9) (- y s) 1.8 (* s 2) :fill col :stroke "none" :stroke-width 0))))
                      (range 0 5)))
          ; halo sparkle at the top of the arc
          (group
            (rect (- cx 0.6) (+ m 2) 1.2 6 :fill leaf-hi :stroke "none" :stroke-width 0)
            (rect (- cx 3) (+ m 4.4) 6 1.2 :fill leaf-hi :stroke "none" :stroke-width 0)))))

    ; --- pickup: shockwave ring with a shrinking core ----------------------
    (define (draw-pickup fi)
      (let* ((t (prog fi))
             (highlight (palette-role "highlight"))
             (rr (+ 4 (* (/ (min W H) 2.0) 0.62 t)))
             (ring (if (< t 0.4) accent (if (< t 0.75) primary neutral)))
             (core (* 7 (- 1.0 t))))
        (group
          (ellipse cx cy rr rr :fill "none" :stroke ring :stroke-width (+ 1 (* 2 (- 1.0 t))))
          (if (< t 0.55)
              (group (diamond cx cy (+ core 2) outline) (diamond cx cy core highlight)
                     (diamond cx (- cy 1) (* core 0.4) accent))
              (c/nothing))
          ; four sparks riding the ring
          (apply group
                 (map (lambda (i)
                        (let* ((a (+ (* i (/ 6.2831853 4)) (* t 0.6)))
                               (sx (+ cx (* (* rr 0.78) (cos a))))
                               (sy (+ cy (* (* rr 0.78) (sin a)))))
                          (diamond sx sy (+ 1.2 (* 1.6 (- 1.0 t)))
                                   (if (= (modulo i 2) 0) accent highlight))))
                      (range 0 4))))))

    (define (draw-one fi)
      (let ((h (make-hash)))
        (hash-set! h "image"
          (if (string=? kind "slash") (draw-slash fi)
              (if (string=? kind "hit") (draw-hit fi)
                  (if (string=? kind "heal") (draw-heal fi) (draw-pickup fi)))))
        (hash-set! h "state" kind)
        (hash-set! h "name" (string-append kind "-" (number->string fi)))
        (hash-set! h "duration" duration)
        h))

    (let ((bundle (make-hash))
          (list-frames (map draw-one (range 0 (max 1 frames)))))
      (hash-set! bundle "frames" list-frames)
      (hash-set! bundle "loop" loop)
      bundle)))

