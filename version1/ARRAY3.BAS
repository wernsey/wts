LET X$ = "Hello world"
DIM A$(10)
FOR I = 1 TO 100
	FOR J = 1 TO 10
		LET A$(J) = STR$(I * 100 + J)
		PRINT I, " ", J, " ", A$(J)
	NEXT J
NEXT