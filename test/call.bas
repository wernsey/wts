# ./wts -Cfoo -Cbar -Cfoo test/call.bas

proc foo(a, b, c)
begin
    print "foo: initially:", a, ",", b, "and", c;
    # bar(a*2,b*2,(c+1)*2);
    call(@bar, a*2,b*2,(c+1)*2);
    print "foo: afterwards:", a, ",", b, "and", c
end;

proc bar(a, b, c) print "bar: ", a, ",", b, "and", c;

call(@foo, 1,2,3);

print "nothing to see here";
