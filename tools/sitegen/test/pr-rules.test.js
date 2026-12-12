import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import YAML from 'yaml';
import { validate } from '../src/curation/cli.js';
import {
  CURATION_DIR,
  cmakeHasXosc64,
  cmakeUsesPicoSdk,
  evaluatePrRules,
  parseNameStatusZ,
  summarizePrTrigger,
} from '../src/validate/prRules.js';

async function fixture(t) {
  const root = await fs.mkdtemp(path.join(os.tmpdir(), 'workshop-pr-rules-'));
  t.after(() => fs.rm(root, { recursive: true, force: true }));
  return root;
}

async function write(root, relative, contents = '') {
  const file = path.join(root, relative);
  await fs.mkdir(path.dirname(file), { recursive: true });
  await fs.writeFile(file, contents);
}

test('card scope is left to auto-merge eligibility, not reported as a rule', async t => {
  const root = await fixture(t);
  await write(root, 'releases/04_card/info.yaml', 'Name: Four');
  await write(root, 'releases/05_card/README.md', 'Five');
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/04_card/info.yaml' },
    { status: 'M', path: 'releases/05_card/README.md' },
    { status: 'M', path: 'releases/catalog.md' },
    { status: 'M', path: 'documentation/info.yaml.md' },
  ], { root });
  const byRule = rule => diagnostics.filter(item => item.ruleId === rule);
  for (const rule of ['multiple-release-directories', 'change-at-releases-root', 'change-outside-release-directory']) {
    assert.equal(byRule(rule).length, 0, rule);
  }
  assert.equal(byRule('uf2-required').length, 2);
  assert.ok(diagnostics.every(item => item.severity === 'warning'));
});

test('UF2 and Pico SDK rules detect missing oscillator definition and duplicate firmware', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/a.uf2', 'same firmware');
  await write(root, 'releases/42_card/archive/b.UF2', 'same firmware');
  await write(root, 'releases/42_card/CMakeLists.txt', `
+pico_sdk_init()
+# target_compile_definitions(card PRIVATE PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64)
+add_executable(card main.cpp)
+`);
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/42_card/info.yaml' },
    { status: 'A', path: 'releases/42_card/a.uf2' },
  ], { root });
  assert.ok(diagnostics.some(item => item.ruleId === 'duplicate-uf2'));
  assert.ok(diagnostics.some(item =>
    item.ruleId === 'pico-xosc64-recommended' && item.severity === 'warning'));
  assert.ok(!diagnostics.some(item => item.ruleId === 'uf2-required'));
});

test('CMake detection accepts active multiline XOSC64 but ignores comments', () => {
  const valid = `
+pico_sdk_init()
+target_compile_definitions(card
+  PUBLIC
+  PICO_XOSC_STARTUP_DELAY_MULTIPLIER = 64
+)
+`;
  assert.equal(cmakeUsesPicoSdk(valid), true);
  assert.equal(cmakeHasXosc64(valid), true);
  assert.equal(cmakeUsesPicoSdk('# pico_sdk_init()'), false);
  assert.equal(cmakeHasXosc64('# target_compile_definitions(x PRIVATE PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64)'), false);
});

test('Pico rule accepts XOSC64 supplied by the selected custom board header', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/card.uf2', 'firmware');
  await write(root, 'releases/42_card/CMakeLists.txt', `
set(PICO_BOARD mtm_computer_16mb CACHE STRING "Board type")
pico_sdk_init()
`);
  await write(root, 'releases/42_card/mtm_computer_16mb.h', `
#ifndef PICO_XOSC_STARTUP_DELAY_MULTIPLIER
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 64
#endif
`);
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/42_card/info.yaml' },
    { status: 'M', path: 'releases/42_card/card.uf2' },
  ], { root });
  assert.ok(!diagnostics.some(item => item.ruleId === 'pico-xosc64-recommended'));
});

