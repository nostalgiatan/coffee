'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const manifest = require('./package.json');
const { activate } = require(manifest.main);

function fixture(t, isTrusted = true) {
  const base = fs.mkdtempSync(path.join(process.env.TMPDIR || __dirname, 'coffee editor '));
  t.after(() => fs.rmSync(base, { recursive: true, force: true }));
  function file(name) {
    const target = path.join(base, name);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, '');
    return target;
  }
  const roots = ['one', 'two words'].map(name => ({
    name, uri: { scheme: 'file', fsPath: path.dirname(file(name + '/coffee.toml')) }
  }));
  const calls = new Map();
  const executed = [];
  const warnings = [];
  const workspace = {
    isTrusted, workspaceFolders: roots,
    getWorkspaceFolder: uri => roots.find(r => uri.fsPath.startsWith(r.uri.fsPath + path.sep)),
    onDidGrantWorkspaceTrust(fn) { this.grant = fn; }
  };
  const window = { showWarningMessage: message => warnings.push(message) };
  const tasks = {
    registerTaskProvider(type, provider) {
      assert.equal(type, 'coffee');
      this.provider = provider;
    },
    executeTask: task => executed.push(task)
  };
  activate({ subscriptions: [] }, {
    workspace, window, tasks,
    commands: { registerCommand: (name, fn) => calls.set(name, fn) },
    TaskGroup: { Build: 'build', Test: 'test' },
    Task: class {
      constructor(definition, scope, name, source, execution, problemMatchers) {
        Object.assign(this, { definition, scope, name, source, execution, problemMatchers });
      }
    },
    ProcessExecution: class {
      constructor(process, args, options) { Object.assign(this, { process, args, options }); }
    }
  });
  function open(fsPath, scheme = 'file') {
    window.activeTextEditor = { document: { uri: { scheme, fsPath } } };
  }
  return { roots, workspace, tasks, calls, executed, warnings, file, open };
}

test('highlighting survives Restricted Mode, task registration waits for trust', async t => {
  const f = fixture(t, false);
  assert.deepEqual(manifest.contributes.languages[0].extensions, ['.cf', '.cfc']);
  assert.equal(require(manifest.contributes.grammars[0].path).scopeName, 'source.coffee-lang');
  assert.equal(manifest.capabilities.untrustedWorkspaces.supported, 'limited');
  assert.equal(f.calls.size, 0);
  assert.equal(f.tasks.provider, undefined);
  f.workspace.isTrusted = true;
  f.workspace.grant();
  for (const { command, enablement } of manifest.contributes.commands) {
    assert.match(enablement, /isWorkspaceTrusted/);
    assert.ok(f.calls.has(command));
  }
  f.workspace.isTrusted = false;
  f.open(f.file('one/a.cf'));
  await f.calls.get('coffee.run')();
  assert.deepEqual(await f.tasks.provider.provideTasks(), []);
  assert.equal(f.executed.length, 0);
});

test('commands use one process per task, scoped to the active root with literal argv', async t => {
  const f = fixture(t);
  f.open(f.file('two words/src/-a & b.cf'));
  for (const { command } of manifest.contributes.commands) await f.calls.get(command)();
  assert.deepEqual(f.executed.map(task => task.execution.args), [
    ['check', '-j', '1'], ['run', '-j', '1'], ['test', '-j', '1'],
    ['fmt', '--check', './src/-a & b.cf']
  ]);
  for (const task of f.executed) {
    assert.equal(task.scope, f.roots[1]);
    assert.equal(task.execution.process, 'tea');
    assert.equal(task.execution.options.cwd, f.roots[1].uri.fsPath);
    assert.deepEqual(task.problemMatchers, ['$coffee']);
  }
  const list = await f.tasks.provider.provideTasks();
  assert.equal(list.length, 7);
  assert.equal(list.filter(task => task.group === 'test').length, 2);
  assert.equal(list.filter(task => task.group === 'build').length, 2);
  assert.equal(f.executed.length, 4);
});

