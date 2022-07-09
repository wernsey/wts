# Watcom Makefile
# To invoke, use the command line `wmake /fMAKEFILE.WAT`

CC = wcc386
LD = wlink

cflags= 
lflags= 

source=wts.c main.c getopt.c
objects=wts.obj main.obj getopt.obj

#!if $d(DEBUG)
#cflags= $(cflags) -N -y -v
#lflags= $(lflags) /s
#!else
#cflags= $(cflags) -DNDEBUG
#lflags= $(lflags)
#!endif

wts.exe : $(objects)
	$(LD) file wts.obj,main.obj,getopt.obj

.c.obj:
	$(CC) $(cflags) $<

wts.obj: wts.c wts.h
main.obj: main.c wts.h

clean: .symbolic
	-del *.obj
	-del *.exe
