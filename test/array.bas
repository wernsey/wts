DIM A[10]

A[1] = "Hel" & "lo"
A[5] = 20
A[6] = 30
A[7] = "hello"

print A[1]
print A[5]
print A[6]
print A[7]

B = A
print "B[1] is", B[1]

DIM A[10]
A[1] = "Good" & "bye"
print "A[1] is", A[1]
print "A[7] is", A[7]
print "B[1] is", B[1]

gc

print "A[1] is", A[1]
print "A[7] is", A[7]
print "B[1] is", B[1]