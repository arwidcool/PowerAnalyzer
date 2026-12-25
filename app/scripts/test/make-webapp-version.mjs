// A second version of a card image for the update tests: copies <src> to <out>, marks APP.JS with the version (one
// comment line at the end), rewrites the APP.JS ?v= hash in INDEX.HTM and writes PA.VER with the new version, sizes
// and sha256. The result is a valid web app, only the version differs.
//   node scripts/test/make-webapp-version.mjs <src dist-sd> <out> <version>
import { readdirSync, readFileSync, writeFileSync, mkdirSync, rmSync, copyFileSync } from 'node:fs';
import { join } from 'node:path';
import { createHash } from 'node:crypto';

const [src, out, version] = process.argv.slice(2);
if (!src || !out || !version) { console.error('make-webapp-version <src> <out> <version>'); process.exit(2); }
const sha = b => createHash('sha256').update(b).digest('hex');
rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });
for (const f of readdirSync(src)) copyFileSync(join(src, f), join(out, f));
const ver = JSON.parse(readFileSync(join(out, 'PA.VER'), 'utf8'));
const js = Buffer.concat([readFileSync(join(out, 'APP.JS')), Buffer.from(`\n// web app ${version}\n`)]);
writeFileSync(join(out, 'APP.JS'), js);
const html = readFileSync(join(out, 'INDEX.HTM'), 'utf8').replace(/APP\.JS\?v=[0-9a-f]{8}/g, `APP.JS?v=${sha(js).slice(0, 8)}`);
writeFileSync(join(out, 'INDEX.HTM'), html);
ver.version = version;
ver.built = new Date().toISOString();
for (const f of ver.files) { const b = readFileSync(join(out, f.file)); f.bytes = b.length; f.sha256 = sha(b); }
writeFileSync(join(out, 'PA.VER'), JSON.stringify(ver, null, 1));
console.log(`${out}: web app ${version}, ${ver.files.length} files`);
