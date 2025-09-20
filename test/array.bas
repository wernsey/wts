A = dim(10);

x = "a" & " string";

# Arrays are indexed from 1
A[1] = "Hel" & "lo";
A[5] = 20;
A[4] = x;
A[6] = 30;
A[7] = "hello";

print A[1];
print A[5];
print A[6];
print A[7];

A = dim(10);
A[1] = "Good" & "bye";
A[4] = x;
print "A[1] is", A[1];
print "A[4] is", A[4];
print "A[7] is", A[7];

B = A;

gc;

print "A[1] is", A[1];
print "A[4] is", A[4];
print "A[7] is", A[7];

A = [10, 20, 30];

print A[1], A[2], A[3];

# Array elements containing arrays:
A[2] = ["x",
"y", "z"];

# Array elements containing dicts:
A[3] = {"foo":"bar", "bar" : "baz"};

print A[2][2];
print A[3]["foo"];

print "Looping through an array:";

A = [23, 32, 12, 63, 58, 14, 87, 42, 36, 95];
FOR I IN A PRINT A[I];

print "Testing REDIM()";

A = [3, 5, 6, 7, 1, 5];
B = REDIM(A, 10);
C = REDIM(A, 3);

PRINT "A:";
FOR I IN A PRINT A[I];
PRINT "B:";
FOR I IN B PRINT B[I];
PRINT "C:";
FOR I IN C PRINT C[I];

print "fin.";