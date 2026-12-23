; prop.object — environment props (barrel / crate / chest / torch / bush / rock)
;
; Shapes are authored in a per-kind design box (barrel 64x80, torch 48x80,
; the rest 64x64) and fitted into the asset content box, so the same art
; renders at any prop size. Flat palette colours, materials from style tokens.

(import "../common.pml" as c)

(define (entry &key (kind "barrel") (rarity "common") (shadow #f))
  (let* ((W (asset-width))
         (H (asset-height))
         (m (c/margin-px))
         (cw (- W (* m 2)))
         (ch (- H (* m 2)))
         (outline (style-token "palette.outline"))
         (primary (palette-role "primary"))
         (secondary (palette-role "secondary"))
         (accent (palette-role "accent"))
         (neutral (palette-role "neutral"))
         (highlight (palette-role "highlight"))
         (danger (palette-role "danger"))
         (shadow-col (palette-role "shadow"))
         (steel-hi (style-token "materials.metal.highlight"))
         (steel-base (style-token "materials.metal.base"))
         (steel-dark (style-token "materials.metal.shadow"))
         (wood-hi (style-token "materials.wood.highlight"))
         (wood-base (style-token "materials.wood.base"))
         (wood-dark (style-token "materials.wood.shadow"))
         (fire (palette-ramp "fire"))
         (f0 (list-ref fire 0))
         (f1 (list-ref fire 1))
         (f2 (list-ref fire 2))
         (f3 (list-ref fire 3))
         (leaf (palette-ramp "leaf"))
         (l0 (list-ref leaf 0))
         (l1 (list-ref leaf 1))
         (l2 (list-ref leaf 2))
         (l3 (list-ref leaf 3))
         (stone (palette-ramp "stone"))
         (s0 (list-ref stone 0))
         (s1 (list-ref stone 1))
         (s2 (list-ref stone 2))
         (s3 (list-ref stone 3))
         (rare? (string=? rarity "rare"))
         (epic? (string=? rarity "epic")))

    ; --- fitting helpers ---------------------------------------------------
    ; The artwork box (design space) is scaled to fit the content box, centred
    ; horizontally, and sat so its lowest design pixel lands 1px above the canvas
    ; bottom: props stand on pivot.y = 1.0, and a uniform margin would leave them
    ; hovering `margin` pixels above their own baseline.
    (define (fit-scale x0 y0 x1 y1)
      ; keep 1.5px of slack inside the content box: outlines and antialiasing
      ; spill a little past the authored coordinates
      (min (/ (- cw 3.0) (- x1 x0)) (/ (- ch 3.0) (- y1 y0))))
    (define (place-box x0 y0 x1 y1 obj)
      (let* ((aw (- x1 x0))
             (ah (- y1 y0))
             (s (fit-scale x0 y0 x1 y1))
             (tx (+ m (/ (- cw (* aw s)) 2.0)))
             (ty (- (- H 1.0) (* ah s))))
        (with-transform obj
          (compose (translate tx ty)
                   (compose (scale s) (translate (- 0 x0) (- 0 y0)))))))

    (define (shape d fill ow)
      (path :d d :fill fill :stroke outline :stroke-width ow))
    (define (flat d fill) (path :d d :fill fill))
    (define (stroke d col w) (path :d d :fill "none" :stroke col :stroke-width w))

    ; --- barrel ------------------------------------------------------------
    (define (draw-barrel)
      (let* ((s (fit-scale 12 4 52 74.6))
             (ow (/ 2.2 s))
             (thin (/ 1.0 s))
             (wood-grad (linear-gradient
                          (list (list 0.0 wood-hi) (list 0.45 wood-base) (list 1.0 wood-dark))
                          :x1 0 :y1 0 :x2 0 :y2 1))
             (steel-grad (linear-gradient
                           (list (list 0.0 steel-hi) (list 0.45 steel-base) (list 1.0 steel-dark))
                           :x1 0 :y1 0 :x2 0 :y2 1)))
        (place-box 12 4 52 74.6
          (group
            ; contact occlusion under the belly, kept inside the art box
            (ellipse 32 73.6 15.5 2.6 :fill shadow-col :stroke "none" :stroke-width 0
                     :opacity 0.30)
            ; body: vertical light->dark volume instead of one flat fill
            (path :d "M 18 10 C 13 26 13 58 18 74 L 46 74 C 51 58 51 26 46 10 Z"
                  :fill-gradient wood-grad :stroke wood-dark :stroke-width ow)
            ; staves
            (flat "M 21.6 11.4 C 18.4 28 18.4 56 21.6 72.6 L 26.6 72.6 C 24 56 24 28 26.6 11.4 Z"
                  wood-hi)
            (flat "M 37.4 11.4 C 34.8 28 34.8 56 37.4 72.6 L 42.4 72.6 C 45.6 56 45.6 28 42.4 11.4 Z"
                  wood-dark)
            ; ambient occlusion where the lower belly turns away from the light
            (path :d "M 18 69 C 24 72 40 72 46 69 L 46 74 L 18 74 Z"
                  :fill wood-dark :stroke "none" :stroke-width 0 :opacity 0.55)
            ; hoops: gradient metal with a bright upper lip and dark lower edge
            (path :d "M 14.6 25 C 21 28.6 43 28.6 49.4 25 L 49.4 31.4 C 43 35 21 35 14.6 31.4 Z"
                  :fill-gradient steel-grad :stroke steel-dark :stroke-width ow)
            (stroke "M 16.4 26.4 C 22 29.4 42 29.4 47.6 26.4" steel-hi thin)
            (path :d "M 14.6 56 C 21 59.6 43 59.6 49.4 56 L 49.4 62.4 C 43 66 21 66 14.6 62.4 Z"
                  :fill-gradient steel-grad :stroke steel-dark :stroke-width ow)
            (stroke "M 16.4 57.4 C 22 60.4 42 60.4 47.6 57.4" steel-hi thin)
            ; top rim: lit outer ellipse, dark opening, specular arc
            (ellipse 32 10 14.4 4.6 :fill wood-hi :stroke wood-dark :stroke-width ow)
            (ellipse 32 10.4 10.6 2.9 :fill wood-dark :stroke "none" :stroke-width 0)
            (stroke "M 21.4 8.4 C 26 6.6 38 6.6 42.6 8.4" highlight thin)
            (if rare? (stroke "M 18.4 12.4 C 24 15 40 15 45.6 12.4" accent thin)
                (flat "M 0 0 L 0 0 Z" "none"))
            (if (or rare? epic?) (circle 32 71 3.4 :fill accent :stroke wood-dark :stroke-width thin)
                (flat "M 0 0 L 0 0 Z" "none"))))))

    ; --- crate -------------------------------------------------------------
    (define (draw-crate)
      (let* ((s (fit-scale 10.5 12.5 53.5 59.1))
             (ow (/ 2.2 s))
             (thin (/ 1.0 s)))
        (place-box 10.5 12.5 53.5 59.1
          (group
            (shape "M 12 14 L 52 14 L 52 58 L 12 58 Z" wood-base ow)
            ; planks
            (stroke "M 12 24.4 L 52 24.4" wood-dark thin)
            (stroke "M 12 35.2 L 52 35.2" wood-dark thin)
            (stroke "M 12 46 L 52 46" wood-dark thin)
            ; diagonal brace
            (shape "M 13.4 51.4 L 48.6 15.4 L 51.4 18.2 L 16.2 54.2 Z" wood-hi thin)
            ; frame
            (stroke "M 14.6 16.6 L 49.4 16.6 L 49.4 55.4 L 14.6 55.4 Z" wood-hi thin)
            ; corner brackets
            (shape "M 12 14 L 19 14 L 19 17 L 15.4 17 L 15.4 21 L 12 21 Z" steel-dark thin)
            (shape "M 52 14 L 45 14 L 45 17 L 48.6 17 L 48.6 21 L 52 21 Z" steel-dark thin)
            (shape "M 12 58 L 19 58 L 19 55 L 15.4 55 L 15.4 51 L 12 51 Z" steel-dark thin)
            (shape "M 52 58 L 45 58 L 45 55 L 48.6 55 L 48.6 51 L 52 51 Z" steel-dark thin)
            ; nails
            (circle 16.6 18.6 1.2 :fill steel-hi :stroke "none" :stroke-width 0)
            (circle 47.4 18.6 1.2 :fill steel-hi :stroke "none" :stroke-width 0)
            (circle 16.6 53.4 1.2 :fill steel-hi :stroke "none" :stroke-width 0)
            (circle 47.4 53.4 1.2 :fill steel-hi :stroke "none" :stroke-width 0)
            (if rare? (shape "M 27.6 30 L 36.4 30 L 36.4 36.4 L 27.6 36.4 Z" accent thin)
                (flat "M 0 0 L 0 0 Z" "none"))))))

    ; --- chest -------------------------------------------------------------
    (define (draw-chest)
      (let* ((s (fit-scale 10.5 11.9 53.5 59.1))
             (ow (/ 2.2 s))
             (thin (/ 1.0 s))
             (trim (if (or rare? epic?) accent wood-hi)))
        (place-box 10.5 11.9 53.5 59.1
          (group
            ; base
            (shape "M 12 31 L 52 31 L 52 58 L 12 58 Z" wood-base ow)
            ; lid
            (shape "M 12 33 C 12 20.6 20.6 13 32 13 C 43.4 13 52 20.6 52 33 Z" wood-hi ow)
            ; lid seam
            (stroke "M 12 33 L 52 33" trim (/ 2.4 s))
            ; metal straps following the lid curve
            (shape "M 17.8 56 L 17.8 24.4 C 17.8 18.2 21.4 14.4 26.2 13.8 L 26.2 56 Z"
                   steel-base thin)
            (shape "M 46.2 56 L 46.2 24.4 C 46.2 18.2 42.6 14.4 37.8 13.8 L 37.8 56 Z"
                   steel-base thin)
            (stroke "M 20.6 22 L 20.6 55" steel-hi thin)
            (stroke "M 43.4 22 L 43.4 55" steel-hi thin)
            ; lock
            (shape "M 26.8 27.6 L 37.2 27.6 L 37.2 41 L 26.8 41 Z" steel-hi ow)
            (circle 32 33 2.4 :fill outline :stroke "none" :stroke-width 0)
            (shape "M 30.8 34.4 L 33.2 34.4 L 32.4 38.2 L 31.6 38.2 Z" outline thin)
            ; lid rivets
            (circle 24.6 20.4 1.3 :fill steel-hi :stroke "none" :stroke-width 0)
            (circle 39.4 20.4 1.3 :fill steel-hi :stroke "none" :stroke-width 0)
            (if rare? (circle 32 47.6 3.8 :fill accent :stroke outline :stroke-width thin)
                (flat "M 0 0 L 0 0 Z" "none"))))))

    ; --- torch -------------------------------------------------------------
    (define (draw-torch)
      (let* ((s (fit-scale 12 2.9 36.7 75.9))
             (ow (/ 2.2 s))
             (thin (/ 1.0 s)))
        (place-box 12 2.9 36.7 75.9
          (group
            ; flame (dark rim first)
            (flat "M 24 3 C 31 10 35.6 19 34.4 27 C 33.4 33.6 28.6 36.4 24 36.4 C 19.4 36.4 14.6 33.6 13.6 27 C 12.4 19 17 10 24 3 Z"
                  f0)
            (flat "M 24 6.6 C 29.4 12.4 33 19.8 32 26.4 C 31.2 31.6 27.4 33.8 24 33.8 C 20.6 33.8 16.8 31.6 16 26.4 C 15 19.8 18.6 12.4 24 6.6 Z"
                  f1)
            (flat "M 24 13 C 27.6 17.4 29.8 22.4 29 26.6 C 28.4 30 26.2 31.4 24 31.4 C 21.8 31.4 19.6 30 19 26.6 C 18.2 22.4 20.4 17.4 24 13 Z"
                  f2)
            (flat "M 24 21 C 25.8 23.4 26.8 26 26.4 28.2 C 26 30.2 25 31 24 31 C 23 31 22 30.2 21.6 28.2 C 21.2 26 22.2 23.4 24 21 Z"
                  f3)
            (circle 24 27.4 1.4 :fill highlight :stroke "none" :stroke-width 0)
            ; bowl
            (shape "M 15.4 35.4 L 32.6 35.4 L 29.4 44 L 18.6 44 Z" steel-base ow)
            (stroke "M 18.6 37.6 L 29.4 37.6" steel-hi thin)
            ; handle
            (shape "M 21.2 44 L 26.8 44 L 25.4 74 L 22.6 74 Z" wood-base ow)
            (stroke "M 22.4 48 L 25.6 48" wood-dark thin)
            (stroke "M 22.9 54 L 25.4 54" wood-dark thin)
            (stroke "M 23.3 60 L 25.1 60" wood-dark thin)
            ; grip ring
            (shape "M 20.6 46.6 L 27.4 46.6 L 27.2 50.4 L 20.8 50.4 Z" steel-dark thin)
            (ellipse 24 74 4.4 1.8 :fill steel-dark :stroke outline :stroke-width thin)
            (if rare? (flat "M 20.4 41 L 27.6 41 L 27.6 43.4 L 20.4 43.4 Z" accent)
                (flat "M 0 0 L 0 0 Z" "none"))))))

    ; --- bush --------------------------------------------------------------
    (define (draw-bush)
      (let* ((s (fit-scale 4.9 15.5 61.1 56.4))
             (ow (/ 2.4 s))
             (thin (/ 1.0 s)))
        (place-box 4.9 15.5 61.1 56.4
          (group
            (shape "M 10 46 C 6 38 12 30 20 30 C 20 22 30 16.6 37 21 C 42 15 53.4 19 54 28 C 60 32 60 43 53 46 C 52 52 46 55.4 39 54.4 L 21 54.4 C 14 54.4 9 51 10 46 Z"
                   l1 ow)
            ; clumps
            (ellipse 24 36 5.6 4.8 :fill l2 :stroke "none" :stroke-width 0)
            (ellipse 36 31 5.2 4.4 :fill l2 :stroke "none" :stroke-width 0)
            (ellipse 44.6 41 4.4 3.8 :fill l2 :stroke "none" :stroke-width 0)
            (ellipse 30 45 6.4 4.2 :fill l2 :stroke "none" :stroke-width 0)
            ; highlights
            (flat "M 17.4 32.6 C 19 30.4 22 29.8 24.2 31.4 C 22 32.8 19.4 33.6 17.4 32.6 Z" l3)
            (flat "M 31 27.4 C 32.8 25.6 35.6 25.4 37.4 26.8 C 35.6 28.2 33 28.8 31 27.4 Z" l3)
            ; folds
            (stroke "M 26 41 C 29.4 44 35 44.6 39 42" l0 thin)
            (stroke "M 40 29 C 42.6 30.6 44.4 33 44.8 35.6" l0 thin)
            ; berries
            (if (or rare? epic?)
                (group (circle 25 42 1.8 :fill accent :stroke "none" :stroke-width 0)
                       (circle 39 47 1.8 :fill accent :stroke "none" :stroke-width 0)
                       (circle 47.4 33 1.6 :fill danger :stroke "none" :stroke-width 0))
                (flat "M 0 0 L 0 0 Z" "none"))))))

    ; --- rock --------------------------------------------------------------
    (define (draw-rock)
      (let* ((s (fit-scale 7.9 14.9 55.7 51.1))
             (ow (/ 2.4 s))
             (thin (/ 1.0 s)))
        (place-box 7.9 14.9 55.7 51.1
          (group
            (shape "M 9 50 L 15 29 L 27 16 L 43.6 18 L 54.6 32 L 50 50 Z" s1 ow)
            ; top facet (lightest, but still a mid stone tone)
            (flat "M 15 29 L 27 16 L 43.6 18 L 38.6 30 Z" s2)
            (flat "M 15.6 28.6 L 25.6 17.6 L 31 18 L 22.4 29.4 Z" s3)
            ; right facet (light away)
            (flat "M 43.6 18 L 54.6 32 L 50 50 L 38.6 30 Z" s0)
            ; left facet
            (flat "M 9 50 L 15 29 L 38.6 30 L 34 50 Z" s1)
            (flat "M 12.6 44 L 16.6 31.6 L 22 32 L 19.4 46 Z" s2)
            ; cracks
            (stroke "M 23.4 33 L 21 42 L 24.6 47" s0 thin)
            (stroke "M 34 50 L 38.6 30" s0 thin)
            (stroke "M 42 34 L 45 40" s0 thin)
            ; moss
            (if (or rare? epic?)
                (group (flat "M 15.4 30.6 C 19.4 28 25.4 29.6 27 33.4 C 23.4 34.8 17.4 34 15.4 30.6 Z" l2)
                       (flat "M 29.6 25.4 C 33.6 24 37.6 26 38.2 29.4 C 34.6 30.4 30.6 29 29.6 25.4 Z" l1)
                       (circle 43.4 46 1.6 :fill accent :stroke "none" :stroke-width 0))
                (flat "M 0 0 L 0 0 Z" "none"))))))

    (group
      (if shadow
          ; cast shadow sits on the canvas bottom, in output pixels, so it lines
          ; up with the art regardless of how much the artwork box was scaled
          (ellipse (/ W 2.0) (- H 1.8) (* cw 0.32) (* ch 0.07)
                   :fill shadow-col :stroke "none" :stroke-width 0 :opacity 0.35)
          (flat "M 0 0 L 0 0 Z" "none"))
      (if (string=? kind "barrel") (draw-barrel)
          (if (string=? kind "crate") (draw-crate)
              (if (string=? kind "chest") (draw-chest)
                  (if (string=? kind "torch") (draw-torch)
                      (if (string=? kind "bush") (draw-bush)
                          (draw-rock)))))))))