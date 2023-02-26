# Watcom Makefile
# To invoke, use the command line `wmake /f MAKEFILE.WAT`

CC = wcc386
LD = wlink

cflags= 
lflags= 

source=wts.c main.c getopt.c io.c
objects=wts.obj main.obj getopt.obj io.obj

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

wts.obj: wts.c wts.h
main.obj: main.c wts.h
io.obj: io.c seqio.h

clean: .symbolic
	-del *.obj
	-del *.exe
