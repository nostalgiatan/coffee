// node test_import_json.mjs COMPILER SCRATCH
import assert from 'node:assert/strict'
import { spawnSync } from 'node:child_process'
import { existsSync, mkdtempSync, writeFileSync } from 'node:fs'
import { join, resolve } from 'node:path'

const compiler = resolve(process.argv[2])
const cwd = mkdtempSync(join(resolve(process.argv[3]), 'import-json-'))
const write = (name, source) => writeFileSync(join(cwd, name), source)
const value = 'def value() -> int:\n    return 1\n'
for (const name of ['left', 'right']) {
    write(name + '.cf', value)
    write(name + 'abi.cf', 'c ' + value)
}
write('mid.cf', 'from left import value\n')
write('nested.cf', '# dependency\nfrom ghost import foo of c\n')

function reject(source, locations, entry = 'entry.cf') {
    write(entry, source)
    const rows = locations.map(([line, message, file = entry]) => ({
        file, line, column: 1, category: 'import', code: 600, message,
        help: 'Check the module name, dependencies and include paths.',
        expected: '', actual: '', origin: null
    }))
    for (const json of [false, true]) {
        const args = [entry, '-j', '1', '-o', 'app']
        if (json) args.push('--diagnostics=json')
        const result = spawnSync(compiler, args, { cwd, encoding: 'utf8' })
        assert.ifError(result.error)
        assert.equal(result.status, 1, source + result.stderr)
        assert.equal(result.stderr, '')
        assert.ok(!existsSync(join(cwd, 'app')))
        assert.ok(result.stdout.endsWith('\n'))
        if (json) {
            assert.deepEqual(result.stdout.slice(0, -1).split('\n').map(s => JSON.parse(s)), rows)
        } else {
            assert.equal(result.stdout, rows.map(d => `${d.file}:${d.line}: error: ${d.message}\n`).join(''))
        }
    }
    console.log('PASS', rows.map(d => d.message).join(' / '))
}

const missing = 'no ghost.cfc next to the program, in lib/ or in an -I directory'
reject('from unknownmodule import a\nfrom ghost import foo of c\n',
    [[1, "module 'unknownmodule' not found"], [2, missing]])
reject('import nested as n\n', [[2, missing, './nested.cf']])
reject('import left\n', [[1, "expected 'from module import name [as alias], ...', 'from module import *', 'import module as alias' or 'from library import name of c'"]])
reject('from mid import value\n', [[1, "module './mid.cf' has no declaration 'value'"]])
reject('import left as l\ndef main() -> int:\n    return l.absent()\n',
    [[3, "module './left.cf' has no declaration 'absent'"]])
const quoted = 'a "quoted" \\file.cf'
for (const member of ['value', '*']) {
    reject(`from left import ${member}\nfrom right import ${member}\n`,
        [[2, `conflicting binding 'value' (also at ${quoted}:1), use distinct aliases`]], quoted)
}
reject('import left as l\nimport right as r\ndef main() -> int:\n    return value()\n',
    [[4, "ambiguous name 'value', use a module alias"]])
reject('import leftabi as a\nimport rightabi as b\n',
    [[1, "conflicting C export 'value'", './rightabi.cf']])
reject('import leftabi as a\n' + value, [[2, "name 'value' conflicts with a C export"]])
