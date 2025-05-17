/\/\*<<</{
    redir = $2; next
}

/\/\*#include/ {
    print "#include " $2 > redir;
    next
}

/\/\*#extern/ {
    gsub(/.*#extern|\*\/.*/,"");
    print "extern " $0 > redir;
    next
}

/#define.*static/ {next}

redir {
    gsub(/STATIC/,"",$0);
    print $0 > redir
}