# Turbo C (v2.01) Makefile
# To invoke, use the command line `make -fMAKEFILE.TCC`

# Set the `tc_path` variable correctly first.
# There are a lot of things in here that don't match what I read
# in the manual, but I suspect that the issue is in how DOSBox
# handles environment variables...

# Make sure this path is correct:
tc_path=c:\tc

# Use the medium model
mdl=m

# Remove this when ready:
#DEBUG=1

cflags= -m$(mdl)
lflags= /d

source = src\wts.c src\main.c src\getopt.c src\io.c
objects = wts.obj main.obj getopt.obj io.obj

!if $d(DEBUG)
cflags= $(cflags) -N -y -v -Iinclude
lflags= $(lflags) /s
!else
cflags= $(cflags) -DNDEBUG -Iinclude
lflags= $(lflags) /x
!endif

wts.exe : $(objects)
	tlink $(lflags) $(tc_path)\lib\c0$(mdl) $(objects), $*, , $(tc_path)\lib\c$(mdl)

debug:
	make -DDEBUG=1

#.c.obj:
#	tcc $(cflags) -c $<

wts.obj: src\wts.c include\wts.h
	tcc $(cflags) -c src\wts.c
main.obj: src\main.c include\wts.h
	tcc $(cflags) -c src\main.c
io.obj: src\io.c include\seqio.h
	tcc $(cflags) -c src\io.c
getopt.obj: src\getopt.c
	tcc $(cflags) -c src\getopt.c

clean:
	-del *.obj
	-del *.exe
	-del *.map
