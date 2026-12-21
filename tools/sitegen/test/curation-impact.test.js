import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import os from 'node:os';
import path from 'node:path';
import { evaluateChangeSet } from '../src/validate/changeSet.js';
import { CURATION_DIR, curatedPlacements } from '../src/validate/curationImpact.js';
import { evaluateMergeEligibility, reviewReasons } from '../src/validate/mergeEligibility.js';
import { evaluatePrRules } from '../src/validate/prRules.js';

const VIDEO = 'https://www.youtube.com/watch?v=BBQ3pTcD08w';
const DISCOVERY = `hero:
  title: Included cards
  layout: grid
  featured: [03_hero]
shelves:
  - id: essentials
    title: Essentials
    layout: video-lead
    cards: [42_card, 43_other]
  - id: strip
    title: Strip
    layout: video-strip
    cards: [44_strip]
  - id: picks
    title: Picks
    layout: list
    cards_from_flairs: [toms-pick]
`;
const FLAIRS = 'assignments:\n  "45_flaired":\n    - toms-pick\n';

async function tempDir(t) {
  const dir = await fs.mkdtemp(path.join(os.tmpdir(), 'workshop-curation-impact-'));
  t.after(() => fs.rm(dir, { recursive: true, force: true }));
  return dir;
}

async function write(root, relative, contents) {
  const file = path.join(root, relative);
  await fs.mkdir(path.dirname(file), { recursive: true });
  await fs.writeFile(file, contents);
}

/** Base and head trees for one edited card, with the curation files in head. */
async function edit(t, card, before, after, { discovery = DISCOVERY, flairs = FLAIRS } = {}) {
  const root = await tempDir(t);
  const baselineRoot = await tempDir(t);
  await write(root, `${CURATION_DIR}/discovery.yml`, discovery);
  await write(root, `${CURATION_DIR}/flairs.yml`, flairs);
  await write(baselineRoot, `releases/${card}/info.yaml`, before);
  await write(root, `releases/${card}/info.yaml`, after);
  const changes = [{ status: 'M', path: `releases/${card}/info.yaml` }];
  const diagnostics = (await evaluatePrRules(changes, { root, baselineRoot }))
    .filter(item => item.ruleId === 'curated-content-changed');
  return { root, baselineRoot, changes, diagnostics };
}

test('dropping the demo-link of a shelf\'s lead video warns (the #589 case)', async t => {
  const { diagnostics } = await edit(t, '42_card', `Name: Card\ndemo-link: ${VIDEO}\n`, 'Name: Card\nVersion: "1.1.0"\n');
  assert.equal(diagnostics.length, 1);
  const [item] = diagnostics;
  assert.equal(item.severity, 'warning');
  assert.equal(item.file, 'releases/42_card/info.yaml');
  assert.match(item.message, /42_card would lose its demo video/);
  assert.match(item.message, /removes demo-link \(was https:\/\/www\.youtube\.com\/watch\?v=BBQ3pTcD08w\)/);
  assert.match(item.message, /lead video of the "Essentials" shelf \(discovery\.yml: shelves\[0\]\)/);
});

test('a demo-link that stops being playable warns; a new video does not', async t => {
  const broken = await edit(t, '44_strip', `demo-link: ${VIDEO}\n`, 'demo-link: https://vimeo.com/123\n');
  assert.match(broken.diagnostics[0].message, /no longer a YouTube or Instagram link.*"Strip" shelf/);
  const swapped = await edit(t, '44_strip', `demo-link: ${VIDEO}\n`, 'demo-link: https://youtu.be/dQw4w9WgXcQ\n');
  assert.deepEqual(swapped.diagnostics, []);
});

test('losing a video outside a video slot does not warn', async t => {
  for (const card of ['43_other', '03_hero', '45_flaired', '99_uncurated']) {
    const { diagnostics } = await edit(t, card, `demo-link: ${VIDEO}\n`, 'Name: Card\n');
    assert.deepEqual(diagnostics, [], card);
  }
});

test('a card that never had a video is not reported for lacking one', async t => {
  const { diagnostics } = await edit(t, '42_card', 'Name: Card\n', 'Name: Renamed\n');
  assert.deepEqual(diagnostics, []);
});

