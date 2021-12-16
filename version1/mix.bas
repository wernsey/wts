PRINT "Hello"
PRINT 123
print "1" + "2"
LET A$ = 5
print A$
LET A = "123abc"
PRINT A
LET B$ = ("B$ is this 123abc")
PRINT B$
REM INPUT A
REM PRINT A
PRINT "asc: ", asc("A")
PRINT "chr$: ", chr$(65)

print "Str == 1", "A" = "A"
print "Str == 2", "A" = "B"
print "Str != 1", "A" <> "A"
print "Str != 2", "A" <> "B"

print "12 == '12'", 12 = "12"
print "'12' == 12", "12" = 12

print "A <  A:", "A" < "A"
print "A <= A:", "A" <= "A"
print "A <  B:", "A" < "B"
print "A <= B:", "A" <= "B"
print "A >  B:", "A" > "B"
print "A >= B:", "A" >= "B"
print "B >  A:", "B" > "A"
print "B >= A:", "B" >= "A"
