#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of sf3comp.
"""The training dummy's Record and Replay (cps3recomp/fight/training.cpp), played through in a fighting game and judged frame by
frame: a recording made with player 1's controls must come back as the same moves. No window, no GPU; translated code or not.

    tools/check_dummy.py [GAME...]      each game named (none: every game with a dummy); make check-dummy [GAME=<id>]
    tools/check_dummy.py --self-test    its judging, on made-up frames (no game needed; make check runs it)

    --rom DIR     the game's ROM set (one game, a zip or a folder)      --roms DIR     where every game's set is (../cps3-roms)
    --program P   the game's program (one game; build/<id>/<id>)   --programs P   the same for each game, {} its id
    --jobs N      games at a time (3)                              --out DIR      logs and states (work/check-dummy)

A training session is started and a state kept once the two may move. From it:
  record   the menu's Record switched on and player 1's controls worked: down, a jump, a step back and
           one forward, a crouch, a quarter circle and four attacks (the last two the same), down. Player 2 must be given every press on its frame,
           and jump and attack; the recording must be as long as what was pressed. Another state is kept, the recording in it
  replay   three passes over from that state: every press on its frame (left and right turned round while the dummy
           stands on player 1's other side), its jump as high as recorded on every frame. Then the same frames with the dummy left to player 2's
           own pad, which presses the recording: main RAM must be the same, byte for byte, through all three passes
  later    the replay begun 1, 2 and 3 frames later (a game that reads the stick only every few frames answers a replay
           off that beat otherwise): off the ground, in each move and moved across on the recording's frames, and both
           fighters where they are in the replay begun on time
  side     the dummy on player 1's other side: the presses turned round, the jump as recorded, the first step back going
           the other way
  restart  Start over in the middle of a replay: once the two may move again the replay is from its first press, whole
  loaded   a state kept in the middle of a recording, loaded: nothing goes on recording, and what was made of it plays
Exits 0 if every game passed."""
import argparse
import concurrent.futures
import os
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
RIGHT, LEFT, DOWN, UP, A, B, C = 1, 2, 4, 8, 0x10, 0x20, 0x80  # (machine/inputs: three attacks, two punches and a kick)
RECORD, REPLAY = 'dummy_record', 'dummy_replay'  # (the menu's rows)
FREE = 0  # (fight::Doing: 1 to 3 are a move's start-up, active and recovery frames)
RECORDING, PLAYING = 1, 2
PAUSE = 60  # (between two passes of a replay: training.cpp's kReplayPause)
LINE = re.compile(r'^dummy-frame \d+ fight (\d) mode (\d) slot \d at (\d+) len (\d+) held \w+ one (\w+) two (\w+) x (-?\d+) (-?\d+) '
                  r'y (-?\d+)\.(\w+) act (\d) (\d) ram (\w+)', re.M)
KEYS = ('fight', 'mode', 'at', 'len', 'one', 'two', 'x1', 'x2', 'y', 'part', 'act1', 'act', 'ram')

# What is recorded: the frame from the recording's first, for how many, and what is held (the dummy stands on the right:
# left is towards player 1). It ends as it begins, with a tap of down once the last attack is over. The kick is pressed twice: in the
# JoJo games it is the Stand's button, which calls the Stand out and sends it back, and a pass that began with the other of the
# two would be other moves (a jump with the Stand out is another jump), as it would by hand
MOVES = [(30, 3, DOWN), (60, 4, UP), (150, 20, RIGHT), (190, 20, LEFT), (230, 30, DOWN), (290, 4, DOWN), (294, 4, DOWN | LEFT),
         (298, 6, LEFT), (301, 3, LEFT | A), (400, 3, B), (470, 3, C), (600, 3, C), (680, 3, DOWN)]
