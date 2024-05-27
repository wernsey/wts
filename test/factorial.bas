proc fac(X)
    if x <= 1 then return 1
    return X * fac(X-1)
end proc

print fac(6)