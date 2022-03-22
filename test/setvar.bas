# Test program for the `-s` and `-r` command line options which in turn test
# the `w_set_variable_string()` and `w_get_variable_string` API functions.

# Run like so:
# $ ./wts -s foo=bar -s bar=1234 -s fred -v test/setvar.bas
# or
# $ ./wts -r foo -r bar -r baz test/setvar.bas

print "foo = ", foo
print "bar = ", bar
print "baz = ", baz
print "fred = ", fred

vara = 1306
varb = ''

# `@vara` is syntactic sugar for saying `"VARA"`
# Using it with the `VSET` and `VGET` functions
# gives you something akin to pointer symantics. 

variable = @vara
print 'VGET: ', variable, ' = ', vget(variable)
variable = @varb
print 'VGET: ', variable, ' = ', vget(variable)

VSET(@vara, 'a string')
VSET(@varb, 503)

print 'VSET: vara: ', vara
print 'VSET: varb: ', varb

call @subroutine

foo = "This is foo"
bar = 12001

end

subroutine:
	print "inside subroutine"
	return