FIRST = MOVES[0][0]
LENGTH = MOVES[-1][0] + MOVES[-1][1]
PASS = LENGTH - FIRST  # (a replay starts at the first press)
CUT = 3  # (the recording a state is kept in the middle of: this many of the moves)
LEAD = 40  # (frames of a run before anything is pressed)
SIDE_FRAMES = 480
# The ways to the dummy's other side, tried in turn: who holds what (player 1, the dummy on player 2's own controls) and
# for how many frames; then left to stand
SIDES = [((UP | RIGHT, 0), n) for n in (110, 60, 200, 330)] + [((UP | RIGHT, UP | LEFT), n) for n in (60, 110, 160)] + \
        [((0, UP | LEFT), n) for n in (110, 200, 330)] + [((RIGHT, UP | LEFT), n) for n in (110, 200, 330)]


def held(n, moves=MOVES):
    bits = 0
    for start, count, press in moves:
        if start <= n < start + count:
            bits |= press
    return bits


def turned(bits):
    sides = bits & (LEFT | RIGHT)
    return bits ^ (LEFT | RIGHT) if sides in (LEFT, RIGHT) else bits


def expected(log, begin, first=FIRST, count=PASS, moves=MOVES):
    """What player 2 must be given on each frame of a pass from `begin`: the recording from `first` on, turned round while the
    dummy stands left of player 1"""
    return [held(first + n, moves) if log[begin + n]['x2'] >= log[begin + n]['x1'] else turned(held(first + n, moves)) for n in range(count)]


def runs(frames):
    """[3, 4, 5, 9] as 3-5, 9 (the first few)"""
    out = []
    for n in frames:
        if out and out[-1][1] == n - 1:
            out[-1][1] = n
        else:
            out.append([n, n])
    return ', '.join(f'{a}-{b}' if a != b else str(a) for a, b in out[:4]) + (' ...' if len(out) > 4 else '')


