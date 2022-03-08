# https://en.wikipedia.org/wiki/99_Bottles_of_Beer


# The presence of this variable causes an assertion failure:
a = "some string"

b = 99

loop:
	print b & " bottles of beer on the wall. " & b & " bottles of beer. Take one down, pass it around, " & (b-1) & " bottles of beer on the wall"
	#print a
	b = b - 1
	if b > 1 then goto loop
	
print "one bottle of beer on the wall. One bottle of beer. Take one down, pass it around, no more bottles of beer on the wall"

print "No more bottles of beer on the wall, no more bottles of beer."
print "We've taken them down and passed them around; now we're drunk and passed out! "
