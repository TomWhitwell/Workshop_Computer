// Pull-request hygiene checks for card submissions. These rules deliberately
// live outside the info.yaml schema validator because they inspect the complete
// Git diff and release-directory filesystem. Whether a change stays within one
// card is not a rule here: it decides auto-merge eligibility instead (see
// mergeEligibility.js), since multi-card and tooling changes are legitimate
// but need a maintainer's review.

import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import YAML from 'yaml';
import { discoveryCardReferences } from '../curation/cli.js';
import { CURATION_DIR, curatedContentDiagnostics } from './curationImpact.js';
import { editorSetupDiagnostics } from './editorSetup.js';
import { discoverCustomPanels, validateCustomPanelReferences } from '../discover/customPanels.js';
import { cardRenames } from './mergeEligibility.js';
import { isInfoFileName, listInfoFilesSync } from '../utils/infoFile.js';

const posix = value => String(value || '').replaceAll('\\', '/').replace(/^\.\//, '');
const isUf2 = file => /\.uf2$/i.test(file);
const cardOfInfoFile = file => posix(file).match(/^releases\/([^/]+)\/info\.yaml$/)?.[1] || null;

export { CURATION_DIR };

function releaseFromPath(file) {
  const parts = posix(file).split('/').filter(Boolean);
  return parts[0] === 'releases' && parts.length >= 3 ? parts[1] : null;
}

function diagnostic(severity, ruleId, file, message) {
  return { severity, ruleId, file: posix(file), path: '', message };
}

export function summarizePrTrigger(changes) {
  const renamedReleases = cardRenames(changes);
  const renameOf = new Map(renamedReleases.map(rename => [rename.from, rename]));
  const affectedReleases = new Set();
  const changedPaths = [];
  const directoryChanges = new Map();
  const addChangedPath = (status, file) => {
    const normalized = posix(file);
    const release = releaseFromPath(normalized);
    if (!release || (path.posix.dirname(normalized) === `releases/${release}` && isInfoFileName(path.posix.basename(normalized)))) {
      changedPaths.push({ status, path: normalized });
      return;
    }
    const directory = `${path.posix.dirname(normalized)}/`;
    const normalizedStatus = status[0];
    directoryChanges.set(`${normalizedStatus}\0${directory}`, {
      status: normalizedStatus, path: directory, filesUnder: true,
    });
  };
  for (const change of changes) {
    const paths = change.oldPath ? [change.oldPath, change.path] : [change.path];
    for (const file of paths) {
      const release = releaseFromPath(file);
      if (release) affectedReleases.add(release);
    }
    const rename = change.oldPath ? renameOf.get(releaseFromPath(change.oldPath)) : null;
    if (rename && releaseFromPath(change.path) === rename.to) {
      // Files carried along by a card rename collapse into one entry.
      directoryChanges.set(`R\0releases/${rename.from}/`, {
        status: 'R', oldPath: `releases/${rename.from}/`, path: `releases/${rename.to}/`, filesUnder: true,
      });
    } else if (change.oldPath) {
      addChangedPath('D', change.oldPath);
      addChangedPath('A', change.path);
    } else {
      addChangedPath(change.status, change.path);
    }
  }
  changedPaths.push(...directoryChanges.values());
  return { affectedReleases: [...affectedReleases].sort(), renamedReleases, changedPaths };
}

/**
 * Cards whose info.yaml the change set takes away, mapped to whether it moved
 * to another card's info.yaml: a rename, which keeps the card on the site.
 */
function cardsLosingInfo(changes) {
  const cards = new Map();
  for (const change of changes) {
    const card = cardOfInfoFile(change.oldPath || (change.status.startsWith('D') ? change.path : ''));
    if (card) cards.set(card, Boolean(change.oldPath && cardOfInfoFile(change.path)));
  }
  return cards;
}

function readCuration(root, name) {
  try {
    return YAML.parse(fs.readFileSync(path.join(root, CURATION_DIR, name), 'utf8'));
  } catch {
    return null;
  }
}

/**
 * Where the curation files name a card, which fails `curation/cli.js` once the
 * card is gone. They are absent from trees holding only cards.
 */
function curationReferences(root, card) {
  const assigned = readCuration(root, 'flairs.yml')?.assignments?.[card];
  return [
    ...(assigned?.length ? ['flairs.yml: assignments'] : []),
    ...discoveryCardReferences(readCuration(root, 'discovery.yml'))
      .filter(reference => reference.id === card)
      .map(reference => reference.location),
  ];
}

function walkFiles(dir) {
  const files = [];
  if (!fs.existsSync(dir)) return files;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) files.push(...walkFiles(full));
    else if (entry.isFile()) files.push(full);
  }
  return files;
}

