# Small test program to test the short-circuiting behaviour

proc true()
begin
    print "true";
    return 1
end;

proc false()
begin
    print "false";
    return 0
end;

print "true() and false():";
print "=", true() and false();

print "false() and true():";
print "=", false() and true();

print "true() or false():";
print "=", true() or false();

print "false() or true():";
print "=", false() or true();

print "false() or false() or false():";
print "=", false() or false() or false();

print "false() or true() or true():";
print "=", false() or true() or true();

print "true() or false() or false():";
print "=", true() or false() or false();

print "false() or true() and true():";
print "=", false() or true() and true();

print "(true() or false()) and true():";
print "=", (true() or false()) and true();

# Using 'OR' for default values:
Print "Input something, or leave blank for default";
X = INPUT() or "default";
Print "X is", X;

# Without short-circuiting, you'll get an error in the `print` call:
proc error_on_0(x)
begin
    if not x then error("Zero");
    return "no error"
end;

Y = 0;
print Y and error_on_0(Y);