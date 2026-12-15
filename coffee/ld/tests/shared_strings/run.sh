# Run from the repository root with coffee2 on PATH and a fresh scratch directory.
set -eu
d=coffee/ld/tests/shared_strings
w=${1:?supply a scratch directory}
mkdir -p "$w"
for name in owned bad; do
    coffee2 "$d/$name.cf" --pic --emit-obj --verify -O0 -j 1 -o "$w/input_$name.o"
done
coffee2 "$d/check.cf" -I coffee/ld/src -I coffee/ir/src -I coffee/driver/src -I coffee/lexer/src --verify -j 1 -o "$w/check"
cp "$d/client.cf" "$d/owned.cfc" "$w/"
cd "$w"
./check
coffee2 client.cf --no-cc --verify -j 1 -o client
./client
# A sibling owned.o would silently bypass the shared library.
mv libowned.so libowned.hidden
status=0
./client 2>missing.log || status=$?
mv libowned.hidden libowned.so
test "$status" -ne 0
grep -q 'libowned.so' missing.log
