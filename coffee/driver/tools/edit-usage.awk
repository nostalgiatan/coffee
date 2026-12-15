# Change the invalid-invocation exit code without affecting --help.
# Keep the same one-byte edit as module_sample.cf.
$0 == "        return usage(2)" {
    sub(/usage\(2\)/, "usage(3)")
    edits++
}
{ print }
END {
    if (edits != 1) {
        print "Expected one return usage(2) in the driver" > "/dev/stderr"
        exit 1
    }
}