test('NUL name-status parsing preserves renames and spaces', () => {
  const parsed = parseNameStatusZ(Buffer.from(
    'M\0releases/04 card/info.yaml\0R100\0old/file.uf2\0releases/04 card/new.uf2\0'
  ));
  assert.deepEqual(parsed, [
    { status: 'M', path: 'releases/04 card/info.yaml' },
    { status: 'R100', oldPath: 'old/file.uf2', path: 'releases/04 card/new.uf2' },
  ]);
  assert.deepEqual(summarizePrTrigger(parsed), {
    affectedReleases: ['04 card'],
    renamedReleases: [],
    changedPaths: [
      { status: 'M', path: 'releases/04 card/info.yaml' },
      { status: 'D', path: 'old/file.uf2' },
      { status: 'A', path: 'releases/04 card/', filesUnder: true },
    ],
  });
});

test('PR trigger keeps metadata and outside files but condenses release files by directory', () => {
  assert.deepEqual(summarizePrTrigger([
    { status: 'M', path: 'releases/42_card/info.yaml' },
    { status: 'A', path: 'releases/42_card/firmware/card.uf2' },
    { status: 'A', path: 'releases/42_card/firmware/source.elf' },
    { status: 'D', path: 'releases/42_card/firmware/old.uf2' },
    { status: 'M', path: 'documentation/info.yaml.md' },
  ]), {
    affectedReleases: ['42_card'],
    renamedReleases: [],
    changedPaths: [
      { status: 'M', path: 'releases/42_card/info.yaml' },
      { status: 'M', path: 'documentation/info.yaml.md' },
      { status: 'A', path: 'releases/42_card/firmware/', filesUnder: true },
      { status: 'D', path: 'releases/42_card/firmware/', filesUnder: true },
    ],
  });
});

test('PR trigger reports a card rename as one rename, not a deletion and an addition', () => {
  assert.deepEqual(summarizePrTrigger([
    { status: 'R100', oldPath: 'releases/42_old/info.yaml', path: 'releases/42_new/info.yaml' },
    { status: 'R100', oldPath: 'releases/42_old/firmware/card.uf2', path: 'releases/42_new/firmware/card.uf2' },
    { status: 'R087', oldPath: 'releases/42_old/README.md', path: 'releases/42_new/README.md' },
    { status: 'A', path: 'releases/42_new/firmware/extra.uf2' },
    { status: 'D', path: 'releases/42_old/stale.txt' },
  ]), {
    affectedReleases: ['42_new', '42_old'],
    renamedReleases: [{ from: '42_old', to: '42_new' }],
    changedPaths: [
      { status: 'R', oldPath: 'releases/42_old/', path: 'releases/42_new/', filesUnder: true },
      { status: 'A', path: 'releases/42_new/firmware/', filesUnder: true },
      { status: 'D', path: 'releases/42_old/', filesUnder: true },
    ],
  });
});

test('a deleted release reports no release-state rules', async t => {
  const root = await fixture(t);
  const diagnostics = await evaluatePrRules([
    { status: 'D', path: 'releases/42_deleted/info.yaml' },
    { status: 'D', path: 'releases/42_deleted/card.uf2' },
  ], { root });
  assert.deepEqual(diagnostics, []);
});

test('release without a local README warns', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/info.yaml', 'Name: Card');
  await write(root, 'releases/42_card/card.uf2', 'firmware');
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/42_card/info.yaml' },
    { status: 'M', path: 'releases/42_card/card.uf2' },
  ], { root });
  assert.ok(diagnostics.some(item =>
    item.ruleId === 'release-readme-recommended' && item.severity === 'warning'));
});

test('changes to a draft release warn even when info.yaml is not the changed file', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/info.yaml', 'Name: Card\ndraft: true\n');
  await write(root, 'releases/42_card/README.md', '# Card');
  await write(root, 'releases/42_card/card.uf2', 'firmware');
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/42_card/card.uf2' },
  ], { root });
  assert.ok(diagnostics.some(item =>
    item.ruleId === 'draft-card-changed'
    && item.file === 'releases/42_card/info.yaml'
    && item.severity === 'warning'));
});

