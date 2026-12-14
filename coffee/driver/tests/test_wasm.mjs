// node coffee/driver/tests/test_wasm.mjs path/to/coffee2 path/to/work
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { closeSync, openSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [, , compiler, work] = process.argv;
assert(compiler && work, 'expected compiler and work directory paths');
mkdirSync(work, { recursive: true });
const cwd = mkdtempSync(join(resolve(work), 'wasm-'));

function compile(name, source, level, reject) {
  const input = join(cwd, name + '.cf');
  const output = join(cwd, name + '.wasm');
  writeFileSync(input, source);
  const path = join(cwd, name + '.log');
  const fd = openSync(path, 'w');
  let result;
  try {
    result = spawnSync(resolve(compiler),
      [input, '-j', '1', '--target=wasm32-none', level, '-o', output],
      { cwd, stdio: ['ignore', fd, fd], env: { ...process.env, TMPDIR: cwd, TMP: cwd, TEMP: cwd } });
  } finally {
    closeSync(fd);
  }
  if (result.error) throw result.error;
  const log = readFileSync(path, 'utf8');
  assert.equal(result.signal, null, log);
  if (reject) {
    assert.notEqual(result.status, 0, log);
    assert.match(log, reject);
    assert(!existsSync(output));
    return;
  }
  assert.equal(result.status, 0, log);
  const bytes = readFileSync(output);
  assert(WebAssembly.validate(bytes));
  const mod = new WebAssembly.Module(bytes);
  assert.deepEqual(WebAssembly.Module.imports(mod), []);
  return new WebAssembly.Instance(mod).exports;
}

const source = `
c def twice(x: int) -> int:
    return x * 2

def total(n: int) -> int:
    let i = 0
    let s = 0
    while i < n:
        s += twice(i)
        i += 1
    return s

def rotate(x: int, y: int, n: int) -> int:
    let a = x
    let b = y
    let i = 0
    while i < n:
        let old = a
        a = b
        b = old
        i += 1
    return a - b

def fact(n: int) -> int:
    if n <= 1:
        return 1
    return n * fact(n - 1)

def wide(x: int) -> int:
    return (x ^ 9223372036854775807) + (-9007199254740993)

def bits(x: int, y: int) -> int:
    return ((x << y) | 3) ^ (x >> y)

def quotient(x: int, y: int) -> int:
    return x // y

def byte_value(x: int) -> int:
    return int(u8(x))

def choose(a: int, b: int) -> int:
    if (a != 0 and b >= 2) or a == b:
        return -a
    return b % 3

def mask(x: int) -> int:
    return int(i8(x))

def difference(x: int, y: int) -> int:
    if u64(x) > u64(y):
        return 1
    return 0
`;

for (const level of ['-O0', '-O1', '-O2', '-O3']) {
  const e = compile('positive' + level, source, level);
  assert.equal(e.twice(1n << 62n), -(1n << 63n));
  assert.equal(e.total(100n), 9900n);
  assert.equal(e.total(-1n), 0n);
  assert.equal(e.rotate(7n, 13n, 9n), 6n);
  assert.equal(e.rotate(7n, 13n, 10n), -6n);
  assert.equal(e.fact(20n), 2432902008176640000n);
  assert.equal(e.wide(0n), 9223372036854775807n - 9007199254740993n);
  assert.equal(e.bits(-33n, 3n), ((-33n << 3n) | 3n) ^ (-33n >> 3n));
  assert.equal(e.quotient(23n, 5n), 4n);
  assert.throws(() => e.quotient(1n, 0n), WebAssembly.RuntimeError);
  assert.equal(e.byte_value(-1n), 255n);
  assert.equal(e.mask(255n), -1n);
  assert.equal(e.choose(7n, 4n), -7n);
  assert.equal(e.choose(0n, 4n), 1n);
  assert.equal(e.choose(1n, 1n), -1n);
  assert.equal(e.difference(-1n, 2n), 1n);
  assert.equal(e.difference(2n, -1n), 0n);
}
// Force multi-byte vector lengths, call indices, body sizes and local indices.
const many = Array.from({ length: 130 }, (_, i) =>
  `def add${i}(x: int) -> int:\n    return x + ${i}\n`).join('\n');
const steps = '    x = add129(x)\n'.repeat(130);
const large = compile('large', many + '\ndef main() -> int:\n    let x = 0\n' +
  steps + '    return x\n', '-O0');
assert.equal(large.main(), 130n * 129n);

compile('float', 'def bad(x: float) -> int:\n    return int(x)\n', '-O0', /wasm requires int parameters/);
compile('heap', 'def bad(n: int) -> int:\n    let a = new_buf(int, n)\n    return a[0]\n',
  '-O0', /unsupported wasm operation/);
compile('host', 'from libc import getpid of c\ndef main() -> int:\n    return getpid()\n',
  '-O0', /unsupported wasm operation/);
compile('global', 'let count = 4\ndef next(v: int) -> int:\n    return v + count\n',
  '-O0', /wasm requires functions and no global data/);
console.log('Standalone Wasm passed (-O0 through -O3, no imports, four rejection cases)');
