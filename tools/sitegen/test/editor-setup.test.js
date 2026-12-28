import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { evaluateChangeSet } from '../src/validate/changeSet.js';
import { editorSetupDiagnostics } from '../src/validate/editorSetup.js';
import { validateInfoFile } from '../src/validate/validateFile.js';

/** A temporary tree holding card 42_card with `files` ({ relative: contents }). */
async function cardTree(t, files) {
  const root = await fs.mkdtemp(path.join(os.tmpdir(), 'workshop-editor-'));
  t.after(() => fs.rm(root, { recursive: true, force: true }));
  const dir = path.join(root, 'releases', '42_card');
  await fs.mkdir(dir, { recursive: true });
  for (const [relative, contents] of Object.entries(files)) {
    await fs.mkdir(path.dirname(path.join(dir, relative)), { recursive: true });
    await fs.writeFile(path.join(dir, relative), contents);
  }
  return { root, dir };
}

async function check(t, info, files) {
  const { dir } = await cardTree(t, files);
  return editorSetupDiagnostics(info, dir);
}

test('an editor the site publishes, or a card without one, is not reported', async t => {
  const page = { 'web/index.html': 'editor' };
  assert.deepEqual(await check(t, { Editor: 'web' }, page), []);
  assert.deepEqual(await check(t, {}, page), []);
  assert.deepEqual(await check(t, { Editor: 'dist' }, { 'dist/index.html': 'editor' }), []);
  assert.deepEqual(await check(t, { Editor: 'web', 'web-entry': 'app.html' }, { 'web/app.html': 'editor' }), []);
  assert.deepEqual(await check(t, { Editor: 'https://example.com/editor' }, { 'index.html': 'copy' }), []);
  assert.deepEqual(await check(t, { Editor: 'none' }, { 'index.html': 'unused' }), []);
  assert.deepEqual(await check(t, {}, { 'README.md': 'no editor' }), []);
  assert.deepEqual(await check(t, {}, { 'dist/card.uf2': 'firmware' }), []);
});

test('an editor page in the main card folder warns and says where to move it', async t => {
  for (const info of [{ Editor: 'web' }, {}]) {
    const [item, ...rest] = await check(t, info, { 'index.html': 'editor' });
    assert.equal(rest.length, 0);
    assert.equal(item.severity, 'warning');
    assert.match(item.message, /won't appear on the site/);
    assert.match(item.message, /Move index\.html from the card's main folder into web\//);
  }
  const [dist] = await check(t, { Editor: 'dist' }, { 'index.html': 'editor' });
  assert.match(dist.message, /into dist\//);
});

test('a declared editor with no folder or entry page warns', async t => {
  for (const files of [{}, { 'web/app.html': 'editor' }]) {
    const [item] = await check(t, { Editor: 'web' }, files);
    assert.equal(item.severity, 'warning');
    assert.match(item.message, /web\/index\.html doesn't exist.*set web-entry/);
  }
});

test('settings that stop the site build are errors', async t => {
  const [entry] = await check(t, { Editor: 'web', 'web-entry': 'nope.html' }, { 'web/index.html': 'editor' });
  assert.equal(entry.severity, 'error');
  assert.match(entry.message, /nope\.html/);
  const [http] = await check(t, { Editor: 'http://example.com/editor' }, {});
  assert.equal(http.severity, 'error');
  assert.match(http.message, /must use HTTPS/);
});

test('PR validation and validate-info both report an unpublished editor once', async t => {
  const info = 'Name: Card\nEditor: web\n';
  const { root, dir } = await cardTree(t, { 'info.yaml': info, 'index.html': 'editor' });
  const found = list => list.filter(item => item.ruleId === 'editor-not-published');

  const added = [{ status: 'A', path: 'releases/42_card/info.yaml' }];
  const report = await evaluateChangeSet(added, { root });
  assert.equal(found(report.rules.introduced).length, 1);
  assert.equal(report.info.flatMap(entry => found(entry.result.diagnostics)).length, 0);

  const file = await validateInfoFile(path.join(dir, 'info.yaml'), { root });
  assert.deepEqual(found(file.diagnostics).map(item => item.line), [2]);

  // Moving the page away breaks the editor even when info.yaml is untouched.
  const { root: baselineRoot } = await cardTree(t, { 'info.yaml': info, 'web/index.html': 'editor' });
  const moved = [{ status: 'R100', oldPath: 'releases/42_card/web/index.html', path: 'releases/42_card/index.html' }];
  assert.equal(found((await evaluateChangeSet(moved, { root, baselineRoot })).rules.introduced).length, 1);

  // A problem already on the base branch is not blamed on the PR.
  const existing = await evaluateChangeSet([{ status: 'M', path: 'releases/42_card/README.md' }], { root, baselineRoot: root });
  assert.equal(found(existing.rules.introduced).length, 0);
  assert.equal(found(existing.rules.existing).length, 1);
});