class Judge:
    """One game's parts and what was wrong with each. `recording`: the frames of the recording from its first press; `on_time`: the
    replay's first pass"""

    def __init__(self):
        self.bad, self.lines, self.recording, self.on_time = [], [], [], []

    def say(self, name, wrong, right=''):
        self.lines.append(f'    {name}: ' + (f"FAIL: {'; '.join(wrong)}" if wrong else f'ok{right and ": " + right}'))
        if wrong:
            self.bad.append(name)

    def presses(self, log, begin, first=FIRST, count=PASS, moves=MOVES):
        if len(log) < begin + count:
            return [f'only {len(log) - begin} frames of a pass of {count}']
        bad = [n for n, want in enumerate(expected(log, begin, first, count, moves)) if log[begin + n]['two'] != want]
        return [f'{len(bad)} frames with other presses than recorded ({runs(bad)})'] if bad else []

    def jump(self, log, begin):
        rec = self.recording
        if len(log) < begin + PASS:
            return []
        # Heights to the fraction the game keeps: the first jump of a round begins with another left over than those after it
        # (JoJo's Venture), and the same jump is a pixel lower then. On the ground the fraction does not matter
        up = lambda f: f['y'] * 0x10000 + f['part']
        ground = lambda f, start: f['y'] == start['y']
        bad = [n for n in range(PASS) if up(log[begin + n]) - up(log[begin]) != up(rec[n]) - up(rec[0]) and
               not (ground(log[begin + n], log[begin]) and ground(rec[n], rec[0]))]
        return [f'at another height than recorded in {len(bad)} frames ({runs(bad)})'] if bad else []

    def begins(self, log, where):
        found = next((n for n, f in enumerate(log) if f['mode'] == PLAYING), None)
        return [] if found == where else ['no replay' if found is None else f'the replay began {found - where} frames from where it must']

    def record(self, log, at, stopped):
        self.recording = log[at + FIRST:at + LENGTH]
        found = next((n for n, f in enumerate(log) if f['mode'] == RECORDING), None)
        wrong = [] if found == at else ['no recording' if found is None else f'the recording began {found - at} frames from where it must']
        wrong += self.presses(log, at, 0, LENGTH)
        if any(f['one'] & 0x3FF for f in log[at:at + LENGTH]):
            wrong.append("player 1's fighter was given the presses too")
        if log[stopped]['mode'] or log[stopped]['len'] != LENGTH:
            wrong.append(f"{log[stopped]['len']} frames kept of {LENGTH}, the dummy at {log[stopped]['mode']} once stopped")
        high = sum(f['y'] != self.recording[0]['y'] for f in self.recording)
        busy = sum(1 <= f['act'] <= 3 for f in self.recording)
        if not high or not busy:
            wrong.append(f'the dummy was off the ground for {high} frames and in moves for {busy}: nothing to judge a replay by')
        if not all(f['fight'] for f in log):
            wrong.append('not in a round throughout')
        self.say('record', wrong, f'{LENGTH} frames, {high} off the ground, {busy} in moves')

    def replay(self, log, by_hand, at):
        for n in range(3):
            begin = at + n * (PASS + PAUSE)
            self.say(f'replay, pass {n + 1}', (self.begins(log, at) if n == 0 else []) + self.presses(log, begin) + self.jump(log, begin))
        self.on_time = log[at:at + PASS]
        end = at + 3 * (PASS + PAUSE) - PAUSE
        bad = [n for n in range(end) if log[n]['ram'] != by_hand[n]['ram']]
        self.say("replay beside player 2's own pad", [f'the game is not the same in {len(bad)} frames of {end}, from {bad[0] - at} of the replay on'] if bad else [])

    def later(self, log, late, at):
        rec, wrong = self.recording, self.begins(log, at) + self.presses(log, at) + self.jump(log, at)
        if len(log) >= at + PASS:
            bad = [n for n in range(PASS) if log[at + n]['act'] != rec[n]['act']]
            if bad:
                wrong.append(f'in its moves on other frames than recorded ({runs(bad)})')
            # Its own way across (not its distance from player 1, whom its attacks knock back, from where that one stands now)
            moved = [abs((log[at + n]['x2'] - log[at]['x2']) - (rec[n]['x2'] - rec[0]['x2'])) for n in range(PASS)]
            if max(moved) > 1:
                wrong.append(f'up to {max(moved)} pixels from where it went as recorded, from frame {next(n for n in range(PASS) if moved[n] > 1)} on')
            # ... and the replay begun on time, from the same state: both fighters where they were in it, on every frame
            bad = [n for n in range(min(PASS, len(self.on_time))) if any(log[at + n][k] != self.on_time[n][k] for k in ('x1', 'x2', 'y', 'act'))]
            if bad or not self.on_time:
                wrong.append(f'not as the replay begun on time in {len(bad)} frames ({runs(bad)})')
        self.say(f'later, {late} frames', wrong)

    def side(self, log, at):
        wrong = self.begins(log, at) + self.presses(log, at) + self.jump(log, at)
        if log[at]['x2'] >= log[at]['x1']:
            wrong.append('the dummy is not on the other side')
        # The step back and the one forward: neither the way it went as recorded, and one at least the other way (as far
        # apart as the game lets them stand, there is no step back)
        if len(log) >= at + PASS:
            steps = [[f[b + start + count - FIRST]['x2'] - f[b + start - FIRST]['x2'] for f, b in ((self.recording, 0), (log, at))]
                     for start, count, _ in MOVES[2:4]]
            if any(a * b > 0 for a, b in steps) or not any(a * b < 0 for a, b in steps):
                wrong.append('not turned round: ' + ', '.join(f'{what} {b} pixels, {a} as recorded' for what, (a, b) in zip(('back', 'forward'), steps)))
        self.say('side', wrong)

    def restart(self, log, pressed):
        wrong, away = [], next((n for n in range(pressed, len(log)) if not log[n]['fight']), None)
        # (a game whose round is not left as it starts over goes on at once: its replay is from the first press then)
        # The replay's place in the recording as each frame ends is one past what it was given
        begin = next((n for n in range((away or pressed) + 1, len(log)) if log[n]['fight'] and log[n]['mode'] == PLAYING and log[n]['at'] == FIRST + 1), None)
        if begin is None:
            wrong.append('no replay from the first press after it')
        else:
            before = [n for n in range(away or begin, begin) if log[n]['fight'] and log[n]['two']]
            if before:
                wrong.append(f'presses before the first ({runs(before)})')
            wrong += self.presses(log, begin) + self.jump(log, begin)
        self.say('restart', wrong)

    def loaded(self, log, at):
        kept = MOVES[CUT - 1][0] + MOVES[CUT - 1][1]
        wrong = [] if not any(f['mode'] for f in log[1:at]) else ['recording or replaying went on after the state was loaded']
        wrong += self.begins(log[at - 5:], 5) + self.presses(log, at, FIRST, kept - FIRST, MOVES[:CUT])
        if len(log) > at and log[at]['len'] != kept:
            wrong.append(f"{log[at]['len']} frames kept of {kept}")
        self.say('loaded', wrong)


