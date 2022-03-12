print min(3, 6, 7, 4, 2, 8)
print max(3, 6, 7, 4, 2, 8)

print asc('A'), " ", chr(65)

X = "Hello World"
print len(X)
print ucase(X)
print lcase(X)

print '"',left(X, 5), '"'
print '"', right(X, 5), '"'
print '"', mid(X, 4, 8), '"'

print '* "',left(X, 25), '"'
print '* "', right(X, 25), '"'
print '* "', mid(X, 1, 0), '"'

print '"', trim("  to be trimmed\t  "), '"'

print instr(X, "Wor"), ' ', instr(X, "War")

print iif(1, "right", "wrong")
print iif(0, "wrong", 1234)

print "fin"

#print undefed('x')
#printf 'x'