function hashFile(file) {
  return crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

function stripCmakeComments(source) {
  return String(source)
    .replace(/#\[(=*)\[[\s\S]*?\]\1\]/g, '')
    .split(/\r?\n/)
    .map(line => {
      let quoted = false;
      let escaped = false;
      for (let i = 0; i < line.length; i += 1) {
        const char = line[i];
        if (escaped) { escaped = false; continue; }
        if (char === '\\') { escaped = true; continue; }
        if (char === '"') quoted = !quoted;
        if (char === '#' && !quoted) return line.slice(0, i);
      }
      return line;
    })
    .join('\n');
}

function functionBodies(source, functionName) {
  const bodies = [];
  const pattern = new RegExp(`\\b${functionName}\\s*\\(`, 'ig');
  let match;
  while ((match = pattern.exec(source))) {
    let depth = 1;
    let quoted = false;
    let escaped = false;
    let index = pattern.lastIndex;
    for (; index < source.length && depth; index += 1) {
      const char = source[index];
      if (escaped) { escaped = false; continue; }
      if (char === '\\') { escaped = true; continue; }
      if (char === '"') { quoted = !quoted; continue; }
      if (quoted) continue;
      if (char === '(') depth += 1;
      else if (char === ')') depth -= 1;
    }
    if (!depth) bodies.push(source.slice(pattern.lastIndex, index - 1));
    pattern.lastIndex = index;
  }
  return bodies;
}

export function cmakeUsesPicoSdk(source) {
  return functionBodies(stripCmakeComments(source), 'pico_sdk_init').length > 0;
}

export function cmakeHasXosc64(source) {
  const clean = stripCmakeComments(source);
  return functionBodies(clean, 'target_compile_definitions').some(body =>
    /\bPICO_XOSC_STARTUP_DELAY_MULTIPLIER\s*=\s*64\b/.test(body)
  );
}

function cmakeBoardName(source) {
  const clean = stripCmakeComments(source);
  const match = clean.match(/\bset\s*\(\s*PICO_BOARD\s+(?:"([^"]+)"|([^\s)]+))/i);
  return match?.[1] || match?.[2] || '';
}

function headerHasXosc64(source) {
  const clean = String(source)
    .replace(/\/\*[\s\S]*?\*\//g, '')
    .replace(/\/\/.*$/gm, '');
  return /^\s*#\s*define\s+PICO_XOSC_STARTUP_DELAY_MULTIPLIER\s+64\b/m.test(clean);
}

function customBoardHasXosc64(cmakeSource, releaseFiles) {
  const board = cmakeBoardName(cmakeSource);
  if (!board || board.toLowerCase() === 'pico') return false;
  const wanted = `${board}.h`.toLowerCase();
  return releaseFiles.some(file =>
    path.basename(file).toLowerCase() === wanted
    && headerHasXosc64(fs.readFileSync(file, 'utf8'))
  );
}

/**
 * Evaluate PR policy over parsed Git changes.
 * Change shape: { status, oldPath?, path }. `path` is the final/destination path.
 * `baselineRoot`, when given, holds the touched cards as they are on the base
 * branch, for the rules that compare a card with its earlier self.
 */
export async function evaluatePrRules(changes, { root, baselineRoot = null }) {
  const diagnostics = [...curatedContentDiagnostics(changes, { root, baselineRoot })];
  const endpoints = [];
  for (const change of changes) {
    if (change.oldPath) endpoints.push(change.oldPath);
    endpoints.push(change.path);
  }

  const releases = [...new Set(endpoints.map(releaseFromPath).filter(Boolean))].sort();

  const includedUf2ByRelease = new Map();
  for (const change of changes) {
    const release = releaseFromPath(change.path);
    if (!release || change.status.startsWith('D') || !isUf2(change.path)) continue;
    const list = includedUf2ByRelease.get(release) || [];
    list.push(posix(change.path));
    includedUf2ByRelease.set(release, list);
  }

  for (const [card, renamed] of cardsLosingInfo(changes)) {
    const cardDir = path.join(root, 'releases', card);
    const file = `releases/${card}/info.yaml`;
    if (fs.existsSync(path.join(root, file))) continue;
    const references = curationReferences(root, card);
    const syncFailure = references.length
      ? ` The curation files still name this card (${references.join(', ')}), which would fail the post-merge "Synchronize repository metadata" job and skip the Pages deploy.`
      : '';
    if (!renamed && walkFiles(cardDir).length) {
      // An error, not a review warning: the site lists a folder only if it has
      // an info.yaml, so this drops the card with nothing else to show for it.
      diagnostics.push(diagnostic('error', 'info-yaml-removed', file,
        `This removes info.yaml but leaves other files in releases/${card}/, so the card would disappear from the site. Restore info.yaml, or delete the whole folder to remove the card.${syncFailure}`));
    } else if (syncFailure) {
      // A warning: removing or renaming a card is legitimate and already needs
      // a maintainer's review, who can update the curation files in the same PR.
      diagnostics.push(diagnostic('warning', 'curated-card-removed', file,
        `This ${renamed ? 'renames' : 'removes'} card ${card}.${syncFailure} Update them under ${CURATION_DIR}/ in this PR.`));
    }
  }

  for (const release of releases) {
    const releaseDir = path.join(root, 'releases', release);
    if (!fs.existsSync(releaseDir)) continue;
    const releaseFiles = walkFiles(releaseDir);
    const infoPaths = listInfoFilesSync(releaseDir);
    const infoPath = infoPaths[0] || path.join(releaseDir, 'info.yaml');
    const infoFile = `releases/${release}/${path.basename(infoPath)}`;
    if (infoPaths.length > 1) {
      diagnostics.push(diagnostic('error', 'duplicate-info-file', infoFile,
        `Release ${release} has both info.yaml and info.yml; keep only one (the site reads info.yaml).`));
    }
    let rawInfo = {};
    try {
      rawInfo = YAML.parse(fs.readFileSync(infoPath, 'utf8')) || {};
    } catch {}
    if (rawInfo.draft === true) {
      diagnostics.push(diagnostic('warning', 'draft-card-changed', infoFile,
        `Release ${release} is marked draft: true.`));
    }
    const readme = path.join(releaseDir, 'README.md');
    if (!fs.existsSync(readme) || !fs.statSync(readme).isFile()) {
      diagnostics.push(diagnostic('warning', 'release-readme-recommended', `releases/${release}`,
        `Release ${release} has no release-local README.md.`));
    }

    for (const item of await editorSetupDiagnostics(rawInfo, releaseDir)) {
      diagnostics.push(diagnostic(item.severity, 'editor-not-published', infoFile, item.message));
    }

    const panelsDir = path.join(releaseDir, 'panels');
    if (fs.existsSync(panelsDir)) {
      const panels = await discoverCustomPanels(releaseDir, '', { copyAssets: false });
      const panelDiagnostics = [
        ...panels.diagnostics,
        ...validateCustomPanelReferences(rawInfo, panels.panels),
      ];
      for (const item of panelDiagnostics) {
        diagnostics.push(diagnostic(
          item.severity === 'error' ? 'error' : 'warning',
          'custom-panels',
          `releases/${release}/${item.path || 'panels'}`,
          item.message,
        ));
      }
    }
    const included = includedUf2ByRelease.get(release) || [];
    const allUf2 = releaseFiles.filter(isUf2);
    if (!allUf2.length) {
      diagnostics.push(diagnostic('warning', 'uf2-required', `releases/${release}`,
        `No UF2 firmware file exists anywhere under releases/${release}/.`));
    } else {
      const groups = new Map();
      for (const file of allUf2) {
        const hash = hashFile(file);
        const relative = posix(path.relative(root, file));
        const list = groups.get(hash) || [];
        list.push(relative);
        groups.set(hash, list);
      }
      const includedSet = new Set(included);
      for (const files of groups.values()) {
        if (files.length < 2 || !files.some(file => includedSet.has(file))) continue;
        diagnostics.push(diagnostic('warning', 'duplicate-uf2', files.find(file => includedSet.has(file)) || files[0],
          `Byte-identical UF2 files found: ${files.sort().join(', ')}.`));
      }
    }

    for (const cmakeFile of releaseFiles.filter(file => path.basename(file).toLowerCase() === 'cmakelists.txt')) {
      const source = fs.readFileSync(cmakeFile, 'utf8');
      if (!cmakeUsesPicoSdk(source) || cmakeHasXosc64(source) || customBoardHasXosc64(source, releaseFiles)) continue;
      const relative = posix(path.relative(root, cmakeFile));
      diagnostics.push(diagnostic('warning', 'pico-xosc64-recommended', relative,
        'Pico SDK CMakeLists.txt should define PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64 in target_compile_definitions().'));
    }
  }

  return diagnostics;
}

/** Parse `git diff --name-status -z` output. */
export function parseNameStatusZ(buffer) {
  const fields = buffer.toString('utf8').split('\0');
  if (fields.at(-1) === '') fields.pop();
  const changes = [];
  for (let index = 0; index < fields.length;) {
    const status = fields[index++];
    if (/^[RC]/.test(status)) {
      changes.push({ status, oldPath: posix(fields[index++]), path: posix(fields[index++]) });
    } else {
      changes.push({ status, path: posix(fields[index++]) });
    }
  }
  return changes;
}