test('a draft release with info.yml warns against that file', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/info.yml', 'Name: Card\ndraft: true\n');
  await write(root, 'releases/42_card/README.md', '# Card');
  await write(root, 'releases/42_card/card.uf2', 'firmware');
  const diagnostics = await evaluatePrRules([
    { status: 'A', path: 'releases/42_card/info.yml' },
  ], { root });
  assert.ok(diagnostics.some(item =>
    item.ruleId === 'draft-card-changed'
    && item.file === 'releases/42_card/info.yml'
    && item.severity === 'warning'));
  assert.ok(!diagnostics.some(item => item.ruleId === 'duplicate-info-file'));
});

test('a release with both info.yaml and info.yml is an error', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/info.yaml', 'Name: Card');
  await write(root, 'releases/42_card/info.yml', 'Name: Card');
  await write(root, 'releases/42_card/README.md', '# Card');
  await write(root, 'releases/42_card/card.uf2', 'firmware');
  const diagnostics = await evaluatePrRules([
    { status: 'A', path: 'releases/42_card/info.yml' },
  ], { root });
  assert.ok(diagnostics.some(item =>
    item.ruleId === 'duplicate-info-file'
    && item.file === 'releases/42_card/info.yaml'
    && item.severity === 'error'));
});

test('PR trigger lists a release info.yml by name rather than condensing it', () => {
  assert.deepEqual(summarizePrTrigger([
    { status: 'A', path: 'releases/42_card/info.yml' },
  ]), {
    affectedReleases: ['42_card'],
    renamedReleases: [],
    changedPaths: [{ status: 'A', path: 'releases/42_card/info.yml' }],
  });
});

test('existing UF2 in a nested release subdirectory satisfies the firmware rule', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/info.yaml', 'Name: Card');
  await write(root, 'releases/42_card/README.md', '# Card');
  await write(root, 'releases/42_card/UF2/archive/card.UF2', 'firmware');
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/42_card/info.yaml' },
  ], { root });
  assert.ok(!diagnostics.some(item => item.ruleId === 'uf2-required'));
});

test('malformed release-local panels are blocking errors', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/info.yaml', 'Name: Card');
  await write(root, 'releases/42_card/README.md', '# Card');
  await write(root, 'releases/42_card/card.uf2', 'firmware');
  await write(root, 'releases/42_card/panels/manifest.yaml', `
version: 1
default: broken
panels:
  - id: Not Valid
    name: Broken
    image: ../outside.svg
    content: missing.md
`);
  const diagnostics = await evaluatePrRules([
    { status: 'A', path: 'releases/42_card/panels/manifest.yaml' },
    { status: 'A', path: 'releases/42_card/card.uf2' },
  ], { root });
  assert.ok(diagnostics.some(item =>
    item.ruleId === 'custom-panels' && item.severity === 'error'));
});

const removed = diagnostics => diagnostics.filter(item => item.ruleId === 'info-yaml-removed');
const curated = diagnostics => diagnostics.filter(item => item.ruleId === 'curated-card-removed');

test('deleting info.yaml while other files remain is an error', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/README.md', '# Card');
  await write(root, 'releases/42_card/firmware/card.uf2', 'firmware');
  const diagnostics = await evaluatePrRules([
    { status: 'D', path: 'releases/42_card/info.yaml' },
    { status: 'M', path: 'releases/42_card/README.md' },
  ], { root });
  const [item] = removed(diagnostics);
  assert.equal(item.severity, 'error');
  assert.equal(item.file, 'releases/42_card/info.yaml');
  assert.match(item.message, /would disappear from the site/);
  assert.doesNotMatch(item.message, /flairs/);
});

