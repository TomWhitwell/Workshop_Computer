// Warn when a card's info.yaml edit changes what the curated discovery page
// shows, even though the curation files themselves are untouched.
//
// PR #589 rewrote 114_Workshop_Fetichist/info.yaml from an older copy and
// dropped its demo-link. The card leads the video-lead "Essentials" shelf, so
// the shelf lost its lead video, and nothing flagged it: the file was valid and
// the curation files still named a card that existed.
//
// This compares each edited info.yaml with its base version and reports, as a
// review warning, the edits that change a curated placement:
//   - the card loses its playable demo video while it holds a video slot (the
//     first card of a `video-lead` shelf, or any card of a `video-strip`
//     shelf; for flair-driven shelves, any card with one of the shelf's flairs);
//   - the card becomes a draft while the curation files place it anywhere.
// Other edits, such as a new title or date, only refresh the tile.

import fs from 'node:fs';
import path from 'node:path';
import YAML from 'yaml';
import { discoveryCardReferences, slugify } from '../curation/cli.js';
import { normalizeDraft } from '../discover/infoFields.js';
import { classifyDemoVideo } from '../utils/video.js';

export const CURATION_DIR = 'tools/sitegen/src/curation';
const VIDEO_LAYOUTS = new Set(['video-lead', 'video-strip']);

const posix = value => String(value || '').replaceAll('\\', '/');
const normalizeKey = key => String(key ?? '').toLowerCase().replace(/[-_\s]/g, '');

function readYaml(file) {
  try {
    return YAML.parse(fs.readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
}

/** Case/space/underscore-insensitive info.yaml lookup, as the card model reads it. */
function field(info, name) {
  if (!info || typeof info !== 'object' || Array.isArray(info)) return undefined;
  const wanted = normalizeKey(name);
  const key = Object.keys(info).find(candidate => normalizeKey(candidate) === wanted);
  return key === undefined ? undefined : info[key];
}

function readInfo(root, card) {
  for (const name of ['info.yaml', 'info.yml']) {
    const file = path.join(root, 'releases', card, name);
    if (fs.existsSync(file)) return readYaml(file);
  }
  return null;
}

const cardOfEditedInfo = change => (/^[MR]/.test(change.status)
  ? posix(change.path).match(/^releases\/([^/]+)\/info\.ya?ml$/)?.[1]
  : null) || null;

/**
 * Where the curation files show `card`, as [{ label, video }]: `video` is true
 * when the placement plays the card's demo video.
 */
export function curatedPlacements(card, discovery, flairs) {
  const assigned = new Set((flairs?.assignments?.[card] || [])
    .map(tag => slugify(typeof tag === 'object' ? (tag?.id || tag?.label) : tag)));
  const placements = [];
  const shelves = [
    ...(discovery?.hero ? [{ ...discovery.hero, cards: discovery.hero.featured, label: `the hero (${discovery.hero.title || 'Included cards'})` }] : []),
    ...(Array.isArray(discovery?.shelves) ? discovery.shelves : []).map((shelf, index) => ({
      ...shelf, label: `the "${shelf?.title || shelf?.id || `shelf ${index + 1}`}" shelf (discovery.yml: shelves[${index}])`,
    })),
  ];
  for (const shelf of shelves) {
    const layout = shelf?.layout || '';
    if (Array.isArray(shelf.cards)) {
      const index = shelf.cards.map(String).indexOf(card);
      if (index < 0) continue;
      const lead = layout === 'video-lead' && index === 0;
      const video = layout === 'video-strip' || lead;
      placements.push({ label: `${lead ? 'the lead video of ' : ''}${shelf.label}`, video });
    } else if (Array.isArray(shelf.cards_from_flairs)) {
      const flair = shelf.cards_from_flairs.map(slugify).find(id => assigned.has(id));
      if (!flair) continue;
      placements.push({ label: `${shelf.label}, through the ${flair} flair`, video: VIDEO_LAYOUTS.has(layout) });
    }
  }
  for (const reference of discoveryCardReferences(discovery)) {
    if (reference.id === card && reference.location.startsWith('discovery.yml: embeds.')) {
      placements.push({ label: reference.location, video: false });
    }
  }
  return placements;
}

const listPlacements = placements => placements.map(placement => placement.label).join('; ');

/**
 * Review warnings for info.yaml edits that change curated content. Reads the
 * curation files from `root` (the proposed tree), so a PR that moves the card
 * in the curation files as well clears its own warning. Without a baseline
 * there is nothing to compare, and nothing is reported.
 */
export function curatedContentDiagnostics(changes, { root, baselineRoot = null }) {
  if (!baselineRoot) return [];
  const discovery = readYaml(path.join(root, CURATION_DIR, 'discovery.yml'));
  const flairs = readYaml(path.join(root, CURATION_DIR, 'flairs.yml'));
  if (!discovery && !flairs) return [];

  const diagnostics = [];
  const cards = new Map();
  for (const change of changes) {
    const card = cardOfEditedInfo(change);
    // A rename between cards is the curated-card-removed rule's concern.
    if (card && (!change.oldPath || posix(change.oldPath).startsWith(`releases/${card}/`))) cards.set(card, posix(change.path));
  }
  for (const [card, file] of cards) {
    const placements = curatedPlacements(card, discovery, flairs);
    if (!placements.length) continue;
    const before = readInfo(baselineRoot, card);
    const after = readInfo(root, card);
    if (!before || !after) continue;
    const warn = message => diagnostics.push({
      severity: 'warning', ruleId: 'curated-content-changed', file, path: '', message,
    });

    const videoSlots = placements.filter(placement => placement.video);
    const hadVideo = classifyDemoVideo(field(before, 'demo-link'));
    const link = field(after, 'demo-link');
    if (videoSlots.length && hadVideo && !classifyDemoVideo(link)) {
      const how = String(link ?? '').trim()
        ? `its demo-link is no longer a YouTube or Instagram link`
        : `it removes demo-link (was ${hadVideo.url})`;
      warn(`Card ${card} would lose its demo video, because ${how}, but the curated page plays that video in ${listPlacements(videoSlots)}. Restore demo-link, or move the card under ${CURATION_DIR}/ in this PR.`);
    }

    if (!normalizeDraft(field(before, 'draft')) && normalizeDraft(field(after, 'draft'))) {
      warn(`Card ${card} becomes draft: true, but the curated page shows it in ${listPlacements(placements)}. Keep draft: false, or take the card out of the curation under ${CURATION_DIR}/ in this PR.`);
    }
  }
  return diagnostics;
}
