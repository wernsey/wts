print min(8, 3, 6, -5, 7, -4, 2, 8, 13, 3, 4, 7);
print max(8, 3, 6, -5, 7, -4, 2, 8, 13, 3, 4, 7);

print asc('A'), " ", chr(65);

X = "Hello World abc XYZ";
print len(X);
print ucase(X);
print lcase(X);

print '* LEFT ...: "',left(X, 5), '"';
print '* RIGHT ..: "', right(X, 3), '"';
print '* MID ....: "', mid(X, 7, 5), '"';

print '* LEFT ...: "',left(X, 25), '"';
print '* RIGHT ..: "', right(X, 25), '"';
print '* MID ....: "', mid(X, 1, 0), '"';

print '* TRIM ...: "', trim(" \t\n to be trimmed\t  "), '"';

print instr(X, "Wor"), ' ', instr(X, "War");

print iif(1, "right", "wrong");
print iif(0, "wrong", 1234);


print '* ABS ....: ', abs(-10), abs(0), abs(10);

print '* RND ....: ', rnd();
print '* RND ....: ', rnd(4);
print '* RND ....: ', rnd(5,10);

print '* MATCH ..: ', MATCH('foooooo', 'f*o');
print '* MATCH ..: ', MATCH('foooooo', 'f*a');
print '* MATCH ..: ', MATCH('fooooob', 'f*oo?');

print 'TYPEOF(0) ........:', TYPEOF(0);
print 'TYPEOF("foo") ....:', TYPEOF("foo");
print 'TYPEOF([1]) ......:', TYPEOF([1]);
print 'TYPEOF({1:"x"}) ..:', TYPEOF({1:"x"});

print "fin";

#print undefed('x')
#printf 'x'