test('moving info.yaml within its folder loses it as well', async t => {
  for (const destination of ['info.yml', 'legacy/info.yaml']) {
    const root = await fixture(t);
    await write(root, 'releases/42_card/README.md', '# Card');
    await write(root, `releases/42_card/${destination}`, 'Name: Card');
    const diagnostics = await evaluatePrRules([
      { status: 'R100', oldPath: 'releases/42_card/info.yaml', path: `releases/42_card/${destination}` },
    ], { root });
    assert.equal(removed(diagnostics).length, 1, destination);
  }
});

test('removing or renaming a whole card does not report a lost info.yaml', async t => {
  const root = await fixture(t);
  await write(root, 'releases/43_new/info.yaml', 'Name: Card');
  await write(root, 'releases/43_new/README.md', '# Card');
  const diagnostics = await evaluatePrRules([
    { status: 'D', path: 'releases/42_gone/info.yaml' },
    { status: 'D', path: 'releases/42_gone/README.md' },
    { status: 'R100', oldPath: 'releases/42_old/info.yaml', path: 'releases/43_new/info.yaml' },
    { status: 'R100', oldPath: 'releases/42_old/README.md', path: 'releases/43_new/README.md' },
  ], { root });
  assert.deepEqual(removed(diagnostics), []);
});

test('moving info.yaml into another card folder is a rename, even with files left behind', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_old/notes.txt', 'left behind');
  await write(root, 'releases/43_new/info.yaml', 'Name: Card');
  const diagnostics = await evaluatePrRules([
    { status: 'R100', oldPath: 'releases/42_old/info.yaml', path: 'releases/43_new/info.yaml' },
  ], { root });
  assert.deepEqual(removed(diagnostics), []);
});

test('folders that keep or never had an info.yaml are not reported', async t => {
  const root = await fixture(t);
  await write(root, 'releases/259_wip/README.md', '# Work in progress');
  await write(root, 'releases/42_card/info.yaml', 'Name: Card');
  await write(root, 'releases/42_card/copy.yaml', 'Name: Card');
  await write(root, 'releases/44_card/info.yaml', 'Name: Card');
  const diagnostics = await evaluatePrRules([
    { status: 'M', path: 'releases/259_wip/README.md' },
    { status: 'C100', oldPath: 'releases/42_card/info.yaml', path: 'releases/42_card/copy.yaml' },
    { status: 'D', path: 'releases/44_card/legacy/info.yaml' },
  ], { root });
  assert.deepEqual(removed(diagnostics), []);
});

const FLAIRS_FILE = `${CURATION_DIR}/flairs.yml`;
const DISCOVERY_FILE = `${CURATION_DIR}/discovery.yml`;
const flaired = 'assignments:\n  "42_card":\n    - new\n';

test('a lost info.yaml names the post-merge failure only when the card is curated', async t => {
  const message = async (flairs, discovery = '') => {
    const root = await fixture(t);
    await write(root, 'releases/42_card/README.md', '# Card');
    await write(root, FLAIRS_FILE, flairs);
    await write(root, DISCOVERY_FILE, discovery);
    const diagnostics = await evaluatePrRules([{ status: 'D', path: 'releases/42_card/info.yaml' }], { root });
    assert.equal(removed(diagnostics)[0].severity, 'error');
    assert.deepEqual(curated(diagnostics), []);
    return removed(diagnostics)[0].message;
  };
  assert.match(await message(flaired), /\(flairs\.yml: assignments\).*Synchronize repository metadata/);
  assert.match(await message('', 'hero:\n  featured: [42_card]\n'), /\(discovery\.yml: hero\.featured\)/);
  for (const flairs of ['assignments:\n  "42_card": []\n', 'assignments:\n  "43_other":\n    - new\n', 'assignments: [', '']) {
    assert.doesNotMatch(await message(flairs), /Synchronize repository metadata/, flairs);
  }
});

test('removing a whole curated card warns about the post-merge failure', async t => {
  const root = await fixture(t);
  await write(root, FLAIRS_FILE, flaired);
  const diagnostics = await evaluatePrRules([
    { status: 'D', path: 'releases/42_card/info.yaml' },
    { status: 'D', path: 'releases/42_card/README.md' },
  ], { root });
  const [item] = curated(diagnostics);
  assert.equal(item.severity, 'warning');
  assert.equal(item.file, 'releases/42_card/info.yaml');
  assert.match(item.message, /removes card 42_card.*Synchronize repository metadata.*in this PR/);
  assert.deepEqual(removed(diagnostics), []);
});

