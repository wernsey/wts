10 DIM A(20), A$(10)
20 LET A(1) = 1
30 LET A$(2) = "Hello"
PRINT A(1), A$(2)

REM C64 basic apparently allowed this.
REM B would've been DIM(10)'ed automatically
REM 40 LET B(1) = 11 : PRINT B(1)

60 LET C = 1
REM This should be an error, because C is already used as a variable
REM 70 DIM C(5) : LET C(1) = 1

DIM B(5)
B(5) = 42
PRINT B(5)