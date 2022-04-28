# Program to test the CALL built-in function.

print "At the start of program"

# An advantage of using CALL over GOSUB is that
# CALL can take any expression as parameter, so you could
# do some interesting things (like changing the behaviour
# of a program by changing the subroutine, or getting the
# name of the subroutine from user input). Have fun!
# There is a small performance penalty, though.

subname = "asub"
#subname = "bsub"
#subname = input("sub? [asub/bsub/csub]>")

thesub = @csub

call subname

# Also note that the sub name is not case sensitive.

print "Second call"

print "CALL result: " & call(subname)

print "At end of program"

# Set the second parameter of CALL() to 0 when it
# should not raise errors on non-existent labels
call("notexist", 0)

END

ASUB:
	print "Inside a sub"
	call "bsub"
	print "Back inside a sub"
	return

bSub:
	print "Inside another sub"
	call "csub"
	call thesub
	print "Back inside another sub"
	return
	
cSub:
	print "Inside the third sub"
	return
