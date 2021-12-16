10 LET A = 12
20 PRINT "A < 15? ", A < 15
30 IF A < 15 THEN PRINT "It is!" : GOTO 50
40 PRINT "It isn't :("
50 PRINT "-----"
60 IF A < 15 GOTO 80
70 PRINT "It is borked" : GOTO 110
80 PRINT "It isn't borked"
90 IF 5 > 6 THEN 70
100 PRINT "It isn't borked"
110 PRINT "The end"