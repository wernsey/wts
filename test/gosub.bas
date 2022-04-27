print ">>> top"
gosub one
print "<<< top"
end

one:
	print ">>> one"
	gosub three
	print "<<< one"
	return

two:
	print "--- two"
	return

three:
	print ">>> three"
	gosub two
	print "<<< three"
	return