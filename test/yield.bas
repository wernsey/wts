# ./wts -R test/yield.bas

FOR I = 2 TO 20 STEP 2
begin
    PRINT "I is", I;
    Y = YIELD();
    PRINT "Y is", Y
end;