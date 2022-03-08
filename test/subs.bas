# Test program for the -g command line option.
# The -g option in turn is just a test for the w_gosub() API,
# which is meant for callbacks from applications embedding WTS

print "no sub"
end

one:
	print "The first sub"
	return

two:
	print "The second sub"
	return

three:
	print "The third sub"
	return