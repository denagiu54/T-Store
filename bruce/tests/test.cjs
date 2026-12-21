/* Host tests for the actual Bruce app; all SD and HTTP operations are mocked. */
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const create = require('../T-Store.js');
let checks = 0;
function ok(value, message) { checks++; assert.ok(value, message); }
function eq(actual, expected) { checks++; assert.deepEqual(actual, expected); }
function throws(fn, pattern) { checks++; assert.throws(fn, pattern); }
const A = 'a'.repeat(40), B = 'b'.repeat(40), C = 'c'.repeat(40), D = 'd'.repeat(40);
const data = {
    'apps/game.js': Buffer.from('throw new Error("downloaded scripts must never run");\n'),
    'apps/assets/icon.png': Buffer.from([0x89, 0x50, 0x4e, 0x47, 0, 0xff, 0x80, 0x01]),
    'apps/LICENSE': Buffer.from('Test-only license fixture\n'),
    'README.md': Buffer.from('Repository fixture\n')
};
function node(path, folder, size) {
    return {path, type: folder ? 'tree' : 'blob', mode: folder ? '040000' : '100644', sha: folder ? B : C, size};
}
function harness(options = {}) {
    const files = new Map([['/', {path: '/', dir: true}]]);
    const requests = [], writes = [], views = [];
    const ui = [...(options.ui || [])], inputs = [...(options.inputs || [])];
    let responseStatus = 200, escape = false, writeFail = '', corrupt = false, race = false;
    const key = p => p.toLowerCase();
    function path(spec) {
        eq(spec.fs, 'sd'); // Every operation must explicitly target SD, never LittleFS.
        ok(spec.path.startsWith('/'));
        return spec.path;
    }
    function put(p, bytes, dir = false) { files.set(key(p), {path: p, dir, bytes: Buffer.from(bytes || [])}); }
    function list(p) {
        const entry = files.get(key(p));
        if (!entry || !entry.dir) throw Error('Directory missing: ' + p);
        const prefix = p === '/' ? '/' : p + '/';
        return [...files.values()].filter(e => e.path !== p && key(e.path).startsWith(key(prefix)) && !e.path.slice(prefix.length).includes('/'))
            .map(e => ({name: e.path.slice(prefix.length), size: e.bytes ? e.bytes.length : 0, isDirectory: e.dir}));
    }
    const storage = {
        spaceSDCard() { return {total: 32 * 1024 * 1024, free: options.freeKiB === undefined ? 100000 : options.freeKiB, used: 0}; },
        readdir(spec) { return list(path(spec)); },
        mkdir(spec) { const p = path(spec); if (files.has(key(p))) return false; put(p, [], true); return true; },
        read(spec, binary) {
            const p = path(spec), f = files.get(key(p));
            if (!f || f.dir) throw Error('File missing');
            let bytes = Buffer.from(f.bytes);
            if (corrupt && p.endsWith('/file.part') && bytes.length) bytes[0] ^= 1;
            return binary ? new Uint8Array(bytes) : bytes.toString('utf8');
        },
        write(spec, bytes, mode) {
            const p = path(spec); writes.push(p);
            if (writeFail && p.includes(writeFail)) return false;
            ok(files.get(key(p.slice(0, p.lastIndexOf('/')) || '/'))?.dir);
            const previous = files.get(key(p));
            const value = typeof bytes === 'string' ? Buffer.from(bytes, 'utf8') : Buffer.from(bytes);
            put(p, mode === 'append' && previous ? Buffer.concat([previous.bytes, value]) : value);
            return true;
        },
        remove(spec) { return files.delete(key(path(spec))); },
        rename(spec, destination) {
            const p = path(spec), source = files.get(key(p));
            if (race && destination.endsWith('/game.js')) { put(destination, 'user data'); race = false; }
            // Mirrors ESP-IDF FAT f_rename: existing destinations must not be replaced.
            if (!source || files.has(key(destination))) return false;
            files.delete(key(p)); files.set(key(destination), {...source, path: destination}); return true;
        }
    };
    const fixtureTree = [node('game.js', false, data['apps/game.js'].length), node('assets', true),
        node('LICENSE', false, data['apps/LICENSE'].length), node('native.fap', false, 40), node('main.cpp', false, 40),
        {...node('link.js', false, 40), mode: '120000'}, node('../escape.js', false, 40), node('large.js', false, 100000)];
    const api = {
        storage,
        wifi: {
            connected() { return true; }, connectDialog() { return true; },
            httpFetch(url, options2) {
                requests.push(url);
                eq(options2.method, 'GET'); ok(url.startsWith('https://'));
                let body;
                if (url.includes('/search/repositories?')) body = {total_count: 7, items: [{full_name: 'owner/repo', description: 'Repository fixture'}]};
                else if (url.endsWith('/repos/owner/repo')) body = {default_branch: 'main'};
                else if (url.includes('/git/ref/heads/main')) body = {object: {type: 'commit', sha: A}};
                else if (url.includes('/git/trees/' + A)) body = {truncated: false, tree: [node('apps', true), node('README.md', false, data['README.md'].length)]};
                else if (url.includes('/git/trees/' + B)) body = {truncated: false, tree: url.includes('recursive=1') ?
                    [...fixtureTree, node('assets/icon.png', false, data['apps/assets/icon.png'].length)] : fixtureTree};
                else if (url.startsWith('https://raw.githubusercontent.com/owner/repo/' + A + '/')) {
                    const relative = decodeURIComponent(url.split('/' + A + '/')[1]);
                    ok(Object.hasOwn(data, relative));
                    body = new Uint8Array(data[relative]);
                    if (options.cancelAfterRequest) escape = true;
                } else throw Error('Unexpected HTTP URL: ' + url);
                return {status: responseStatus, body: body instanceof Uint8Array ? body : JSON.stringify(body)};
            }
        },
        dialog: {
            choice(menu) { const answer = ui.shift() || 'exit'; ok(menu.some(pair => pair[1] === answer), 'Unexpected UI selection: ' + answer); return answer; },
            viewText(text, title) { views.push({text, title}); }
        },
        keyboard: {keyboard() { return inputs.shift() || ''; }, getEscPress() { return escape; }},
        display: {fill() {}, setTextSize() {}, setTextColor() {}, drawText() {}}, gc() {}
    };
    const app = create(api);
    return {app, api, files, requests, writes, views, put, init() { app.initialize(); }, setStatus(s) {responseStatus = s;},
        setWriteFail(s) {writeFail = s;}, corrupt() {corrupt = true;}, race() {race = true;}};
}

