A = dim(10)

x = "a" & " string"

A[1] = "Hel" & "lo"
A[5] = 20
A[4] = x
A[6] = 30
A[7] = "hello"

print A[1]
print A[5]
print A[6]
print A[7]

A = dim(10)
A[1] = "Good" & "bye"
A[4] = x
print "A[1] is", A[1]
print "A[4] is", A[4]
print "A[7] is", A[7]

B = A

gc

print "A[1] is", A[1]
print "A[4] is", A[4]
print "A[7] is", A[7]
