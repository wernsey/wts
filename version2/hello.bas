5 LET a$ = "the value of A$"
10 PRINT "hello world", 5, a$, b, c
20 GOSUB 50: GOTO 30
25 PRINT "this is invisible"
30 PRINT "goodbye"
31
32 REM a comment
40 end
50 print "a subroutine"
60 return