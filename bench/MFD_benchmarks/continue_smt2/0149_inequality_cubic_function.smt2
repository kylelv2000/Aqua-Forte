(set-logic UFNIRA)
(declare-fun f (Real) Real)
(assert (not (= (f 1.0) 0.0)))
(check-sat)
