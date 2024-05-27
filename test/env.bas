if len(args) > 0 then
	SETENV("Name", args[1])
else
	SETENV("Name", "Stranger")
end if

SYSTEM("echo Hello World, $Name!")
