x = "foo"&"bar";
x = "";

n = "na" & "me";

A = {};

A[n] = "dummy";
A["xxx"] = n;
A[200] = 1234;
A[n] = "mickey";
A["surname"] = "mouse";
A["foo"] = "bar";

n = "name";
#GC

print A["xxx"], A[n],  A["surname"], A[200];

print "iterating:";

for key in A
    print key & " => " & A[key];

B = {};
for i = 1 to 20
    B["key"&i] = "value " & i;

print "iterating, part 2:";
for key in B
    print key & " => " & B[key];

PRINT "B is ", B;

PRINT "Looping with CONTINUE and BREAK:";
A = { "one":1, "two":2, "three":3, "four":4, "five":5, "six":6 };
FOR K IN A
begin
    if k = "five" then continue;
    PRINT K, A[K];
    if k = "six" then break
end;

print "fin.";