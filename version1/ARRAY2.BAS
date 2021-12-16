PRINT "###########"
10 LET X = 42, I = 2, J = 1
20 DIM A(3), A$(2)
30 LET Y$ = "Hello world!"
REM 40 PRINT X, " ", Y$
50 LET A(I) = X, A$(J) = Y$ 
70 PRINT A(I), " ", A$(J)
80 INPUT "enter a number:"; A(J)
90 INPUT "enter a word:"; A$(I)
100 PRINT A(J), " ", A$(I)
110 READ A(3), A$(0)
120 PRINT A(3), " ", A$(0)
130 DATA 4321, "Some String Data"