# Watcom Makefile
# To invoke, use the command line `wmake /f MAKEFILE.WAT`

CC = wcc386
LD = wlink

# I don't know how to specify a stack size with Watcom,
# so use W_REENTRANT=0 to avoid stack overflow errors
cflags= /i=include /dW_REENTRANT=0
lflags=

source = src\wts.c src\main.c src\getopt.c src\io.c
objects = wts.obj main.obj getopt.obj io.obj

#!if $d(DEBUG)
#cflags= $(cflags) -N -y -v
#lflags= $(lflags) /s
#!else
#cflags= $(cflags) -DNDEBUG
#lflags= $(lflags)
#!endif

wts.exe : $(objects)
	$(LD) file wts.obj,main.obj,getopt.obj,io.obj

.c.obj:
	$(CC) $(cflags) $<

wts.obj: src\wts.c include\wts.h
	$(CC) $(cflags) src\wts.c
main.obj: src\main.c include\wts.h
	$(CC) $(cflags) src\main.c
io.obj: src\io.c include\seqio.h
	$(CC) $(cflags) src\io.c
getopt.obj: src\getopt.c
	$(CC) $(cflags) src\getopt.c

clean: .symbolic
	-del *.obj
	-del *.exe
