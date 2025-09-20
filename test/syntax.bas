# This is a comment

# Calling a built-in function
PRINT("Hello World");

# The parenthesis are optional if you call a function
# at the statement level, so this is equivalent:
PRINT "Hello World";

# Just be careful: The parenthesis are required at
# the expression level.

PRINT "`IF` statements:";

A = input("Input a number:");

# Regular form of the IF statement:
If A = 1 THEN
BEGIN
    PRINT("ONE");
    PRINT("SEE ME")
END
ELSE IF A = 2 THEN
    PRINT "TWO"
ELSE IF A = 3 THEN
    PRINT "THREE"
ELSE
    PRINT "Something else..";

IF A = 4 THEN PRINT "A is four";

IF A = 5 THEN PRINT "It is five" ELSE PRINT "it is not five";

PRINT "`WHILE..WEND` loop:";
A = 1;
WHILE A < 5 DO BEGIN
    PRINT("A is", A);
    A = A + 1
END;

PRINT "`DO..LOOP...` loop:";
A = 0;
DO
   PRINT "A is ", A;
   A = A+1
LOOP WHILE A < 5;

DO
    A = A-1;
    PRINT "A is ", A
LOOP UNTIL A = 0;

PRINT "`BREAK` and `CONTINUE` statements:";
A = 0;
WHILE A <= 200 DO
BEGIN
    A = A + 1;
    if A = 5 then break;
    if A = 2 then continue;
    PRINT "A is now", A;

    B = 0;
    DO
        B = B+1;
        IF B = 2 THEN continue;
        IF B = A THEN BREAK;
        PRINT "B is now", B
    LOOP UNTIL B > 100
END;

PRINT "`FOR..TO` loop:";
FOR I = 2 TO 10 STEP 2
    PRINT "I is", I;

PRINT "`FOR..DOWNTO` loop:";
FOR I = 20 DOWNTO 8 STEP -4
    PRINT "I is", I;

PRINT "Simple form:";
FOR I = 1 TO 5 PRINT "I is", I;

# Arrays are indexed from 1
PRINT "`FOR..IN array` loop:";

A = [23, 32, 12, 63, 58, 14, 87, 42, 36, 95];

FOR I IN A
BEGIN
    IF A[I] = 12 then continue;
    PRINT I, A[I];
    IF A[I] = 58 then break
END;

PRINT "Simple form:";
FOR I IN A PRINT A[I];

PRINT "`FOR..IN dict` loop:";

A = { "one":1, "two":2, "three":3, "four":4, "five":5, "six":6 };

FOR K IN A
BEGIN
    #if k = "six" then continue;
    PRINT K, A[K]
    #if k = "five" then break
END;

PRINT "Simple form:";
FOR K IN A PRINT K, A[K];

# FIXME: The 1,2,3 options don't seem to work on Amiga anymore.
PRINT "`SELECT` statement (type 'exit' to quit):";
DO
SELECT INPUT()
    CASE 1, 'a', "A":
    begin
        PRINT "Option 1";
        PRINT "Another statement"
    end
    CASE 2, "b", "B":
        PRINT "Option 2"
    CASE 3, "c", "C":
        PRINT "Option 3"
    CASE "foo":
        PRINT "bar"
    CASE "bar":
        PRINT "foo"
    CASE "exit":
        BREAK
    CASE "nothing": # You don't actually need a body
    DEFAULT:
        PRINT "Default option"
END
LOOP;

# Declaring a function:
def fac(X)
begin
    if x <= 1 then return 1;
    return X * fac(X-1)
end;

# shorter version with one statement:
def sqr(X) return X*X;

# Calling a function:
print "fac(6) = ", fac(6);
print "sqr(12) = ", sqr(12);

PRINT "fin";