#!/usr/bin/env bash
# Usage: check-diagnostic-json.sh /absolute/compiler /absolute/scratch
set -euo pipefail
unset CDPATH
ulimit -c 0
if [[ $# != 2 || $1 != /* || $2 != /* || ! -f $1 || ! -x $1 ]]; then
    echo "usage: $0 COMPILER SCRATCH (absolute paths, executable compiler)" >&2
    exit 2
fi
compiler=$1
mkdir -p -- "$2"
run=$(mktemp -d "$2/diagnostic-json.XXXXXXXX")
echo "work=$run"
cd -- "$run"
export TMPDIR="$PWD" TMP="$PWD" TEMP="$PWD"

printf 'def main() -> int\n    return 0\n' >parse.cf
printf 'def main() -> int:\n    return missing\n' >scope.cf
printf 'def main() -> int:\n    return "wrong"\n' >type.cf
printf 'def main() -> int:\n    let a = "hi"\n    let b = take a\n    return len(a)\n' >ownership.cf
escaped='space "quote" \path.cf'
printf 'def main() -> int:\n    return missing + absent\n' >"$escaped"
printf 'def value() -> int:\n    return 1\n' >part.cf
printf 'def other() -> int:\n    return 2\n' >second.cf
cat >aliases.cf <<'CF'
import part as p
import second as q
def main() -> int:
    return p.value() + missing + q.other()
CF

reject() {
    local name=$1 file=$2 rc=0
    shift 2
    "$compiler" "$file" -j 1 "$@" -o app </dev/null >"$name.out" 2>"$name.err" || rc=$?
    if [[ $rc != 1 || -e app || -s $name.err ]]; then
        echo "FAIL $name (exit $rc, expected rejection on stdout only)" >&2
        cat "$name.out" "$name.err" >&2
        exit 1
    fi
}

cat >frame.cf <<'CF'
class Task:
    pc: int
class Box<T>:
    value: T
async def job(mut task: Task) -> int:
    let item = 1
    let owner = Box(value=item)
    let view = &owner
    await 0
    return view.value
CF
reject frame frame.cf --diagnostics=json
reject text scope.cf
cat >text.expected <<'TEXT'
front end: 1 scope errors, 0 type findings, 0 ownership findings, 0 parse errors
scope.cf:2: scope error E200
  |     return missing
  |            ^ column 12
  help: undefined name. Check the spelling, declaration and imports.
TEXT
diff -u text.expected text.out
echo 'PASS default text'

for name in parse scope type ownership aliases escaped; do
    file=$name.cf
    if [[ $name == escaped ]]; then file=$escaped; fi
    reject "$name" "$file" --diagnostics=json
done

reject incremental parse.cf --incremental cache --function-units --diagnostics=json
cmp parse.out incremental.out
printf 'class Box:\n    value: int\n' >red.cf
cp red.cf blue.cf
printf 'from red import Box as Red\nfrom blue import Box as Blue\ndef f(take x: Red) -> Blue:\n    return x\ndef main() -> int:\n    return 0\n' >types.cf
reject named types.cf --diagnostics=json
reject text_type type.cf
reject text_move ownership.cf
grep -F 'note: expected int, found str' text_type.out
grep -F 'ownership.cf:3: note: value moved here' text_move.out
printf 'def main() -> int:\n    return 1 +' >eof.cf
printf 'def main() -> int:\r\n    return 1 +\r\n' >crlf.cf
printf 'def main() -> int:\n    return (2 + 3' >open.cf
for name in eof crlf open; do
    reject "$name" "$name.cf" --diagnostics=json
done
node - "$escaped" <<'JS'
const assert = require('node:assert/strict')
const { readFileSync } = require('node:fs')

for (const [name, line, column] of [['eof', 2, 15], ['crlf', 3, 1], ['open', 2, 12]]) {
    const diagnostics = readFileSync(name + '.out', 'utf8').trimEnd().split('\n').map(JSON.parse)
    assert.equal(diagnostics.length, name === 'open' ? 2 : 1)
    for (const d of diagnostics) {
        assert.deepEqual([d.file, d.category, d.line, d.column], [name + '.cf', 'parse', line, column])
        if (name === 'open') assert.equal(d.help, "expected ')' to close '('.")
    }
}

function check(name, category, code, line, columns, file = name + '.cf') {
    const raw = readFileSync(name + '.out', 'utf8')
    assert.ok(raw.endsWith('\n'), name + ': missing NDJSON newline')
    const rows = raw.split(/\r?\n/).slice(0, -1)
    assert.equal(rows.length, columns.length, name + ': diagnostic count')
    const found = []
    for (const row of rows) {
        const d = JSON.parse(row)
        const context = name + ': ' + row
        assert.equal(d.file, file, context)
        assert.equal(d.line, line, context)
        found.push(d.column)
        assert.equal(d.code, code, context)
        assert.equal(d.category, category.split(' ')[0], context)
        for (const key of ['message', 'help']) {
            assert.ok(typeof d[key] === 'string' && d[key].trim().length > 0, context)
        }
        for (const key of ['expected', 'actual']) {
            assert.ok(d[key] === null || typeof d[key] === 'string', context)
        }
        if (code === 100) {
            assert.equal(d.expected, 'int', context)
            assert.equal(d.actual, 'str', context)
        }
        const p = d.origin
        if (code === 300) {
            assert.deepEqual(p, {file, line: 3, column: 18}, context)
        } else {
            assert.equal(p, null, context)
        }
        if (p !== null) {
            assert.ok(p && typeof p.file === 'string' && p.file.length > 0, context)
            for (const n of [p.line, p.column]) {
                assert.ok(Number.isSafeInteger(n) && n > 0, context)
            }
        }
    }
    assert.deepEqual(found.sort((a, b) => a - b), columns, name + ': original columns')
    console.log('PASS ' + name)
}

check('parse', 'parse error', 3, 1, [18])
check('frame', 'parse error', 17, 7, [9])
check('scope', 'scope error', 200, 2, [12])
check('type', 'type finding', 100, 2, [12])
check('ownership', 'ownership finding', 300, 4, [16])
check('aliases', 'scope error', 200, 4, [24])
check('escaped', 'scope error', 200, 2, [12, 22], process.argv[2])
const named = JSON.parse(readFileSync('named.out', 'utf8'))
assert.equal(named.expected, './blue.cf::Box')
assert.equal(named.actual, './red.cf::Box')
JS
