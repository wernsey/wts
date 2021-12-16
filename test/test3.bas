a = "hello world"
setb: b = 123

print("C is ", c) 

gosub show
print("you should see this last")
end

show:
print(a, " ", b)
return

TEST:
Print("Inside the test subroutine")
RETURN