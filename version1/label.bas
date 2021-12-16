LET X = 1
loop: PRINT X
LET X = X+1
IF X <= 5 THEN GOTO loop
loop2: 
LET X = X-1
PRINT X
if X > 0 THEN loop2
PRINT "done"