test('the nearest manifest anchors execution, matcher and restored tasks', async t => {
  const f = fixture(t);
  const cwd = path.dirname(f.file('two words/sub app/coffee.toml'));
  f.open(f.file('two words/sub app/src/main.cf'));
  await f.calls.get('coffee.check')();
  const [task] = f.executed;
  assert.equal(task.execution.options.cwd, cwd);
  assert.equal(task.definition.project, 'sub app');
  assert.deepEqual(task.problemMatchers, ['$coffee-nested']);
  assert.equal(await f.calls.get('coffee.projectDirectory')(), cwd);
  const available = await f.tasks.provider.provideTasks();
  assert.equal(available.length, 10);
  const format = available.find(item => item.definition.action === 'formatCheck');
  assert.deepEqual(format.execution.args, ['fmt', '--check', './src/main.cf']);
  const resolve = definition => f.tasks.provider.resolveTask({ scope: task.scope, definition });
  const restored = await resolve(task.definition);
  assert.equal(restored.definition, task.definition);
  assert.deepEqual(restored.execution, task.execution);
  assert.equal(await resolve({ ...task.definition, action: 'build' }), undefined);
  assert.equal(await resolve({ ...task.definition, project: '../one' }), undefined);
  f.open(f.file('one/lib.cfc'));
  assert.equal(await resolve(task.definition), undefined);
  assert.equal((await resolve({ type: 'coffee', action: 'run' })).execution.options.cwd, f.roots[1].uri.fsPath);
});

test('no implicit first root, outside files, variable substitution or formatting declarations', async t => {
  const f = fixture(t);
  const run = f.calls.get('coffee.run');
  await run();
  f.open(f.file('outside.cf'));
  await run();
  f.open(f.file('one/x.cf'), 'untitled');
  await run();
  for (const name of ['one/lib.cfc', 'one/${workspaceFolder}.cf']) {
    f.open(f.file(name));
    await f.calls.get('coffee.formatCheck')();
  }
  assert.equal(f.warnings.length, 5);
  assert.equal(f.executed.length, 0);
  assert.equal((await f.tasks.provider.provideTasks()).length, 6);
});

test('a single root works without an editor and is rechecked on each request', async t => {
  const f = fixture(t);
  f.roots.pop();
  await f.calls.get('coffee.test')();
  assert.equal(f.executed[0].scope, f.roots[0]);
  fs.unlinkSync(path.join(f.roots[0].uri.fsPath, 'coffee.toml'));
  assert.deepEqual(await f.tasks.provider.provideTasks(), []);
  assert.equal(await f.tasks.provider.resolveTask(f.executed[0]), undefined);
});

test('a parent manifest outside the workspace and linked subdirectories are ignored', async t => {
  const f = fixture(t);
  f.file('coffee.toml');
  fs.unlinkSync(path.join(f.roots[0].uri.fsPath, 'coffee.toml'));
  f.file('elsewhere/coffee.toml');
  const other = f.file('elsewhere/entry.cf');
  const link = path.join(f.roots[0].uri.fsPath, 'linked');
  fs.symlinkSync(path.dirname(other), link, 'junction');
  for (const file of [f.file('one/a.cf'), path.join(link, 'entry.cf')]) {
    f.open(file);
    await f.calls.get('coffee.run')();
  }
  assert.equal(f.executed.length, 0);
});

test('matcher captures compiler headers with spaces and drive letters, ignores notes and summaries', () => {
  const [matcher, nested] = manifest.contributes.problemMatchers;
  assert.deepEqual(matcher.fileLocation, ['autoDetect', '${workspaceFolder}']);
  assert.equal(nested.base, '$' + matcher.name);
  assert.deepEqual(nested.fileLocation, ['autoDetect', '${command:coffee.projectDirectory}']);
  const p = matcher.pattern;
  const regex = new RegExp(p.regexp);
  for (const [file, message] of [
    ['src/broken.cf', 'parse error 3'],
    ['src/main.cf', 'scope error E200'],
    ['../lib with spaces/value.cf', 'type finding E100'],
    ['C:\\app one\\src\\entry.cf', 'ownership finding E301']
  ]) {
    const match = regex.exec(file + ':12: ' + message);
    assert.equal(match[p.file], file);
    assert.equal(match[p.line], '12');
    assert.equal(match[p.code], message.split(' ').pop());
    assert.equal(match[p.message], message);
  }
  const missing = regex.exec("src/main.cf:1: error: module 'missed' not found");
  assert.equal(missing[p.file], 'src/main.cf');
  assert.equal(missing[p.line], '1');
  assert.equal(missing[p.message], "error: module 'missed' not found");
  assert.equal(missing[p.code], undefined);
  for (const text of ['  | ^ column 12', 'src/x.cf:1: note: value moved here', 'front end: 1 scope errors', 'scope error E200 at line 2']) {
    assert.doesNotMatch(text, regex);
  }
});
