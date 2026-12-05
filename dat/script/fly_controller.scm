#include "dat/script/include/lib.scm"

(define (fly-controller linear-speed rotation-speed)
  ; get input
  (define x (- (if (get-key "down" "d") 1 0)
               (if (get-key "down" "a") 1 0)))

  (define z (- (if (get-key "down" "w") 1 0)
               (if (get-key "down" "s") 1 0)))

  (define y (- (if (get-key "down" "space")      1 0)
               (if (get-key "down" "left shift") 1 0)))
  
  ; base vectors
  (define forward (quat-rotate
      (get-transform-rotation (get-field "Transform"))
      (float3 0 0 -1)))
  (define up (float3 0 1 0))

  ; rotate
  (rotate (quat-angle-axis
            (*
              (- 0 x)
              (*
                delta-time
                rotation-speed))
            up))

  ; translate
  (define translation
      (+
        (* up      y)
        (* forward z)))

  (translate
    (*
      translation 
      (*
        delta-time 
        linear-speed))))

(define (start)
  (require-field "float" "Lin. Speed")
  (require-field "float" "Rot. Speed"))

(define (update)
  (fly-controller
    (get-field "Lin. Speed")
    (get-field "Rot. Speed")))
