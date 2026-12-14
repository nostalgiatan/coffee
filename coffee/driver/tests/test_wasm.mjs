// node coffee/driver/tests/test_wasm.mjs path/to/coffee2 path/to/work
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { closeSync, openSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [, , compiler, work] = process.argv;
assert(compiler && work, 'expected compiler and work directory paths');
mkdirSync(work, { recursive: true });
const cwd = mkdtempSync(join(resolve(work), 'wasm-'));

// Inspect the memory section too. An unexported memory is still a cost.
function sections(bytes) {
  const ids = [];
  let pos = 8;
  while (pos < bytes.length) {
    ids.push(bytes[pos++]);
    let length = 0, scale = 1;
    do {
      length += (bytes[pos] & 127) * scale;
      scale *= 128;
    } while (bytes[pos++] & 128);
    pos += length;
  }
  assert.equal(pos, bytes.length);
  return ids;
}

function compile(name, source, level, reject, { host = {}, memory = false } = {}) {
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
  assert.deepEqual(WebAssembly.Module.imports(mod), Object.keys(host).map(name =>
    ({ module: 'wasm_host', name, kind: 'function' })));
  assert.equal(sections(bytes).includes(5), memory);
  if (Object.keys(host).length) {
    assert.throws(() => new WebAssembly.Instance(mod, { wasm_host: {} }), WebAssembly.LinkError);
  }
  const e = new WebAssembly.Instance(mod, { wasm_host: host }).exports;
  assert.equal(e.memory instanceof WebAssembly.Memory, memory);
  return e;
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

const text = String.raw`
def length() -> int:
    return len("A\0é\xff")

def empty() -> int:
    return len("")

def read_at(i: int) -> int:
    return int("A\0é\xff"[i])

def joined(i: int) -> int:
    let s = "hé" + "llo"
    return 1000 * len(s) + int(s[i])

def local(i: int) -> int:
    let s = "世界"
    return int(s[i])

def sized(n: int) -> int:
    let s = str_alloc(n)
    return len(s)

def written(n: int) -> int:
    let s = str_alloc(3)
    str_put(s, 2, n)
    return int(s[2])
`;

const buffers = `
def fresh(n: int, i: int, v: int) -> int:
    let a = new_buf(int, n)
    let old = a[i]
    a[i] = v
    return old * 2 + a[i]

def nested(n: int) -> int:
    let b = new_buf(u8, 8)
    b[0] = u8(n)
    let result = 0
    if n > 0:
        result = nested(n - 1)
    return result + int(b[0])

def loop(n: int) -> int:
    let s = 0
    for i in 0..n:
        let a = new_buf(int, 5000)
        a[0] = i
        s += a[0]
    return s

def resize(n: int) -> int:
    let a = new_buf(int, n)
    a[0] = n
    a = buf_resize(a, n + 1)
    return a[0] + a[n]
`;

const hostSource = `
from wasm_host import mix as combine, answer of c

def step(n: int) -> int:
    return combine(n, len("é"))

def repeat(n: int) -> int:
    if n == 0:
        return answer()
    return step(repeat(n - 1))
`;
const host = { mix: (a, b) => a * 3n - b, answer: () => 42n };
const declarations = join(cwd, 'wasm_host.cfc');
writeFileSync(declarations, `c def answer() -> int:
c def mix(a: int, b: int) -> int:
c def other() -> int:
`);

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

  const s = compile('text' + level, text, level, null, { memory: true });
  assert.equal(s.length(), 5n);
  assert.equal(s.empty(), 0n);
  const expected = [65, 0, 195, 169, 255];
  assert.deepEqual(expected.map((_, i) => Number(s.read_at(BigInt(i)))), expected);
  for (const bad of [-1n, 5n, 1n << 32n]) {
    assert.throws(() => s.read_at(bad), WebAssembly.RuntimeError);
  }
  assert.equal(s.joined(3n), 6108n);
  assert.equal(s.local(0n), 228n);
  assert.throws(() => s.local(6n), WebAssembly.RuntimeError);
  assert.equal(s.sized(0n), 0n);
  assert.equal(s.written(255n), 255n);
  assert.throws(() => s.sized(-1n), WebAssembly.RuntimeError);
  const data = Buffer.from(s.memory.buffer);
  const start = data.indexOf(Buffer.from(expected));
  assert(start >= 8);
  assert.equal(data.readBigUInt64LE(start - 8), 5n);
  assert.equal(data[start + 5], 0);

  const b = compile('buffers' + level, buffers, level, null, { memory: true });
  assert.equal(b.nested(20n), 210n);
  assert.equal(b.loop(100n), 4950n);
  assert.equal(b.resize(100n), 100n);
  assert.equal(b.memory.buffer.byteLength, 65536);
  for (let j = 1n; j <= 5n; ++j) {
    assert.equal(b.fresh(10000n, 9999n, j), j);
    assert.throws(() => b.fresh(10000n, 10000n, j), WebAssembly.RuntimeError);
  }
  assert.equal(b.memory.buffer.byteLength, 2 * 65536);
  for (const bad of [-1n, 0n, 1n << 29n, 1n << 62n]) {
    assert.throws(() => b.fresh(bad, 0n, 0n), WebAssembly.RuntimeError);
  }

  const h = compile('host' + level, hostSource, level, null, { host, memory: true });
  assert.equal(h.step(-9007199254740993n), -27021597764222981n);
  assert.equal(h.repeat(3n), 1108n);
}
const onlyHost = compile('host-only', 'from wasm_host import answer of c\n' +
  'def main() -> int:\n    return answer()\n', '-O0', null, { host: { answer: host.answer } });
assert.equal(onlyHost.main(), 42n);
const pages = compile('pages', 'def main() -> int:\n    return len("' + 'x'.repeat(65536) +
  '") + int("Z"[0])\n', '-O0', null, { memory: true });
assert.equal(pages.memory.buffer.byteLength, 2 * 65536);
assert.equal(pages.main(), 65626n);

// Force multi-byte vector lengths, call indices, body sizes and local indices.
const many = Array.from({ length: 130 }, (_, i) =>
  `def add${i}(x: int) -> int:\n    return x + ${i}\n`).join('\n');
const steps = '    x = add129(x)\n'.repeat(130);
const large = compile('large', many + '\ndef main() -> int:\n    let x = 0\n' +
  steps + '    return x\n', '-O0');
assert.equal(large.main(), 130n * 129n);

const shadow = compile('shadow', `
def malloc(n: int) -> int:
    return n + 1

def main() -> int:
    return malloc(3)
`, '-O0');
assert.equal(shadow.main(), 4n);

compile('raw-read', 'def bad(n: int) -> int:\n    return peek64(n)\n',
  '-O0', /unsupported wasm operation/);
compile('raw-write', 'def bad(n: int) -> int:\n    poke8(n, 1)\n    return 0\n',
  '-O0', /unsupported wasm operation/);
compile('float', 'def bad(x: float) -> int:\n    return int(x)\n', '-O0', /wasm requires int parameters/);
compile('host', 'from libc import getpid of c\ndef main() -> int:\n    return getpid()\n',
  '-O0', /unsupported wasm operation/);
compile('global', 'let count = 4\ndef next(v: int) -> int:\n    return v + count\n',
  '-O0', /wasm requires functions and no global data/);
compile('implicit', 'def bad() -> int:\n    return getpid()\n', '-O0', /unsupported wasm operation/);
compile('implicit-malloc', 'def bad(n: int) -> int:\n    return int(malloc(n))\n',
  '-O0', /unsupported wasm operation/);
compile('undeclared-import', 'from wasm_host import answer of c\ndef bad() -> int:\n    return other()\n',
  '-O0', /unsupported wasm operation/);
compile('memory-name', 'def memory() -> int:\n    return len("s")\n',
  '-O0', /linear memory requires/);
compile('heap', 'def bad(n: int) -> int:\n    let a = new_buf(float, n)\n    return int(a[0])\n',
  '-O0', /unsupported wasm operation/);
writeFileSync(join(cwd, 'custom.cfc'), 'c def other() -> int:\n');
compile('other-host', 'from custom import other of c\ndef bad() -> int:\n    return other()\n',
  '-O0', /unsupported wasm operation/);
writeFileSync(declarations, 'c def getpid() -> int:\n');
compile('reserved', 'from wasm_host import getpid of c\ndef bad() -> int:\n    return getpid()\n',
  '-O0', /unsupported wasm operation/);
for (const [name, signature] of [
  ['narrow', 'c def invalid(x: int) -> int(4)+:'],
  ['unsigned', 'c def invalid(x: u64) -> int:'],
  ['variadic', 'c def invalid(x: int, args: object) -> int:'],
  ['body', 'c def invalid(x: int) -> int:\n    return x'],
  ['duplicate', 'c def invalid(x: int) -> int:\nc def invalid(x: int) -> int:'],
]) {
  writeFileSync(declarations, signature + '\n');
  compile(name, 'from wasm_host import invalid of c\ndef bad() -> int:\n    return invalid(1)\n',
    '-O0', /unsupported wasm operation/);
}
// Cross the single-byte boundary in both the host and definition indices.
const symbols = Array.from({ length: 130 }, (_, i) => 'host' + i);
writeFileSync(declarations, symbols.map(s => `c def ${s}() -> int:\n`).join(''));
const callbacks = Object.fromEntries(symbols.map((s, i) => [s, () => BigInt(i)]));
const imported = compile('many-imports', `from wasm_host import ${symbols.join(', ')} of c
def sum_all() -> int:
    let counter = 0
${symbols.map(s => `    counter += ${s}()`).join('\n')}
    return counter

def main() -> int:
    return sum_all()
`, '-O0', null, { host: callbacks });
assert.equal(imported.main(), 130n * 129n / 2n);

console.log('Standalone Wasm passed (-O0 through -O3, integers, memory, host imports, rejections)');
