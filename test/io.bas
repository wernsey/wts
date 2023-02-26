filename = 'test.out'

ofile = OPEN(filename, 'output')
print "Opened output file as", ofile

WRITE ofile, "Orc", 9, 12, "rusty sword"
WRITE ofile, "Cave Troll", 12, 14, "club"

CLOSE ofile

ifile = OPEN(filename, 'input')
print "Opened input file as", ifile

i = 2
loop:
	READ ifile, @name, @strength, @gold, @weapon
	print "Got creature:", name, strength, weapon, gold
	i = i - 1
	if i > 0 then goto loop	

CLOSE ifile

print "fin."
