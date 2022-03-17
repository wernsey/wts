# Turbo C (v2.01) Makefile
# To invoke, use the command line `make -fMAKEFILE.TCC`
# Set the `tc_path` variable correctly first.

# Use the medium model
mdl=m

# Make sure this path is correct
tc_path=c:\tc

# Remove this when ready:
DEBUG=1

cflags= -m$(mdl)
lflags= $(tc_path)\lib\c0$(mdl) /d

source = wts.c main.c getopt.c
objects = wts.obj main.obj getopt.obj

!if $d(DEBUG)
cflags= $(cflags) -N -y -v
lflags= $(lflags) /s
!else
cflags= $(cflags) -DNDEBUG
lflags= $(lflags) /x
!endif

wts.exe : $(objects)
	tlink $(lflags) $(objects), $*, , $(tc_path)\lib\c$(mdl)

debug:
	make -DDEBUG=1

.c.obj:
	tcc $(cflags) -c $<

wts.obj: wts.c wts.h
main.obj: main.c wts.h

clean:
	-del *.obj
	-del *.exe
	-del *.map