const h = harness(); h.init();
ok(h.app.safeRepo('owner/repo')); ok(!h.app.safeRepo('https://github.com/owner/repo'));
for (const path of ['../escape.js', '/absolute.js', 'a//b.js', 'a/../b.js', 'a/%2e%2e/b.js', 'a\\b.js', 'a/evil.js.', '.git/config', 'a/b\n.js']) ok(!h.app.safePath(path, false));
ok(h.app.safePath('apps/My Game/assets/icon.png', false));
ok(h.app.safeDestination('/BruceJS')); ok(!h.app.safeDestination('/apps_data/tstore-bruce/downloads'));
ok(!h.app.safeDestination('/APPS_DATA/TSTORE-BRUCE'));
ok(!h.app.safeDestination('/Apps_Data/TStore-Bruce/downloads'));
for (const extension of ['.fap', '.bin', '.elf', '.exe', '.py', '.cpp', '.sh', '.zip']) ok(!h.app.supported('test' + extension));
ok(h.app.supported('Game.js')); ok(h.app.supported('LICENSE'));
for (const n of [0, 1, 3, 55, 56, 63, 64, 65, 257, 98304]) {
    const bytes = Buffer.alloc(n); for (let i = 0; i < n; i++) bytes[i] = i & 255;
    eq(h.app.sha256(new Uint8Array(bytes)), crypto.createHash('sha256').update(bytes).digest('hex'));
}
throws(() => h.app.parseJSON('['.repeat(13) + '0' + ']'.repeat(13)), /nesting/);
throws(() => h.app.parseJSON(' '.repeat(65537)), /64 KiB/);
throws(() => h.app.parseJSON('{"x":1} garbage'), /JSON|Unexpected/);
const result = h.app.search('Bruce games', 1); eq(result.items[0].repo, 'owner/repo');
ok(h.requests[0].includes('Bruce%20games'));
const repo = h.app.openRepo('owner/repo'); eq(repo.commit, A);
const nodes = h.app.tree(repo.repo, B, 'apps', false);
ok(!nodes.some(n => n.path.includes('escape') || n.path.includes('link.js')));
const callsBeforeCachedRead = h.requests.length;
h.app.tree(repo.repo, B, 'apps', false); eq(h.requests.length, callsBeforeCachedRead);
const plan = h.app.plan(repo, {sha: B, prefix: 'apps'});
eq(plan.files.map(f => f.path), ['apps/game.js', 'apps/LICENSE', 'apps/assets/icon.png']);
eq(h.app.destinationFor(plan.files[0], 'apps'), '/Downloads/T-Store/apps/game.js');
eq(h.app.destinationFor(plan.files[0], plan.files[0].path), '/Downloads/T-Store/game.js');
const copied = h.app.copy(repo, plan); eq(copied.copied, 3);
eq(Buffer.from(h.files.get('/downloads/t-store/apps/assets/icon.png').bytes), data['apps/assets/icon.png']);
eq(Buffer.from(h.files.get('/downloads/t-store/apps/game.js').bytes), data['apps/game.js']);
ok(!h.files.has('/downloads/t-store/apps/native.fap'));
ok(!h.files.has('/apps_data/tstore-bruce/downloads/file.part'));
const receipts = h.files.get('/apps_data/tstore-bruce/downloads.jsonl').bytes.toString().trim().split('\n').map(JSON.parse);
eq(receipts.length, 3); eq(receipts[0].publisherVerified, false);
eq(receipts[0].sha256, crypto.createHash('sha256').update(data['apps/game.js']).digest('hex'));
const callsBeforeExisting = h.requests.length;
eq(h.app.copy(repo, plan).existing, 3); eq(h.requests.length, callsBeforeExisting);
h.app.state.offline = true;
eq(h.app.search('Bruce games', 1).items[0].repo, 'owner/repo');
eq(h.app.openRepo('owner/repo').commit, A);
ok(h.app.tree(repo.repo, B, 'apps', false).length > 0);
throws(() => h.app.tree(repo.repo, D, 'uncached', false), /not cached/);
throws(() => h.app.copy(repo, plan), /Offline/);
h.app.state.offline = false; h.setStatus(403); throws(() => h.app.search('new query', 1), /rate limit/);

