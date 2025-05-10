# Run with the `-u` command line option to see
# that all the values are correct

A = {"XXX":"YYY", "bar": 5 + 5 * 5, 123 : 456,
    "child": {"a key":"A value", "b key" : "B value"}, 1:2, 2:3, 3:4,
    "array": [10,20,30,40,50]};

A["foo"] = "bar";

print A["foo"], A["XXX"], A[123];

print A["child"]["a key"];
print A["array"][4];

A["child"]["c key"] = "C value";

D = A["child"];
D["d key"] = "D value";
D["e key"] = {};

C = A["array"];