class Game(Judge):
    def __init__(self, game, program, rom, out):
        super().__init__()
        self.game, self.program, self.rom, self.out = game, Path(program).resolve(), Path(rom).resolve(), out.resolve()
        self.out.mkdir(parents=True, exist_ok=True)

    def run(self, name, frames, one=(), two=(), *more):
        """`one`, `two`: what each player presses, as MOVES; the log's frames"""
        edges = sorted({0} | {e for presses in (one, two) for start, count, _ in presses for e in (start, start + count)})
        movie = self.out / f'{name}.movie'
        movie.write_text(''.join(f'{n} {held(n, one):04x} {held(n, two):04x}\n' for n in edges))
        for old in ('settings.ini', f'{name}.ini', f'{name}.eeprom'):
            (self.out / old).unlink(missing_ok=True)
        command = [self.program, '--rom', self.rom, '--headless', '--frames', frames, '--movie', movie, '--settings', self.out / f'{name}.ini',
                   '--eeprom', self.out / f'{name}.eeprom', '--features', 'free_play', *more]
        done = subprocess.run(list(map(str, command)), cwd=self.out, capture_output=True, text=True, env=dict(os.environ, CPS3RECOMP_DUMMY_LOG='1'))
        (self.out / f'{name}.log').write_text(done.stdout + done.stderr)
        if done.returncode:
            raise RuntimeError(f'{name}: the program stopped: ' + (done.stderr.strip().splitlines() or ['nothing said'])[-1])
        return [dict(zip(KEYS, (int(v, 16) if k in ('one', 'two', 'part') else v if k == 'ram' else int(v) for k, v in zip(KEYS, row)))) for row in LINE.findall(done.stderr)]

    def state(self, name):
        return self.out / f'{name}.state'

    def play(self, name, frames, state, one=(), two=(), *more, save=None):
        """A run from a state, `save` = (frame, name) of one it keeps; its log's frames are the run's"""
        log = self.run(name, frames, one, two, '--features', 'training_mode', '--state-load', f'0:{self.state(state)}', *(['--state-save', f'{save[0]}:{self.state(save[1])}'] if save else []), *more)
        if len(log) != frames:
            raise RuntimeError(f'{name}: {len(log)} frames logged of {frames}')
        return log

    def to_the_fight(self):
        """A state 400 frames into a round of a training session, the two apart and still"""
        most = 9000
        mash = [(n, 3, A) for n in range(300, most, 20)]
        log = self.run('find', most, mash, (), '--keys', '5:ctraining_start')
        # (the log starts once a session does, and says every frame from there)
        found = next((n for n in range(len(log) - 200) if all(f['fight'] for f in log[n:n + 200])), None)
        if found is None:
            raise RuntimeError('no fight reached')
        begin = most - len(log) + found
        self.run('fight', begin + 405, [m for m in mash if m[0] < begin], (), '--keys', '5:ctraining_start',
                 '--state-save', f"{begin + 400}:{self.state('fight')}")

    def check(self):
        self.to_the_fight()
        # record, and a state in the middle of it
        begin = LEAD
        stop = begin + LENGTH + 40
        pressed = [(begin + s, c, b) for s, c, b in MOVES]
        self.record(self.play('record', stop + 60, 'fight', pressed, (), *switched((begin, RECORD, 1), (stop, RECORD, 0)), save=(stop + 40, 'recorded')), begin, stop + 5)
        cut = begin + MOVES[CUT - 1][0] + MOVES[CUT - 1][1] + 10
        self.play('cut', cut + 5, 'fight', [p for p in pressed if p[0] < cut], (), *switched((begin, RECORD, 1)), save=(cut, 'cut'))
        # replay, and by player 2's own pad
        at = LEAD
        frames = at + 3 * (PASS + PAUSE) + 10
        log = self.play('replay', frames, 'recorded', (), (), *switched((at, REPLAY, 1)))
        by_hand = [(at + n * (PASS + PAUSE) + f, 1, bits) for n in range(3) for f, bits in enumerate(expected(log, at + n * (PASS + PAUSE))) if bits]
        self.replay(log, self.play('hand', frames, 'recorded', (), by_hand), at)
        for late in (1, 2, 3):
            self.later(self.play(f'later{late}', at + late + PASS + 5, 'recorded', (), (), *switched((at + late, REPLAY, 1))), late, at + late)
        # the other side
        for who, count in SIDES:
            rest = self.play('side', SIDE_FRAMES, 'recorded', [(0, count, who[0])], [(0, count, who[1])])[-60:]
            if all(f['x2'] < f['x1'] - 8 and f['y'] == rest[0]['y'] and f['act'] == FREE for f in rest):
                at = SIDE_FRAMES
                self.side(self.play('side', at + PASS + 5, 'recorded', [(0, count, who[0])], [(0, count, who[1])], *switched((at, REPLAY, 1))), at)
                break
        else:
            self.say('side', ['no way found to the other side'])
        at = LEAD
        # Start over in the middle of a replay
        pressed = at + 150
        self.restart(self.play('restart', pressed + 1400 + PASS, 'recorded', (), (), '--keys', f'{at}:f{REPLAY}=1,{pressed}:ctraining_restart'), pressed)
        # the state from the middle of a recording
        at = 100
        self.loaded(self.play('loaded', at + 200, 'cut', (), (), *switched((at, REPLAY, 1))), at)


