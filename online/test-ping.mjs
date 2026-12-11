// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
// The lobby's and the waiting room's ping guesses. Run with node online/test-ping.mjs; no deployed service needed.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
const source = await readFile(new URL('./src/index.js', import.meta.url), 'utf8');
const worker = (await import('data:text/javascript;base64,' + Buffer.from(source).toString('base64')));
const { Match, Lobby, Room } = worker;
const objects = new Map();
function namespace(make) {
  return { idFromName: (x) => x, get: (id) => { if (!objects.has(make) ) objects.set(make, new Map());
    const m = objects.get(make); if (!m.has(id)) m.set(id, make(id)); const o = m.get(id); return { fetch: (url, init) => o.fetch(new Request(url, init)) }; } };
}
const env = {};
const state = () => { const d = new Map(); return { storage: { get: async k => structuredClone(d.get(k)), put: async (k, v) => d.set(k, structuredClone(v)),
  deleteAll: async () => d.clear(), setAlarm: async () => {} } }; };
env.MATCHES = namespace(() => new Match(state(), env));
env.LOBBIES = namespace(() => new Lobby(state()));
env.ROOMS = namespace(() => new Room(state(), env));
env.STATS = { idFromName: (x) => x, get: () => ({ fetch: async () => new Response('{}') }) };
async function request(path, body, cf) {
  const asked = new Request('https://online.test' + path, body === undefined ? {} : { method: 'POST', body: JSON.stringify(body) });
  if (cf) Object.defineProperty(asked, 'cf', { value: cf });
  const pending = [];
  const response = await worker.default.fetch(asked, env, { waitUntil: (p) => pending.push(p) });
  await Promise.all(pending);
  return { status: response.status, body: await response.json() };
}
const dallas = { latitude: '32.78', longitude: '-96.80' }, newYork = { latitude: '40.71', longitude: '-74.01' };
const about = { game: 'sfiii3', title: 'SF III', build: 'b', version: 'v', protocol: 3 };

// the lobby
const hosted = await request('/v1/host', { ...about, addresses: ['127.0.0.1:7000'], listed: true, name: 'Host', where: { lat: 0, lon: 100 } }, dallas);
assert.equal(hosted.status, 200);
const near = (await request('/v1/lobby/sfiii3?protocol=3', undefined, { latitude: '32.90', longitude: '-97.04' })).body.matches[0];
assert.ok(near.ping >= 10 && near.ping < 15, `near: ${near.ping}`);
const far = (await request('/v1/lobby?protocol=3', undefined, newYork)).body.matches[0];
assert.ok(far.ping > 40 && far.ping < 60, `far: ${far.ping}`);
const checked = await request('/v1/room', { secret: '0123456789abcdef0123', name: 'Me', games: ['sfiii3'], protocol: 3, version: 'v', lobby: true }, newYork);
assert.equal(checked.body.matches[0].ping, far.ping);
assert.equal('ping' in (await request('/v1/lobby?protocol=3')).body.matches[0], false);
for (const text of [JSON.stringify(near), JSON.stringify(far), JSON.stringify(checked.body)]) {
  assert.doesNotMatch(text, /lat|lon|where|32\.8|96\.8/);
}
await request('/v1/host', { ...about, addresses: ['127.0.0.1:7001'], listed: true, name: 'Nowhere' });
const both = (await request('/v1/lobby?protocol=3', undefined, newYork)).body.matches;
assert.equal('ping' in both.find((m) => m.name === 'Nowhere'), false);

// the waiting room
const here = (secret, name, cf, more = {}) => request('/v1/room', { secret: secret.repeat(20), name, games: ['sfiii3'], protocol: 3, version: 'v', ...more }, cf);
await here('a', 'Dallas', dallas, { where: { lat: 0, lon: 100 } });
await here('c', 'Unplaced', undefined);
await here('d', 'Behind', newYork, { version: 'older' });
const seen = (await here('b', 'New York', newYork)).body;
const dal = seen.players.find((p) => p.name === 'Dallas');
assert.ok(dal.ping > 40 && dal.ping < 60, `dallas: ${dal.ping}`);
assert.equal('ping' in seen.players.find((p) => p.name === 'Unplaced'), false);
assert.ok(seen.others[0].ping >= 10 && seen.others[0].ping < 15, `others: ${seen.others[0].ping}`);
assert.equal((await here('a', 'Dallas', dallas)).body.players.find((p) => p.name === 'New York').ping, dal.ping);
assert.doesNotMatch(JSON.stringify(seen), /lat|lon|where|32\.7|96\.8|40\.7/);
console.log('ok: lobby and waiting room ping guesses, and nobody\'s place in any answer');
