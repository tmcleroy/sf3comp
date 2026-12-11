// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
// Invitations: the match's set shown to the invited player, and two players inviting each other at once.
// Run with node online/test-invites.mjs; no deployed service or game files needed.
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
const source = await readFile(new URL('./src/index.js', import.meta.url), 'utf8');
const { Match, Room } = await import('data:text/javascript;base64,' + Buffer.from(source).toString('base64'));
const room = new Room({}, {});
const stub = handler => ({ idFromName: x => x, get: () => ({ fetch: handler }) });
const env = { LOBBIES: stub(async () => new Response('{}')), STATS: stub(async () => new Response('{}')),
  ROOMS: stub((url, init) => room.fetch(new Request(url, init))) };
const info = { game:'sfiii3', build:'123', version:'test', protocol:8 };
const here = async secret => (await room.fetch(new Request('https://room/here', { method:'POST',
  body: JSON.stringify({ secret: secret.repeat(32), name: secret, games:[info.game], protocol:info.protocol, version:info.version }) }))).json();
const a = (await here('a')).id, b = (await here('b')).id;
let count = 0;
// (a host in a match of its own, by a code, inviting a player)
async function host(body) {
  const data = new Map();
  const storage = { get: async k => structuredClone(data.get(k)), put: async (k,v) => data.set(k, structuredClone(v)),
    deleteAll: async () => data.clear(), setAlarm: async () => {} };
  const match = new Match({ storage }, env);
  const code = ['AAAAA', 'BBBBB', 'CCCCC', 'DDDDD'][count++].replace(/./g, 'K').slice(0, 5) + 'ABCD'[count - 1];
  const made = await (await match.fetch(new Request('https://match/host?code=' + code, { method:'POST',
    body: JSON.stringify({ ...info, listed:false, addresses:['127.0.0.1:7845'], ...body }) }))).json();
  const poll = async () => (await match.fetch(new Request(`https://match/poll?secret=${made.secret}&active=0`))).json();
  return { code, poll, match };
}

// an invitation carries its match's set
const first = await host({ invite: b, from: a, set: 'FT3' });
let seen = await here('b');
assert.equal(seen.invitations.length, 1);
assert.equal(seen.invitations[0].code, first.code);
assert.equal(seen.invitations[0].set, 'FT3');

// two players inviting each other at once: the second host is told to join the first's match
const second = await host({ invite: a, from: b, set: 'Casual' });
const told = await second.poll();
assert.equal(told.invite, 'crossed');
assert.equal(told.join, first.code);
assert.deepEqual((await here('b')).invitations.map(i => i.code), [first.code], 'the first invitation still waits');
assert.deepEqual((await here('a')).invitations, [], 'a is not given the second');
assert.equal((await first.poll()).invite, undefined);
assert.equal((await first.match.fetch(new Request('https://match/join', { method:'POST',
  body: JSON.stringify({ ...info, addresses:['127.0.0.1:7100'] }) }))).status, 200, 'joining the first match works');

// invitations to other games don't cross
const other = await host({ invite: a, from: b, game: 'other' });
assert.notEqual((await other.poll()).invite, 'crossed');
console.log('ok: invitations carry the set; crossed invitations join the first match; other games do not cross');
