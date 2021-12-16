10 PRINT "Hello"
20 READ A, A$, B, B
30 PRINT "A = ", A, "; B = ", B
40 PRINT "A$ = ", A$
50 PRINT "Second read:"
60 READ A, A$, B, B
70 PRINT "A = ", A, "; B = ", B
80 PRINT "A$ = ", A$
90 RESTORE
100 PRINT "After RESTORE"
110 READ A, A$, B, B
120 PRINT "A = ", A, "; B = ", B
130 PRINT "A$ = ", A$
140 PRINT "Goodbye"
150 DATA 1, "a string", 42, -55
160 DATA 2, "more string", 0, 42