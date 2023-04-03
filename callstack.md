# Notes about the Call Stack

Consider this script:

```txt
foo "arg"
proc foo
    return 8
end
PRINT "Hello"
```

It compiles to the following bytecode:

```txt
; To call a procedure:
; Step 1, push BP
  0000 PUSHBP
; Args are pushed here:
  0002 PUSHS    001E ; "arg"
; So the arg[0] is at stack[bp+0], arg[1] at stack[bp+1], etc.
; Call the procedure:
  0004 CALL     000C ; FOO

; The compiler inserts this instruction
; to skip over the proc
  0008 JMP      001E

; This is the function entry point
; Step 1 is to store FP
  000C PUSHFP
; Now space is reserved for local variables:
; local0 is at stack[fp+0], local1 is at stack[fp+1], etc
; FIXME: Actually implement local variables
  000E RSRV     7    ; 7 local variables
  0012 PUSHN    8
  0014 POPV     0    ; return value
  0016 RET
; The compiler inserts an implicit "return 0" in case
; there's no explicit return statement.
  0018 PUSHN    0
  001A POPV     0    ; return value
  001C RET

; Calling an external function:
; Step 1: Push the base pointer:
  001E PUSHBP
; Now push all the arguments:
  0020 PUSHS    003E ; "Hello"
; Call the external function:
; (CALLX knows how many args there are: argc = sp-bp)
  0022 CALLX    0003 ; PRINT
  0024 END
```

## `CALL` case:

This is what the callstack looks like immediately after the
proc is entered (after the `PUSHFP` and `RSRV` instructions
are executed):

```txt
....     <- sp
local2
local1   <- fp
old fp
return address
arg2(20)
arg1(10) <- bp
old bp
....
```

The `RET` instruction clears the stack by doing:

```
sp = bp - 1;
bp = stack[sp];
```

## `CALLX` case:

This is what the callstack looks like immediately after
the `CALLX` instruction is entered:

```txt
....     <- sp
arg2(20)
arg1(10) <- bp
oldbp
....
```

When the external call is done, the stack is also
cleared through:

```
sp = bp - 1;
bp = stack[sp];
```