test('renaming a curated card warns until the curation files follow it', async t => {
  const rename = [
    { status: 'R100', oldPath: 'releases/42_card/info.yaml', path: 'releases/43_new/info.yaml' },
    { status: 'R100', oldPath: 'releases/42_card/README.md', path: 'releases/43_new/README.md' },
  ];
  const root = await fixture(t);
  await write(root, 'releases/43_new/info.yaml', 'Name: Card');
  await write(root, 'releases/43_new/README.md', '# Card');
  await write(root, FLAIRS_FILE, flaired);
  const [item] = curated(await evaluatePrRules(rename, { root }));
  assert.equal(item.severity, 'warning');
  assert.match(item.message, /renames card 42_card/);

  await write(root, FLAIRS_FILE, 'assignments:\n  "43_new":\n    - new\n');
  assert.deepEqual(curated(await evaluatePrRules(rename, { root })), []);
});

test('a rename leaving files behind warns rather than errors', async t => {
  const root = await fixture(t);
  await write(root, 'releases/42_card/notes.txt', 'left behind');
  await write(root, 'releases/43_new/info.yaml', 'Name: Card');
  await write(root, FLAIRS_FILE, flaired);
  const diagnostics = await evaluatePrRules([
    { status: 'R100', oldPath: 'releases/42_card/info.yaml', path: 'releases/43_new/info.yaml' },
  ], { root });
  assert.equal(curated(diagnostics).length, 1);
  assert.deepEqual(removed(diagnostics), []);
});

test('removing an uncurated card or a folder that never had info.yaml does not warn', async t => {
  const root = await fixture(t);
  await write(root, FLAIRS_FILE, 'assignments:\n  "42_card": []\n  "259_wip":\n    - new\n');
  await write(root, DISCOVERY_FILE, 'hero:\n  featured: [43_other]\n');
  const diagnostics = await evaluatePrRules([
    { status: 'D', path: 'releases/42_card/info.yaml' },
    { status: 'D', path: 'releases/259_wip/README.md' },
  ], { root });
  assert.deepEqual(curated(diagnostics), []);
});

test('the warning names what the curation check would reject', async t => {
  const flairs = YAML.parse(flaired);
  const discovery = {
    hero: { featured: ['42_card'] },
    embeds: { footer: { cards: ['42_card', '43_other'] } },
    shelves: [{ id: 'one', cards: ['43_other'] }, { id: 'two', cards: ['42_card'] }],
  };
  const root = await fixture(t);
  await write(root, FLAIRS_FILE, YAML.stringify(flairs));
  await write(root, DISCOVERY_FILE, YAML.stringify(discovery));
  const [item] = curated(await evaluatePrRules([{ status: 'D', path: 'releases/42_card/info.yaml' }], { root }));
  const { errors } = validate({ available_flairs: [{ id: 'new' }], ...flairs }, discovery, [{ id: '43_other', title: 'Other' }]);
  for (const location of ['discovery.yml: hero.featured', 'discovery.yml: embeds.footer.cards', 'discovery.yml: shelves[1].cards']) {
    assert.ok(item.message.includes(location), location);
    assert.ok(errors.includes(`${location} references unknown card 42_card`), location);
  }
  assert.ok(item.message.includes('flairs.yml: assignments'));
  assert.ok(errors.includes('flairs.yml: stale assignment for 42_card'));
  assert.ok(!item.message.includes('shelves[0]'));
});

test('the curation files the rule reads are where the curation tools keep them', async () => {
  for (const file of [FLAIRS_FILE, DISCOVERY_FILE]) {
    await fs.access(fileURLToPath(new URL(`../../../${file}`, import.meta.url)));
  }
});
