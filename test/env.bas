if len(args) > 0 then
	SETENV("Name", args[1])
else
	SETENV("Name", "Stranger");

SYSTEM("echo Hello World, $Name!");
