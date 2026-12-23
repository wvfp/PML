; icon.item — inventory / HUD item icons (potion, sword, shield, key, gem, scroll)
;
; Every shape is authored in a 64x64 design space and fitted into the asset's
; content box, so one set of coordinates renders crisply at any icon size.
; Flat palette colours only (cel shading); outlines come from the style pack.

(import "../common.pml" as c)

(define (entry &key (kind "potion") (palette "auto") (rarity "common") (material "auto"))
  (let* ((W (asset-width))
         (H (asset-height))
         (m (c/margin-px))
         (cw (- W (* m 2)))
         (ch (- H (* m 2)))
         (s (min (/ cw 64.0) (/ ch 64.0)))
         (ox (+ m (/ (- cw (* 64 s)) 2.0)))
         (oy (+ m (/ (- ch (* 64 s)) 2.0)))
         (ow (/ (max 2.0 (style-token "shape.outlineWidth")) s))
         (thin (/ 1.0 s))
         (outline (style-token "palette.outline"))
         (primary (palette-role "primary"))
         (secondary (palette-role "secondary"))
         (accent (palette-role "accent"))
         (neutral (palette-role "neutral"))
         (highlight (palette-role "highlight"))
         (danger (palette-role "danger"))
         (shadow (palette-role "shadow"))
         (metal-hi (style-token "materials.metal.highlight"))
         (metal-base (style-token "materials.metal.base"))
         (metal-dark (style-token "materials.metal.shadow"))
         (steel-hi (style-token "materials.metal.highlight"))
         (steel-base (style-token "materials.metal.base"))
         (steel-dark (style-token "materials.metal.shadow"))
         (wood-hi (style-token "materials.wood.highlight"))
         (wood-base (style-token "materials.wood.base"))
         (wood-dark (style-token "materials.wood.shadow"))
         (ramp (if (string=? palette "fire")
                   (palette-ramp "fire")
                   (if (string=? palette "ice")
                       (palette-ramp "ice")
                       (palette-ramp "nature"))))
         (r0 (list-ref ramp 0))
         (r1 (list-ref ramp 1))
         (r2 (list-ref ramp 2))
         (r3 (list-ref ramp 3))
         (steel? (if (string=? material "wood") #f #t))
         (metal (if steel? metal-base wood-base))
         (metal-light (if steel? metal-hi wood-hi))
         (metal-shade (if steel? metal-dark wood-dark))
         (rare? (string=? rarity "rare"))
         (epic? (string=? rarity "epic")))

    ; --- shape helpers (design space 64) ---
    (define (shape d fill)
      (path :d d :fill fill :stroke outline :stroke-width ow))
    (define (flat d fill) (path :d d :fill fill))
    (define (stroke d col w) (path :d d :fill "none" :stroke col :stroke-width w))

    (define (sparkle cx cy r fill)
      (polygon (list (list cx (- cy r))
                     (list (+ cx (* r 0.28)) (- cy (* r 0.28)))
                     (list (+ cx r) cy)
                     (list (+ cx (* r 0.28)) (+ cy (* r 0.28)))
                     (list cx (+ cy r))
                     (list (- cx (* r 0.28)) (+ cy (* r 0.28)))
                     (list (- cx r) cy)
                     (list (- cx (* r 0.28)) (- cy (* r 0.28))))
               :fill fill))

    ; --- potion -----------------------------------------------------------
    (define (draw-potion)
      (group
        ; flask body
        (shape "M 26 12 L 26 19 C 18 25 10 31 10 39 C 10 49 19 57 32 57 C 45 57 54 49 54 39 C 54 31 46 25 38 19 L 38 12 Z"
               r3)
        ; liquid
        (flat "M 13.4 34 C 14.2 45 21 53.4 32 53.4 C 43 53.4 49.8 45 50.6 34 C 47.8 36.6 44 37.6 40 37.1 C 36 36.6 34 38.1 32 38.1 C 30 38.1 28 36.6 24 37.1 C 20 37.6 16.2 36.6 13.4 34 Z"
              r2)
        ; liquid shade at the bottom
        (flat "M 14.6 39 C 16.6 47.4 23 53.4 32 53.4 C 41 53.4 47.4 47.4 49.4 39 C 46 44.6 40 47.4 32 47.4 C 24 47.4 18 44.6 14.6 39 Z"
              r1)
        ; meniscus
        (stroke "M 13.6 34.2 C 17 37 21 38 24.4 37.4 C 27 36.9 29 38.2 32 38.2 C 35 38.2 37 36.9 39.6 37.4 C 43 38 47 37 50.4 34.2"
                r3 (/ 1.6 s))
        ; glass shine
        (flat "M 19.5 27.5 C 15.6 33.4 15 41.6 16.8 47.4 C 19 41.6 19.6 33.6 22.8 28.4 Z" highlight)
        ; bubble
        (circle 39.5 44.5 2.2 :fill r3 :stroke "none" :stroke-width 0)
        ; cork
        (shape "M 27.6 4.4 L 36.4 4.4 C 37.4 4.4 38 5 38 6 L 38 8.6 L 26 8.6 L 26 6 C 26 5 26.6 4.4 27.6 4.4 Z"
               wood-base)
        (stroke "M 26.4 7.2 L 37.6 7.2" wood-dark thin)
        ; collar
        (shape "M 25 8.6 L 39 8.6 L 39 13.4 L 25 13.4 Z" (if (or rare? epic?) accent metal-light))
        ; sparkle
        (sparkle 47 17 5.4 highlight)
        (if epic? (stroke "M 26 19 C 18 25 10 31 10 39 C 10 49 19 57 32 57 C 45 57 54 49 54 39 C 54 31 46 25 38 19"
                          accent (/ 1.6 s))
            (flat "M 0 0 L 0 0 Z" "none"))))

    ; --- sword ------------------------------------------------------------
    (define (draw-sword)
      (let* ((ember? (string=? palette "fire"))
             (blade (if ember? r2 metal-base))
             (blade-hi (if ember? r3 metal-light))
             (blade-dark (if ember? r1 metal-shade)))
        (group
          ; blade
          (shape "M 32 2.6 L 37.4 10.6 L 37.4 34.4 L 26.6 34.4 L 26.6 10.6 Z" blade)
          ; blade highlight / shade
          (flat "M 30.2 8.6 L 32 6.2 L 32 32.4 L 30.2 32.4 Z" blade-hi)
          (flat "M 34.8 11.4 L 37.4 14.4 L 37.4 33 L 34.8 33 Z" blade-dark)
          ; fuller
          (stroke "M 32 9.6 L 32 33" blade-dark thin)
          ; crossguard
          (shape "M 18.4 34.4 L 45.6 34.4 L 43 40.6 L 21 40.6 Z" accent)
          (stroke "M 22 38.2 L 42 38.2" wood-dark thin)
          ; grip
          (shape "M 28.4 40.6 L 35.6 40.6 L 35.6 50.6 L 28.4 50.6 Z" wood-base)
          (stroke "M 29.2 43.4 L 34.8 43.4" wood-dark thin)
          (stroke "M 29.2 46.8 L 34.8 46.8" wood-dark thin)
          ; pommel
          (circle 32 52.8 3.8 :fill accent :stroke outline :stroke-width ow)
          (circle 30.8 51.6 1.2 :fill highlight :stroke "none" :stroke-width 0)
          ; glint
          (sparkle 39.5 14 4.2 highlight)
          (if epic? (sparkle 24.5 24 3.4 accent) (flat "M 0 0 L 0 0 Z" "none")))))

    ; --- shield -----------------------------------------------------------
    (define (draw-shield)
      (group
        (shape "M 32 5.6 C 39.6 8.8 47.4 10 54 10 C 54 30 48 46.4 32 57 C 16 46.4 10 30 10 10 C 16.6 10 24.4 8.8 32 5.6 Z"
               metal)
        ; inner border
        (stroke "M 32 11.2 C 38.4 13.6 44.6 14.6 49.4 14.6 C 49.4 30.4 44.4 42.8 32 51.4 C 19.6 42.8 14.6 30.4 14.6 14.6 C 19.4 14.6 25.6 13.6 32 11.2 Z"
                metal-shade (/ 1.8 s))
        ; upper light band
        (flat "M 32 5.6 C 39.6 8.8 47.4 10 54 10 L 54 15 C 47 15 39 13.8 32 10.6 C 25 13.8 17 15 10 15 L 10 10 C 16.6 10 24.4 8.8 32 5.6 Z"
              metal-light)
        ; centre stripe
        (flat "M 29.6 12.6 L 34.4 12.6 L 34.4 30 L 29.6 30 Z" accent)
        ; boss
        (circle 32 30.6 6.4 :fill steel-base :stroke outline :stroke-width ow)
        (circle 32 30.6 2.6 :fill accent :stroke "none" :stroke-width 0)
        (circle 30.2 28.8 1.6 :fill steel-hi :stroke "none" :stroke-width 0)
        ; rivets
        (circle 17.4 17 1.8 :fill steel-hi :stroke outline :stroke-width thin)
        (circle 46.6 17 1.8 :fill steel-hi :stroke outline :stroke-width thin)
        (circle 32 45.6 2.2 :fill steel-dark :stroke outline :stroke-width thin)
        (if rare? (sparkle 43 24 4 accent) (flat "M 0 0 L 0 0 Z" "none"))))

    ; --- key --------------------------------------------------------------
    (define (draw-key)
      (group
        ; bow ring
        (circle 32 17.4 9.8 :fill "none" :stroke outline :stroke-width (/ 7.2 s))
        (circle 32 17.4 9.8 :fill "none" :stroke steel-base :stroke-width (/ 4.6 s))
        (circle 32 17.4 11.8 :fill "none" :stroke steel-hi :stroke-width thin)
        ; shaft
        (shape "M 29.2 26 L 34.8 26 L 34.8 50 L 29.2 50 Z" steel-base)
        (flat "M 30.4 27 L 31.8 27 L 31.8 49 L 30.4 49 Z" steel-hi)
        ; bit
        (shape "M 34.8 40 L 42.6 40 L 42.6 44.4 L 34.8 44.4 Z" steel-base)
        (shape "M 34.8 46.6 L 40.6 46.6 L 40.6 51 L 34.8 51 Z" steel-base)
        ; tip
        (shape "M 29.2 50 L 34.8 50 L 34.8 54.4 L 27.4 54.4 Z" steel-dark)
        (if rare? (sparkle 45 10 4 accent) (flat "M 0 0 L 0 0 Z" "none"))))

    ; --- gem --------------------------------------------------------------
    (define (draw-gem)
      (group
        (shape "M 22.4 9.4 L 41.6 9.4 L 53 25.4 L 32 56.6 L 11 25.4 Z" r1)
        ; table
        (flat "M 22.4 9.4 L 41.6 9.4 L 38.6 19.4 L 25.4 19.4 Z" r3)
        ; crown facets
        (flat "M 22.4 9.4 L 25.4 19.4 L 11 25.4 Z" r2)
        (flat "M 41.6 9.4 L 38.6 19.4 L 53 25.4 Z" r2)
        ; pavilion facets
        (flat "M 11 25.4 L 25.4 19.4 L 32 56.6 Z" r2)
        (flat "M 53 25.4 L 38.6 19.4 L 32 56.6 Z" r0)
        ; facet edges
        (stroke "M 11 25.4 L 53 25.4" outline thin)
        (stroke "M 25.4 19.4 L 38.6 19.4" outline thin)
        (stroke "M 32 25.4 L 32 56.6" r0 thin)
        ; glints
        (flat "M 26.8 12 L 32 6.6 L 37.2 12 Z" highlight)
        (sparkle 22.4 18.4 3.2 highlight)
        (if rare? (sparkle 41 33 3.6 accent) (flat "M 0 0 L 0 0 Z" "none"))))

    ; --- scroll -----------------------------------------------------------
    (define (draw-scroll)
      (group
        ; paper
        (shape "M 16 12 L 48 12 L 48 52 L 16 52 Z" neutral)
        ; text lines
        (stroke "M 21 24 L 43 24" wood-dark thin)
        (stroke "M 21 30 L 39 30" wood-dark thin)
        (stroke "M 21 36 L 43 36" wood-dark thin)
        (stroke "M 21 42 L 34 42" wood-dark thin)
        ; ribbon
        (flat "M 16 16 L 48 16 L 48 19.4 L 16 19.4 Z" accent)
        ; left roll
        (shape "M 13.6 9.6 L 18.6 9.6 C 20.6 9.6 21.6 10.8 21.6 12.8 L 21.6 51.2 C 21.6 53.2 20.6 54.4 18.6 54.4 L 13.6 54.4 C 11.6 54.4 10.6 53.2 10.6 51.2 L 10.6 12.8 C 10.6 10.8 11.6 9.6 13.6 9.6 Z"
               wood-base)
        (stroke "M 14.6 12.4 L 14.6 51.6" wood-hi (/ 1.8 s))
        (circle 16.1 14.4 1.9 :fill wood-hi :stroke outline :stroke-width thin)
        ; right roll
        (shape "M 45.4 9.6 L 50.4 9.6 C 52.4 9.6 53.4 10.8 53.4 12.8 L 53.4 51.2 C 53.4 53.2 52.4 54.4 50.4 54.4 L 45.4 54.4 C 43.4 54.4 42.4 53.2 42.4 51.2 L 42.4 12.8 C 42.4 10.8 43.4 9.6 45.4 9.6 Z"
               wood-base)
        (stroke "M 49.4 12.4 L 49.4 51.6" wood-hi (/ 1.8 s))
        (circle 47.9 49.6 1.9 :fill wood-hi :stroke outline :stroke-width thin)
        ; wax seal
        (if rare? (group
                    (circle 32 45 4.6 :fill danger :stroke outline :stroke-width thin)
                    (flat "M 30.4 43.4 L 33.6 43.4 L 33.6 46.6 L 30.4 46.6 Z" accent))
            (flat "M 0 0 L 0 0 Z" "none"))))

    (with-transform
      (group
        (if (string=? kind "potion") (draw-potion)
            (if (string=? kind "sword") (draw-sword)
                (if (string=? kind "shield") (draw-shield)
                    (if (string=? kind "key") (draw-key)
                        (if (string=? kind "gem") (draw-gem) (draw-scroll)))))))
      (compose (translate ox oy) (scale s)))))