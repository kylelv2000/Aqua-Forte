(set-logic UFNIRA)
(declare-fun f (Int) Real)
(assert (forall ((x Int) (y Int)) (= (f (+ x y)) (+ (f x) (f y)))))
(assert (forall ((x Int)) (= (f (* 2 x)) (* 2 (f x)))))
(assert (= (f 0) 0.0))
(assert (= (f 1) 1.0))
(define-fun-rec a ((n Int)) Real
(ite (<= n 0) 0.0
(+ (f n) (a (- n 1.0)))))
(assert (= (a 5.0) 15.0))
(check-sat)
