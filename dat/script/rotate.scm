#include "dat/script/include/lib.scm"

(define (update)
  (rotate
    (quat-angle-axis
      0.01
      (float3 0.0 1.0 0.0))))
