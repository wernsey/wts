proc fac(X)
begin
    if x <= 1 then return 1;
    return X * fac(X-1)
end;

print fac(6);