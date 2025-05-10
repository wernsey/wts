# This script along with `ramload.bas` tests the ability to save and
# load the VM's RAM to and from a file.
#
# Run the interpreter like so to initialise a couple of variables
# and save those variables to a file called `ram.bin`:
#
#  ./wts -M ram.bin -u test/ramsave.bas save
#
# Then run the interpreter again like this to load all the variables
# from the `ram.bin` file:
#
#  ./wts -m ram.bin -u test/ramload.bas
#
# If it's broken, check whether W_PRESERVE_RAM is set to 1

PRINT "Initialising variables";
A = ["Hello", "World", "Hello " & "World", 101, 201, 301, 401, 501, [11, 12, 13, 14], 701];
B = {"foo": 10, "bar": "Some String", "baz": 30, "fred": {"quux": 1000, "xyzzy": 2000}};
C = "Hello World";
D = 1234;
E = C;

PRINT "A:";
FOR I IN A PRINT I, "=>", A[I];

PRINT "B:";
FOR I IN B PRINT I, "=>", B[I];

PRINT "C:", C;
PRINT "D:", D;
PRINT "E:", E;

PRINT "DONE";