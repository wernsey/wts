filename = 'test.out'
ofile = open(filename, 'output')
print "Opened output file as", ofile

write ofile, "Orc", 9, 12, "sword"
write ofile, "Troll", 12, 14, "club"

close ofile

ifile = open(filename, 'input')
print "Opened input file as", ifile

i = 2
loop:
	read ifile, @name, @strength, @gold, @weapon
	print "Got creature:", name, strength, weapon, gold
	i = i - 1
	if i > 0 then goto loop	

close ifile

print "fin."
