# This is just to test whether the runtime.max_cycles mechanism works.
# Run it like so, and the interpreter should yield after 1000 instructions:
# ./wts -v -Y 1000 test/inf.bas

WHILE 1 DO
    PRINT "working"
WEND