filename = 'test.out';

ofile = OPEN(filename, 'output');
print "Opened output file as", ofile;

WRITE ofile, "Orc", 9, 12, "rusty sword";
WRITE ofile, "Cave Troll", 12, 14, "club";

CLOSE ofile;

ifile = OPEN(filename, 'input');
print "Opened input file as", ifile;

for i = 1 to 2
begin
	READ ifile, @name, @strength, @gold, @weapon;
	print "Got creature:", name, strength, weapon, gold
end;

CLOSE ifile;

print "fin.";