def fighters():
    """Every game here is a fighting game with a training session"""
    return sorted(p.parent.name for p in ROOT.glob('games/*/game.cfg'))


def rom_set(game):
    return re.search(r'^rom_set *= *(\S+)', (ROOT / 'games' / game / 'game.cfg').read_text(), re.M).group(1)


def switched(*rows):
    """The menu's rows switched on or off at those frames"""
    return ['--keys', ','.join(f'{frame}:f{row}={value}' for frame, row, value in rows)]


def self_test():
    """The judging on a made-up game that does what it is told, and on ones broken in the ways a replay has been"""
    def play(at, replayed, shift=0, drop=0, turn=True, beat=False, away=1, first=0, lead=None, mode=None):
        log = [dict(fight=1, mode=0, at=0, len=LENGTH, one=0, two=0, x1=100 if away > 0 else 250, x2=250 if away > 0 else 100, y=0, part=0, act1=0, act=0, ram='')
               for _ in range(at + LENGTH - first + PAUSE)]
        place = 0
        for n in range(first, LENGTH):
            bits = held(n - shift) & ~drop
            sent = turned(bits) if away < 0 and turn else bits
            place += ((sent & RIGHT) // RIGHT - (sent & LEFT) // LEFT) * 2
            late = int(beat)
            log[at + n - first].update(two=sent, mode=PLAYING if replayed else RECORDING, at=n + 1, y=20 * (64 + late <= n < 100 + late),
                                       act=2 * any(s <= n < s + 20 for s, _, b in MOVES if b & (A | B | C)), ram=str(sent))
            log[at + n - first]['x2'] += place
        return log

    def judged(**broken):
        it = Judge()
        it.record(play(LEAD, False), LEAD, LEAD + LENGTH + 5)
        same = play(LEAD, True, first=FIRST)
        it.on_time = play(LEAD, True, first=FIRST)[LEAD:LEAD + PASS]
        it.later(play(LEAD, True, first=FIRST, **broken), 1, LEAD)
        it.side(play(LEAD, True, first=FIRST, away=-1, **broken), LEAD)
        one = play(LEAD, True, first=FIRST, **broken)
        three = one + [dict(f) for _ in range(2) for f in one[LEAD:]]
        hand = same + [dict(f) for _ in range(2) for f in same[LEAD:]]
        it.replay(three, hand, LEAD)
        cut = play(LEAD, True, first=FIRST, **broken)
        restarted = cut[:LEAD + 200] + [dict(cut[0], fight=0)] * 30 + cut[LEAD:]
        it.restart(restarted, LEAD + 199)
        return it.bad

    wanted = [('as it should be', {}, lambda bad: not bad),
              ('a frame late', {'shift': 1}, lambda bad: {'later, 1 frames', 'side', 'replay, pass 1', "replay beside player 2's own pad", 'restart'} <= set(bad)),
              ('an attack dropped', {'drop': A}, lambda bad: {'later, 1 frames', 'side', 'replay, pass 3', 'restart'} <= set(bad)),
              ('not turned round', {'turn': False}, lambda bad: bad == ['side']),
              ("off the stick's beat", {'beat': True}, lambda bad: 'later, 1 frames' in bad)]
    failed = 0
    for name, broken, right in wanted:
        bad = judged(**broken)
        failed += not right(bad)
        print(f"  {'ok  ' if right(bad) else 'FAIL'} {name}: {', '.join(bad) or 'nothing'} found wrong")
    print('check_dummy self-test: ' + ('FAILED' if failed else 'ok'))
    return 1 if failed else 0


def one(game, program, rom, out):
    it = Game(game, program, rom, out)
    try:
        it.check()
    except (RuntimeError, OSError) as error:
        it.say('run', [str(error)])
    return it


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('games', nargs='*')
    parser.add_argument('--rom', type=Path)
    parser.add_argument('--roms', type=Path, default=ROOT / '../cps3-roms')
    parser.add_argument('--program', type=Path)
    parser.add_argument('--programs', default=str(ROOT / 'build/{}/{}'))
    parser.add_argument('--out', type=Path, default=ROOT / 'work/check-dummy')
    parser.add_argument('--jobs', type=int, default=3)
    parser.add_argument('--list', action='store_true', help='the games with a dummy, and no more')
    parser.add_argument('--self-test', action='store_true')
    args = parser.parse_args()
    if args.self_test:
        return self_test()
    every = fighters()
    if args.list:
        print('\n'.join(every))
        return 0
    for game in args.games:
        if game not in every:
            print(f'{game}: no dummy that records, nothing to check')
    games = [g for g in args.games or every if g in every]
    failed = []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for it in pool.map(lambda g: one(g, args.program or args.programs.replace('{}', g), args.rom or args.roms / f'{rom_set(g)}.zip', args.out / g), games):
            print(f"{it.game}: {'FAIL' if it.bad else 'ok'}")
            print('\n'.join(it.lines), flush=True)
            if it.bad:
                failed.append(f"{it.game} ({', '.join(it.bad)})")
    print(f'check_dummy: {len(games) - len(failed)} of {len(games)} games ok' + (f"; FAILED: {'; '.join(failed)}" if failed else ''))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
