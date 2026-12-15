'use strict';

const { lstat } = require('fs/promises');
const path = require('path');

const actions = ['check', 'run', 'test', 'formatCheck'];

async function fileInfo(file) {
  try {
    return await lstat(file);
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }
}

// Walk only the active file's ancestry. Stop at directory links so the
// workspace boundary also holds for a file opened through a symlink.
async function projectFor(folder, file) {
  if (folder?.uri.scheme !== 'file') return;
  const root = folder.uri.fsPath;
  const relative = file ? path.relative(root, path.dirname(file)) : '';
  const parts = relative ? relative.split(path.sep) : [];
  if (path.isAbsolute(relative) || parts.includes('..')) return;

  let cwd = root;
  let project;
  for (const part of ['', ...parts]) {
    cwd = path.join(cwd, part);
    if (part && !(await fileInfo(cwd))?.isDirectory()) return;
    const manifest = await fileInfo(path.join(cwd, 'coffee.toml'));
    if (manifest && !manifest.isFile()) return;
    if (manifest) project = { folder, cwd };
  }
  // VS Code expands task variables even for process executions.
  if (!project || project.cwd.includes('${')) return;
  project.nested = path.relative(root, project.cwd).split(path.sep).join('/');
  if (file?.endsWith('.cf') && (await fileInfo(file))?.isFile()) {
    const source = path.relative(project.cwd, file).split(path.sep).join('/');
    if (!source.includes('${')) project.source = './' + source;
  }
  return project;
}

function makeTask(vscode, project, action, definition) {
  const { folder, cwd, source, nested } = project;
  const format = action === 'formatCheck';
  if (format && !source) return;
  const args = format ? ['fmt', '--check', source] : [action, '-j', '1'];
  const name = (format ? 'fmt --check ' + source : action) + (nested ? ' (' + nested + ')' : '');
  const task = new vscode.Task(
    definition ?? { type: 'coffee', action, ...(nested && { project: nested }) },
    folder, name, 'Coffee',
    new vscode.ProcessExecution('tea', args, { cwd }),
    [nested ? '$coffee-nested' : '$coffee']
  );
  if (action === 'check') task.group = vscode.TaskGroup.Build;
  if (action === 'test') task.group = vscode.TaskGroup.Test;
  return task;
}

function activate(context, vscode = require('vscode')) {
  const { workspace, window, tasks, commands } = vscode;

  function activeProject() {
    const uri = window.activeTextEditor?.document.uri;
    if (workspace.isTrusted && uri?.scheme === 'file') {
      return projectFor(workspace.getWorkspaceFolder(uri), uri.fsPath);
    }
  }

  async function projects() {
    if (!workspace.isTrusted) return [];
    const active = await activeProject();
    const result = active ? [active] : [];
    for (const folder of workspace.workspaceFolders ?? []) {
      if (folder.uri.fsPath === active?.cwd) continue;
      const project = await projectFor(folder);
      if (project) result.push(project);
    }
    return result;
  }

  async function run(action) {
    if (!workspace.isTrusted) return;
    let project;
    if (window.activeTextEditor) {
      project = await activeProject();
    } else {
      const roots = await projects();
      if (roots.length === 1) project = roots[0];
    }
    if (!project) {
      return window.showWarningMessage('Open a file in a local coffee.toml project or select a project via Tasks: Run Task.');
    }
    const task = makeTask(vscode, project, action);
    if (!task) return window.showWarningMessage('Open a saved .cf file to check formatting.');
    if (workspace.isTrusted) return tasks.executeTask(task);
  }

  function register() {
    for (const action of actions) {
      context.subscriptions.push(commands.registerCommand('coffee.' + action, () => run(action)));
    }
    // A named matcher normally interprets relative files from the workspace
    // folder. Nested projects need the manifest directory instead.
    context.subscriptions.push(commands.registerCommand('coffee.projectDirectory',
      async () => (await activeProject())?.cwd));
    context.subscriptions.push(tasks.registerTaskProvider('coffee', {
      async provideTasks() {
        const result = [];
        for (const project of await projects()) {
          for (const action of actions) {
            const task = makeTask(vscode, project, action);
            if (task) result.push(task);
          }
        }
        return result;
      },
      async resolveTask(task) {
        const def = task.definition;
        if (!workspace.isTrusted || def.type !== 'coffee' || !actions.includes(def.action)) return;
        if (task.scope?.uri?.scheme !== 'file') return;
        // Match discovered projects only. Never take a cwd or argv from tasks.json.
        for (const project of await projects()) {
          if (project.folder.uri.fsPath === task.scope.uri.fsPath && project.nested === (def.project ?? '')) {
            return makeTask(vscode, project, def.action, def);
          }
        }
      }
    }));
  }

  if (workspace.isTrusted) register();
  else context.subscriptions.push(workspace.onDidGrantWorkspaceTrust(register));
}

module.exports = { activate };
