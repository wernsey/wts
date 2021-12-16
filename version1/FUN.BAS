10 LET Y$ = "Hello to the World"
PRINT abs(30), " ", abs(-30)
PRINT "|" + left$(Y$, 5) + "|"
PRINT "|" + right$(Y$, 5) + "|"
PRINT "|" + mid$(Y$, 7, 6) + "|"
PRINT "Len: ", len(Y$) :PRINT "instr: ", instr(Y$, "to")," "  ,instr(Y$, "ot")
PRINT "str$: ", str$(4), str$(2)
PRINT "val: ", val("40") + 2
PRINT "chr$: ", chr$(65)
PRINT "asc: ", asc("A")
PRINT "trim: '" + trim$("    \t foo bar \n \t ") + "'"
PRINT "trim: '" + trim$("    \t  \n \t ") + "'"
PRINT "trim: '" + trim$("") + "'"
PRINT "ucase: '" + ucase$(" AbCd123% ") + "'"
PRINT "lcase: '" + lcase$(" AbCd123% ") + "'"