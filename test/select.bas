DO
SELECT INPUT()
    CASE 0, "exit"
        BREAK
    CASE 1, "a", "A"
        PRINT "Option 1 chosen"
    CASE 2, 'b', "B"
        PRINT "Option 2 chosen"
    CASE 3, 'c', "C"
        PRINT "Option 3 chosen"
    CASE 'z', "nothing" # You don't actually need a body
    DEFAULT
        PRINT "Default option"
END SELECT
LOOP