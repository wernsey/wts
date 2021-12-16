start:
a = 5
x:
	b = 6
	gosub subroutine
y:
	a = b
	
print a, " ", b, " ", c
end

subroutine:
	c = "Hello World!"
	return
