; character.hero — 4-direction hero sprite builder (idle / walk)
;
; Everything is drawn in a 64x96 design space and scaled to the asset size, so
; the same curves hold at any output resolution. Limbs are rotated about their
; joints, which keeps the silhouette readable in every walk phase.

(import "../common.pml" as c)

(define (entry &key (directions (list "front" "back" "left" "right"))
                   (idleFrames 4) (walkFrames 6) (fps 8))
  (let* ((W (asset-width))
         (H (asset-height))
         (sx (/ W 64.0))
         (sy (/ H 96.0))
         (outline (style-token "palette.outline"))
         (skin (palette-role "neutral"))
         (tunic (palette-role "primary"))
         (cape-col (palette-role "secondary"))
         (belt-col (palette-role "accent"))
         (shadow-col (palette-role "shadow"))
         (tunic-dark (c/ramp "leaf" 0))
         (tunic-light (c/ramp "leaf" 3))
         (pants (c/ramp "wood" 1))
         (boot (c/ramp "wood" 0))
         (hair (c/ramp "wood" 0))
         (hair-lit (c/ramp "wood" 1))
         (ow (max 1.0 (/ (style-token "shape.outlineWidth") sx)))
         (duration (/ 1000.0 fps))
         (tau 6.2831853))

    ; rotate a part about its joint
    (define (pivot obj px py a)
      (with-transform obj
        (compose (translate px py)
                 (compose (rotate a) (translate (- 0 px) (- 0 py))))))

    (define (leg cx a lift)
      (with-transform
        (group
          (path :d "M -4 0 L 3 0 L 2 22 L -3 22 Z" :fill pants :stroke outline :stroke-width ow)
          (path :d "M -4.5 20 L 3.5 20 L 4.5 28 L -2.5 28 L -4.5 25 Z" :fill boot :stroke outline
                :stroke-width ow)
          (rect -3 19.5 6 2 :fill belt-col :stroke "none" :stroke-width 0))
        (compose (translate cx (- 58 lift)) (rotate a))))

    (define (arm px py a sleeve)
      (with-transform
        (group
          (path :d "M -3 0 C -4 5 -4 10 -2 13 L 3 13 C 5 9 5 4 3 0 Z"
                :fill sleeve :stroke outline :stroke-width ow)
          (circle 0.5 15 2.6 :fill skin :stroke outline :stroke-width ow))
        (compose (translate px py) (rotate a))))

    (define (torso back? side?)
      (group
        (if side?
            (path :d "M 25 40 C 28 39 34 39 37 40 L 38 55 C 36 59 31 60 27 59 L 24 54 Z"
                  :fill tunic :stroke outline :stroke-width ow)
            (path :d "M 22 40 C 27 38 37 38 42 40 L 44 55 C 42 60 38 62 32 62 C 26 62 22 60 20 55 Z"
                  :fill tunic :stroke outline :stroke-width ow))
        ; shading on the light-away side
        (if side?
            (path :d "M 33 40 L 37 40 L 38 55 C 36 58 34 59 32 59 Z" :fill tunic-dark
                  :stroke "none" :stroke-width 0)
            (path :d "M 35 40 L 42 40 L 44 55 C 43 58 41 60 38 61 Z" :fill tunic-dark
                  :stroke "none" :stroke-width 0))
        ; chest highlight only from the front
        (if back? (c/nothing)
            (if side?
                (path :d "M 28 43 C 30 42 32 42 33 43 L 33 48 C 31 49 29 49 28 48 Z" :fill tunic-light
                      :stroke "none" :stroke-width 0)
                (path :d "M 25 41 C 28 40 33 40 36 41 L 36 50 C 33 52 28 52 25 50 Z" :fill tunic-light
                      :stroke "none" :stroke-width 0)))
        ; belt + buckle
        (path :d "M 21 56 L 43 56 L 43 60 L 21 60 Z" :fill pants :stroke outline :stroke-width ow)
        (rect 29 56 6 4 :rx 1 :fill belt-col :stroke outline :stroke-width ow)
        (if (or back? side?) (c/nothing)
            (path :d "M 31 42 L 33 42 L 33 55 L 31 55 Z" :fill tunic-dark
                  :stroke "none" :stroke-width 0))))

    (define (head back? side? face-dir)
      (group
        ; neck
        (rect 29 38 6 4 :fill tunic-dark :stroke "none" :stroke-width 0)
        ; skull
        (circle 32 30 10.4 :fill skin :stroke outline :stroke-width ow)
        ; hair cap
        (path :d "M 21.6 30 C 21 18.5 43 18.5 42.4 30 C 39 23 25 23 21.6 30 Z"
              :fill hair :stroke outline :stroke-width ow)
        (path :d "M 23 24 C 27 20.5 37 20.5 41 24 C 36 22.5 28 22.5 23 24 Z"
              :fill hair-lit :stroke "none" :stroke-width 0)
        (if back?
            ; back of the head: hair covers the whole skull
            (path :d "M 22.4 31 C 22 22 42 22 41.6 31 C 41 41 23 41 22.4 31 Z"
                  :fill hair :stroke outline :stroke-width ow)
            (c/nothing))
        (if side?
            (group
              ; profile: nose wedge + single eye + sideburn
              (path :d (if (> face-dir 0)
                           "M 41 28 L 45 31 L 41 33 Z"
                           "M 23 28 L 19 31 L 23 33 Z")
                    :fill skin :stroke outline :stroke-width ow)
              (rect (if (> face-dir 0) 36 26) 28 2.4 3 :fill outline :stroke "none" :stroke-width 0)
              (path :d "M 24 22 C 30 20 36 22 38 26 C 34 24 28 24 24 26 Z" :fill hair
                    :stroke "none" :stroke-width 0))
            (if back?
                (c/nothing)
                (group
                  ; front view: eyes, brows, mouth
                  (rect 27.5 29 2.6 3.4 :rx 1 :fill outline :stroke "none" :stroke-width 0)
                  (rect 33.9 29 2.6 3.4 :rx 1 :fill outline :stroke "none" :stroke-width 0)
                  (rect 27 26.4 3.4 1 :fill hair :stroke "none" :stroke-width 0)
                  (rect 33.6 26.4 3.4 1 :fill hair :stroke "none" :stroke-width 0)
                  (rect 30.8 35 2.4 1 :fill tunic-dark :stroke "none" :stroke-width 0))))))

    (define (cloak back? side? spread)
      (if (not (or back? side?))
          ; front: only a short mantle over the shoulders
          (group
            (path :d "M 22 39 C 26 37 38 37 42 39 L 44 47 C 38 50 26 50 20 47 Z"
                  :fill cape-col :stroke outline :stroke-width ow)
            (path :d "M 26 40 C 30 39 34 39 38 40 L 38 43 C 34 44 30 44 26 43 Z"
                  :fill (c/ramp "wood" 2) :stroke "none" :stroke-width 0))
          (group
            (path :d (string-append
                       "M 22 39 C 17 45 15 55 " (number->string (+ 15 spread)) " 71"
                       " C 23 74 41 74 " (number->string (- 49 spread)) " 71"
                       " C 49 55 47 45 42 39 C 36 37 28 37 22 39 Z")
                  :fill cape-col :stroke outline :stroke-width ow)
            ; fold shadow down the middle of the cape
            (path :d "M 30 40 C 28 50 27 60 27 70 C 30 71 32 71 33 70 C 33 60 33 50 34 40 Z"
                  :fill (c/ramp "wood" 0) :stroke "none" :stroke-width 0)
            (path :d "M 24 41 C 21 48 20 57 20 67 C 22 68 24 68 25 67 C 26 57 26 48 27 41 Z"
                  :fill (c/ramp "wood" 2) :stroke "none" :stroke-width 0))))

    (define (draw-hero dir state fi)
      (let* ((walk? (string=? state "walk"))
             (back? (string=? dir "back"))
             (front? (string=? dir "front"))
             (side? (or (string=? dir "left") (string=? dir "right")))
             (face-dir (if (string=? dir "right") 1 -1))
             (phase (if walk? (/ (* tau fi) walkFrames) (/ (* tau fi) idleFrames)))
             (bob (if walk? (* 1.1 (abs (sin (* 2 phase)))) (* 0.7 (+ 1 (cos phase)))))
             ; Contact easing: a raw sine spends the same time at every angle,
             ; which makes feet slide through the planted extremes. Reshape it
             ; so the swing slows near forward/back contact and crosses the
             ; middle quickly (x/(k+|x|), normalised back to +-1).
             (swing-s (sin phase))
             (swing-e (* 1.35 (/ swing-s (+ 0.35 (abs swing-s)))))
             (swing (if walk? (* 14 swing-e) 0))
             (arm-swing (if walk? (* 10 swing-e) (* 1.5 (sin phase))))
             (spread (if walk? (* 2 (abs (sin phase))) 0))
             ; Foot lift is a cosine pulse through the swing phase (zero at
             ; contact extremes); the power curve makes the lift snappier. It
             ; also breaks the mirror symmetry of the swing sine, so the
             ; 60/120 degree poses are no longer pixel identical.
             (lift-front (if walk? (* 4.5 (pow (max 0 (cos phase)) 1.4)) 0))
             (lift-back (if walk? (* 4.5 (pow (max 0 (- 0 (cos phase))) 1.4)) 0)))
        (group
          ; contact shadow
          (ellipse 32 (+ 87 (* 0.5 bob)) 12 3 :fill shadow-col :stroke "none" :stroke-width 0)
          ; cloak behind the body
          (cloak back? side? spread)
          ; legs (hip joints at x 26 / 38)
          (leg 26 (if side? (* 0.6 swing) swing) lift-front)
          (leg 38 (if side? (* 0.3 (- 0 swing)) (- 0 swing)) lift-back)
          ; torso (bobs with the step)
          (with-transform (torso back? side?) (translate 0 (- 0 bob)))
          ; arms: side view only shows the near arm
          (arm 22 (+ 43 (- 0 bob)) arm-swing tunic)
          (if side? (c/nothing) (arm 42 (+ 43 (- 0 bob)) (- 0 arm-swing) tunic))
          ; head
          (with-transform (head back? side? face-dir) (translate 0 (- 0 bob))))))

    (define (make-frame dir state fi)
      (let ((h (make-hash)))
        (hash-set! h "image"
                   (with-transform (draw-hero dir state fi) (scale sx sy)))
        (hash-set! h "name" (string-append state "-" dir "-" (number->string fi)))
        (hash-set! h "state" state)
        (hash-set! h "direction" dir)
        (hash-set! h "duration" duration)
        h))

    (define (dir-frames dir)
      (append
        (map (lambda (fi) (make-frame dir "idle" fi)) (range 0 idleFrames))
        (map (lambda (fi) (make-frame dir "walk" fi)) (range 0 walkFrames))))

    (let ((bundle (make-hash))
          (frames (apply append (map dir-frames directions))))
      (hash-set! bundle "frames" frames)
      (hash-set! bundle "fps" fps)
      (hash-set! bundle "loop" #t)
      bundle)))