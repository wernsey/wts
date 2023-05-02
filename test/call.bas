# ./wts -Cfoo -Cbar -Cfoo test/call.bas

proc foo(a, b, c)
    print "foo: initially:", a, ",", b, "and", c
    call(@bar, 4,5,6)
    print "foo: afterwards:", a, ",", b, "and", c
end

proc bar(a, b, c)
    print "bar: ", a, ",", b, "and", c
end

#call(@foo, 1,2,3)

print "nothing to see here"