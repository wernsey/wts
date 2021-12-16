if 0 then print("IF 0!")
if 1 then print("IF 1!")

in = input("[0/1]> ")

if in then gosub true else gosub false

end

true :
	print("it is true")
	return
false :
	print("it is false")
	return 	
	
