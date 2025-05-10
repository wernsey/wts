# This script is meant to be run with the -s option
# ./wts -s abc=123 -s q=Quux -s p=Fred -u test/globs.bas
# `ABC` is not used in the script, but it should still be in the dump.
# (It is a basic test for when I started storing globals in a dict)

# Garbage for the GC:
X = "1";
X = "2";

X = "Foo";
y = "Bar";
Z = {"x":X, "y":y, "p": p, "q" : Q};
W = [1,2,X,Y,p,q];
Print x, y, z["q"], x, q;
PRINT something(5);
PRINT foo(Z);

# Some additional globals to force the
# globals hash table to rehash
A1 = "123";
A2 = "456";
A3 = "789";
A4 = "ABC";
A5 = "DEF";

proc something(a)
begin
	# `a` is local, so you shouldn't see it in the dump. So is `b`
	local b = 2;
	return (a + 1) * b
end;

proc foo(A)
begin
	local xx = "FOO";
	A["a"] = xx;
	return A["a"]
end;