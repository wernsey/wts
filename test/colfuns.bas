PRINT "Array:";
A = [23, 32, 12, 63, 7, 58, 14, 87, 2, 42, 36, 95, 15];
FOR I IN A PRINT I, "=>", A[I];
print "Find 87: ", FIND(A, 87);
print "Find 23: ", FIND(A, 23);
print "Find 64: ", FIND(A, 64);

B = COPY(A);

PRINT "Sorting:";
SORT A;
FOR I IN A PRINT I, "=>", A[I];

PRINT "Reverse:";
REVERSE A;
FOR I IN A PRINT I, "=>", A[I];

PRINT "Shuffle:";
SHUFFLE A;
FOR I IN A PRINT I, "=>", A[I];

PRINT "Copy:";
FOR I IN B PRINT I, "=>", B[I];

PRINT "Dict:";
D = {"foo":3, "baz":2, "quux":1, "bar":4};
C = COPY(D);
C['xxx'] = 6;
C['yyy'] = 8;
C['zzz'] = 9;
FOR I IN C PRINT I, "=>", C[I];
print "Find 1: ", FIND(C, 1);
print "Find 3: ", FIND(C, 3);
print "Find 5: ", FIND(C, 5);
print "Find 6: ", FIND(C, 6);

PRINT "Original:";
FOR I IN D PRINT I, "=>", D[I];
