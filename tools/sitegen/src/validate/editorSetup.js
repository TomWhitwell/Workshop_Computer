// Check that a card's web editor will really appear on the site.

import fs from 'node:fs';
import path from 'node:path';
import { resolveWebConfig } from '../discover/webEditor.js';
import { normalizeYamlKey } from '../utils/strings.js';

const isFile = file => fs.lstatSync(file, { throwIfNoEntry: false })?.isFile() || false;

/**
 * Diagnostics for an editor that is declared or present in `cardDir` but would
 * not be published. The site's own lookup decides, so this cannot disagree
 * with the build.
 */
export async function editorSetupDiagnostics(info, cardDir) {
  const fields = {};
  for (const [key, value] of Object.entries(info || {})) fields[normalizeYamlKey(key)] = String(value ?? '').trim();
  const { editor = '', webentry = '' } = fields;
  const report = (severity, message) => [{ severity, path: 'Editor', key: 'Editor', message }];

  let web;
  try {
    web = await resolveWebConfig(info, cardDir, 'card', 'https://example.test/');
  } catch (error) {
    // The site build stops on these, which would block every card's deploy.
    return report('error', `The web editor would break the site build: ${error.message}`);
  }
  if (web.editorUrl || editor.toLowerCase() === 'none') return [];

  const strayIndex = isFile(path.join(cardDir, 'index.html'));
  if (!editor && !strayIndex) return [];
  const folder = editor.toLowerCase() || 'web';
  const fix = strayIndex
    ? `Move index.html from the card's main folder into ${folder}/.`
    : `Add ${folder}/${webentry || 'index.html'}, set web-entry if the page has another name, or use Editor: none.`;
  return report('warning', `The web editor won't appear on the site: ${folder}/${webentry || 'index.html'} doesn't exist. ${fix}`);
}