test('becoming a draft warns wherever the card is curated', async t => {
  for (const [card, where] of [['03_hero', /the hero \(Included cards\)/], ['43_other', /"Essentials" shelf/], ['45_flaired', /"Picks" shelf.*toms-pick flair/]]) {
    const { diagnostics } = await edit(t, card, 'draft: false\n', 'draft: true\n');
    assert.equal(diagnostics.length, 1, card);
    assert.match(diagnostics[0].message, /becomes draft: true/);
    assert.match(diagnostics[0].message, where, card);
  }
  assert.deepEqual((await edit(t, '99_uncurated', 'draft: false\n', 'draft: true\n')).diagnostics, []);
  assert.deepEqual((await edit(t, '43_other', 'draft: true\n', 'draft: true\n')).diagnostics, []);
});

test('moving the card in the same PR clears the warning', async t => {
  const discovery = DISCOVERY.replace('cards: [42_card, 43_other]', 'cards: [43_other, 42_card]');
  const { diagnostics } = await edit(t, '42_card', `demo-link: ${VIDEO}\n`, 'Name: Card\n', { discovery });
  assert.deepEqual(diagnostics, []);
});

test('without a baseline or curation files nothing is compared', async t => {
  const { root, changes } = await edit(t, '42_card', `demo-link: ${VIDEO}\n`, 'Name: Card\n');
  const withoutBase = await evaluatePrRules(changes, { root });
  assert.ok(!withoutBase.some(item => item.ruleId === 'curated-content-changed'));
  await fs.rm(path.join(root, CURATION_DIR), { recursive: true });
  const { baselineRoot } = await edit(t, '42_card', `demo-link: ${VIDEO}\n`, 'Name: Card\n');
  const withoutCuration = await evaluatePrRules(changes, { root, baselineRoot });
  assert.ok(!withoutCuration.some(item => item.ruleId === 'curated-content-changed'));
});

test('the change set reports it as introduced, and it holds auto-merge for review', async t => {
  const { root, baselineRoot, changes } = await edit(t, '42_card', `demo-link: ${VIDEO}\n`, 'Name: Card\n');
  const report = await evaluateChangeSet(changes, { root, baselineRoot });
  const introduced = report.rules.introduced.filter(item => item.ruleId === 'curated-content-changed');
  assert.equal(introduced.length, 1);
  assert.equal(reviewReasons(introduced).length, 1);
  const eligibility = evaluateMergeEligibility({
    changes, author: 'someone', association: 'CONTRIBUTOR', introduced,
    cardOnBase: true, cardInHead: true, authorCommitted: true,
  });
  assert.equal(eligibility.eligible, false);
  assert.ok(eligibility.reasons.some(reason => /lose its demo video/.test(reason)));
});

test('placements follow the renderer: only a video-lead shelf\'s first card plays its video', () => {
  const discovery = { shelves: [{ title: 'Lead', layout: 'video-lead', cards: ['a', 'b'] }], hero: { layout: 'video-strip', featured: ['b'] } };
  assert.deepEqual(curatedPlacements('a', discovery, {}).map(placement => placement.video), [true]);
  assert.deepEqual(curatedPlacements('b', discovery, {}).map(placement => placement.video), [true, false]);
});

test('removals are left to the removal rules, which still fire alongside this one', async t => {
  const root = await tempDir(t);
  const baselineRoot = await tempDir(t);
  await write(root, `${CURATION_DIR}/discovery.yml`, DISCOVERY);
  await write(root, `${CURATION_DIR}/flairs.yml`, FLAIRS);
  await write(baselineRoot, 'releases/42_card/info.yaml', `demo-link: ${VIDEO}\n`);
  await write(baselineRoot, 'releases/44_strip/info.yaml', `demo-link: ${VIDEO}\n`);
  // 42_card keeps its folder but loses info.yaml; 44_strip is deleted outright.
  await write(root, 'releases/42_card/README.md', '# Card');
  const diagnostics = await evaluatePrRules([
    { status: 'D', path: 'releases/42_card/info.yaml' },
    { status: 'D', path: 'releases/44_strip/info.yaml' },
    { status: 'D', path: 'releases/44_strip/README.md' },
  ], { root, baselineRoot });
  const rule = id => diagnostics.filter(item => item.ruleId === id).map(item => [item.severity, item.file]);
  assert.deepEqual(rule('info-yaml-removed'), [['error', 'releases/42_card/info.yaml']]);
  assert.deepEqual(rule('curated-card-removed'), [['warning', 'releases/44_strip/info.yaml']]);
  assert.deepEqual(rule('curated-content-changed'), []);
});
