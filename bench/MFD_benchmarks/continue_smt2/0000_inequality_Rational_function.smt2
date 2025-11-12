(set-logic UFNIRA)
(declare-fun f (Real) Real)
(assert (exists ((x Real)) (not (= (f x) (f 0.0)))))
(check-sat)
