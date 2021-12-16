5 FOR option = 1 TO 4
10 ON option GOTO 50, 30, 40
20 PRINT "No destination": GOTO 60
30 PRINT "option 2" : GOTO 60
40 PRINT "option 3" : GOTO 60
50 PRINT "option 1" : GOTO 60
60 ON option GOSUB 100, 80, 90 : PRINT "Returned": GOTO 110
80 PRINT "sub 2" : RETURN
90 PRINT "sub 3" : RETURN
100 PRINT "sub 1" : RETURN
110 NEXT option : PRINT "after for" 
