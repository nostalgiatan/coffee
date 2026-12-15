'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const grammar = require(require('./package.json').contributes.grammars[0].path);

// Exercise the grammar's actual rule order for single lines of Coffee code.
// TextMate's begin/end regions (strings and comments) need a separate engine.
function expand(patterns) {
  return patterns.flatMap(rule => {
    if (rule.include) return expand([grammar.repository[rule.include.slice(1)]]);
    if (rule.patterns && !rule.begin) return expand(rule.patterns);
    return rule.match ? [{ ...rule, regex: new RegExp(rule.match, 'y') }] : [];
  });
}
const rules = expand(grammar.patterns);

function tokens(line) {
  const result = [];
  for (let i = 0; i < line.length;) {
    let match;
    for (const rule of rules) {
      rule.regex.lastIndex = i;
      match = rule.regex.exec(line);
      if (!match) continue;
      assert.ok(match[0].length);
      const add = (word, name) => result.push([word, name.replace(/\.coffee-lang$/, '')]);
      if (rule.name && !rule.captures) add(match[0], rule.name);
      for (const [index, capture] of Object.entries(rule.captures || {})) {
        if (index !== '0' && match[index]) add(match[index], capture.name);
      }
      break;
    }
    i += match ? match[0].length : 1;
  }
  return result;
}

function check(line, expected) {
  const actual = tokens(line);
  for (const [word, scope] of Object.entries(expected)) {
    assert.deepEqual(actual.find(pair => pair[0] === word), [word, scope], line);
  }
}

test('async declarations, compile-time selection and match arms', () => {
  check('async def later(mut task: Task) -> int:', {
    async: 'keyword.other', later: 'entity.name.function', mut: 'storage.modifier'
  });
  check('when build.test:', { when: 'keyword.control' });
  check('_ -> await delay(10)', { '->': 'keyword.operator.arrow', await: 'keyword.control' });
  check('E.A(n) | E.B(n) -> result = n', {
    '|': 'keyword.operator.bitwise', '=': 'keyword.operator.assignment'
  });
  // Token coverage only, independent of parser acceptance.
  check('let result = match value:', { '=': 'keyword.operator.assignment', match: 'keyword.control' });
  assert.deepEqual(tokens('async_fn awaited whenever rematch taken cloned raises_count'), []);
});

test('ownership, declarations and sized types take precedence over conversions', () => {
  check('def save(take data: buf<u8>, ref: &mut str) -> float(8):', {
    take: 'storage.modifier', buf: 'storage.type', u8: 'storage.type',
    '&': 'keyword.operator.borrow', mut: 'storage.modifier', 'float(8)': 'storage.type'
  });
  check('let copy = clone data', { clone: 'keyword.operator.ownership' });
  check('del copy', { del: 'keyword.other' });
  check('interface Reader:', { Reader: 'entity.name.type' });
  check('let n: int(4)+ = sizeof(int(1)-)', {
    'int(4)+': 'storage.type', 'int(1)-': 'storage.type', sizeof: 'support.function.builtin'
  });
  check('let x: float(4) = float(4)', { 'float(4)': 'storage.type', float: 'support.function.builtin' });
  check('from libc import puts of c', { c: 'storage.modifier' });
  assert.deepEqual(tokens('c'), []);
});

test('error annotations, handlers and propagation', () => {
  check('  @catch(fallback) # handler', { '@catch': 'keyword.control', fallback: 'entity.name.function' });
  check('def load() -> int raises Missing:', { raises: 'keyword.control', Missing: 'entity.name.type' });
  check('except IOError as err:', { except: 'keyword.control', IOError: 'entity.name.type', as: 'keyword.other' });
  check('raise Error()', { raise: 'keyword.control', Error: 'storage.type' });
  check('try:', { try: 'keyword.control' });
  check('with File.open(path)? as file:', { with: 'keyword.control', '?': 'keyword.control' });
});

test('multi-character operators stay intact', () => {
  for (const op of ['+=', '-=', '*=', '/=', '//=', '%=']) {
    assert.deepEqual(tokens('x ' + op + ' y'), [[op, 'keyword.operator.assignment']]);
  }
  check('0..n // 2 == x', {
    '..': 'keyword.operator.range', '//': 'keyword.operator.arithmetic', '==': 'keyword.operator.comparison'
  });
});
