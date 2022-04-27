print '""               => ', llen(""), " (expect 0)"
print '"  "             => ', llen("  "), " (expect 1)"
print '";"              => ', llen(";"), " (expect 1)"
print '";"              => ', llen("; "), " (expect 2)"
print '";;"             => ', llen(";;"), " (expect 2)"
print '"A;;B"             => ', llen("A;;B"), " (expect 3)"
print '"A"              => ', llen("A"), " (expect 1)"
print '" lead"          => ', llen(" lead"), " (expect 1)"
print '"trail "         => ', llen("trail "), " (expect 1)"
print '"trail ;"        => ', llen("trail ;"), " (expect 1)"
print '" trim "         => ', llen(" trim "), " (expect 1)"
print '"A;B"            => ', llen("A;B"), " (expect 2)"
print '"A;B;"           => ', llen("A;B;"), " (expect 2)"
print '"A;B;C"          => ', llen("A;B;C"), " (expect 3)"
print '"A;;B;;C"        => ', llen("A;;B;;C"), " (expect 5)"
print '"  A; ; B ;;C  " => ', llen("  A; ; B ;;C  "), " (expect 5)"
print '"  A; ; B ;;C D" => ', llen("  A; ; B ;;C D"), " (expect 5)"
print '"a; ;b" => ', llen('a; ;b'), " (expect 3)"



list = "  A; ; B ;;C D; e"
count = llen(list)

print "List is '", list, "'"
print "Count is ", count
n = 1
loop:
	print "lget(list,", n ,") is '", lget(list, n), "'"
	n = n + 1
	if n <= count then goto loop
	
print "list(0) is '", lget(list, 0), "'"
print "list(-1) is '", lget(list, -1), "'"
print "list(10) is '", lget(list, 10), "'"


x = ''
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = ';'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = ' ; b'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = 'aa'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = 'aa;'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = ';aa'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = 'aa; bb'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = 'aa; bb ;'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

x = '   aa  ;   bb ; c;d;e'
print "* lhead('" & x & "') is '", lhead(x), "'\n  ltail('" & x & "') is '", ltail(x), "'"

print "* ltail(ltail('" & x & "')) is '", ltail(ltail(x)), "'"

print "LADD() tests:"
print "* '", ladd('','a'), "'"
print "* '", ladd('   ','a'), "'"
print "* '", ladd('a','b'), "'"
print "* '", ladd('a','b  '), "'"
print "* '", ladd('a','  b  '), "'"
print "* '", ladd('a;','b'), "'"
print "* '", ladd('a',''), "'"
print "* '", ladd('a','', 'c'), "'"
print "* '", ladd('a;',''), "'"
print "* '", ladd('a;','', 'c'), "'"
print "* '", ladd('a;b','c'), "'"
print "* '", ladd('a; b ; c ','d   '), "'"

print "* '", ladd('a; b ; c ','d   ', '  e ', 'f', 123), "'"
print "* '", ladd('','a', 'b', 'c', 'd   ', '  e ', 'f', 123), "'"

print "LDEL() tests:"
print "* '", LDEL('a;b;c',1), "'"
print "* '", LDEL('a;b;c',2), "'"
print "* '", LDEL('a;b;c',3), "'"
print "* '", LDEL('a;b;c;',3), "'"
print "* '", LDEL('a;b;c;d',3), "'"
print "* '", LDEL('aa;bb;cc',1), "'"
print "* '", LDEL('aa;bb;cc',2), "'"
print "* '", LDEL('aa;bb;cc',3), "'"
print "* '", LDEL('aa;bb;cc',0), "'"
print "* '", LDEL('aa;bb;cc',4), "'"
print "* '", LDEL(';',1), "'"
print "* '", LDEL('a;',1), "'"
print "* '", LDEL('a; ',1), "'"
print "* '", LDEL('a;b',1), "'"

print "LSET() tests:"
print "* '", LSET('a;b;c', 1, 'XX'), "'"
print "* '", LSET('a;b;c', 2, 'XX'), "'"
print "* '", LSET('a;b;c', 3, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc', 1, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc', 2, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc', 3, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc', 4, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc;', 4, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc; ', 4, 'XX'), "'"
print "* '", LSET('aaaaa;;ccccc;', 1, 'XX'), "'"
print "* '", LSET('aaaaa;;ccccc;', 2, 'XX '), "'"
print "* '", LSET('aaaaa;;ccccc;', 3, 'XX'), "'"
print "* '", LSET('aaaaa;bbbbb;ccccc;', 2, ''), "'"
print "* '", LSET('aaaaa;  XXXX  ;ccccc;', 2, 'bbbb'), "'"
print "* '", LSET(';;;', 1, '---'), "'"
print "* '", LSET(';;;', 2, '---'), "'"
print "* '", LSET(';;;', 3, '---'), "'"


print "LFIND() tests:"
print "* '", LFIND(' foo ;bar ; baz', 'foo'), "'"
print "* '", LFIND(' foo ;bar ; baz', 'bar'), "'"
print "* '", LFIND(' foo ;bar ; baz', 'baz'), "'"
print "* '", LFIND(' foo ;bar ; baz', 'fred'), "'"
print "* '", LFIND(' foo ;bar ; baz', ''), "'"
print "* '", LFIND('', 'foo'), "'"
print "* '", LFIND(' 1 ; 34 ; 42;32;25; 9;5', 42), "'"
print "* '", LFIND(' 1 ; 34 ; 42;32;25; 9;5', 5), "'"
print "* '", LFIND(' 1 ; 34 ; 42;32;25; 9;5', 32), "'"
print "* '", LFIND(' 1 ; 34 ; 42;32;25; 9;5', 1), "'"
print "* '", LFIND(' 1 ; 34 ; 42;32;25; 9;5', 36), "'"