function prepared(options) {
    const target = harness(options); target.init();
    const r = target.app.openRepo('owner/repo');
    const p = target.app.plan(r, {sha: B, prefix: 'apps'});
    return {target, r, p};
}
const broken = prepared(); broken.target.corrupt();
throws(() => broken.target.app.copy(broken.r, broken.p), /SHA-256/);
ok(!broken.target.files.has('/downloads/t-store/apps/game.js'));
ok(!broken.target.files.has('/apps_data/tstore-bruce/downloads/file.part'));
const writeFailure = prepared(); writeFailure.target.setWriteFail('file.part');
throws(() => writeFailure.target.app.copy(writeFailure.r, writeFailure.p), /write failed/);
ok(!writeFailure.target.files.has('/downloads/t-store/apps/game.js'));
const race = prepared(); race.target.race();
throws(() => race.target.app.copy(race.r, race.p), /existing files were preserved/);
eq(race.target.files.get('/downloads/t-store/apps/game.js').bytes.toString(), 'user data');
const cancelled = prepared({cancelAfterRequest: true});
eq(cancelled.target.app.copy(cancelled.r, cancelled.p).cancelled, true);
ok(!cancelled.target.files.has('/downloads/t-store/apps/game.js'));
const full = prepared({freeKiB: 1});
throws(() => full.target.app.copy(full.r, full.p), /free space/);
const malformed = prepared(); malformed.p.files[0].path = '../escape.js';
throws(() => malformed.target.app.copy(malformed.r, malformed.p), /Unsupported/);
const restored = create(h.api); restored.initialize(); eq(restored.state.recent[0].repo, 'owner/repo');

// Exercise the real top-level menu path: open repo -> folder -> plan -> confirm -> copy -> back.
const ui = harness({ui: ['open', 'item:0', 'folder', 'copy', 'back', 'back', 'exit'], inputs: ['owner/repo']});
ui.app.run();
ok(ui.files.has('/downloads/t-store/apps/game.js'));
ok(ui.views.some(v => v.title === 'Copy complete'));
ok(ui.views.some(v => v.text.includes('never run automatically')));
eq(ui.requests.filter(url => url.includes('archive') || url.endsWith('.git')).length, 0);
console.log('PASS: ' + checks + ' assertions; actual Bruce T-Store app with mocked Bruce 1.17 APIs.');
