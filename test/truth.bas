# Run like so: ./wts -s Q=Quux truth.bas
Q = Q OR "default";
PRINT "Q is", Q;

If 0 then
    print "0         truthy"
else
    print "0         falsy";

If 1 then
    print "1         truthy"
else
    print "1         falsy";

If '' then
    print "''        truthy"
else
    print "''        falsy";

If '1' then
    print "'1'       truthy"
else
    print "'1'       falsy";

If '0' then
    print "'0'       truthy"
else
    print "'0'       falsy";

If 'foo' then
    print "'foo'     truthy"
else
    print "'foo'     falsy";

If [] then
    print "[]        truthy"
else
    print "[]        falsy";

If [1] then
    print "[1]       truthy"
else
    print "[1]       falsy";

If {} then
    print "{}        truthy"
else
    print "{}        falsy";

If {'x':'y'} then
    print "{'x':'y'} truthy"
else
    print "{'x':'y'} falsy";
