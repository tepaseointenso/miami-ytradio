#!/usr/bin/env python3
"""Runs the radio inject cave (the bytes of vendor/vipatch/ri_cave.h) in an x86 emulator with a pretend game mixer.
pip install unicorn; python3 tests/test_inject.py [another ri_cave.h]"""
import re, struct, sys
from unicorn import Uc, UC_ARCH_X86, UC_MODE_64
from unicorn.x86_const import UC_X86_REG_RSP, UC_X86_REG_RDI, UC_X86_REG_RAX

path = sys.argv[1] if len(sys.argv) > 1 else __file__.rsplit('/', 2)[0] + '/vendor/vipatch/ri_cave.h' if '/' in __file__ else 'vendor/vipatch/ri_cave.h'
code = bytes.fromhex(re.search(r'RI_CAVE_HEX\[\] = "([0-9a-f]+)"', open(path).read()).group(1))
CAVE, RS, RIX, RING = 0xE802800, 0xE804E00, 0xE802C80, 0x20000000
GLOB, OUTG, MIX, WP, STK, END = 0x30000000, 0x30004000, 0x30008000, 0x30010000, 0x30020000, 0x30030000
u = Uc(UC_ARCH_X86, UC_MODE_64)
for a, n in ((0xE800000, 0x10000), (RING, 0x50000), (0x30000000, 0x40000), (0x604000, 0x1000), (0xE7BB000, 0x1000), (0xDD42000, 0x1000)): u.mem_map(a, n)
u.mem_write(CAVE, code)
u.mem_write(0x6049F0, b'\xb0\x01\xc3')                      # the game's GenerateFrame: mov al, 1; ret
u.mem_write(0xE7BB860, struct.pack('<Q', GLOB)); u.mem_write(0xDD42B98, struct.pack('<Q', OUTG)); u.mem_write(OUTG + 0x28, struct.pack('<Q', MIX))
u.mem_write(RS, struct.pack('<QQIIIIfIII', 0, RING, 0, 0, 52, 0, 1 / 32768, 0, 1, 0x44415249))
u.mem_write(WP + 0x34, struct.pack('<H', 52)); u.mem_write(WP + 0x78, struct.pack('<H', 2)); u.mem_write(WP + 8, struct.pack('<HH', 0, 1))
wpos = clock = 0

def push(n):
    global wpos
    for i in range(0, n):
        u.mem_write(RING + 0xC00 + ((wpos + i) & 65535) * 4, b'\x00\x40\x00\x40')     # 0.5 on both channels
    wpos += n; u.mem_write(RS + 0x10, struct.pack('<I', wpos & 0xffffffff))

def tick(players):
    """one mixer tick: the left channel of every wave player of the station, added up"""
    global clock
    clock += 1; u.mem_write(GLOB + 0x1548, struct.pack('<I', clock)); out = [0.0] * 256
    for _ in range(players):
        u.mem_write(STK, struct.pack('<Q', END)); u.reg_write(UC_X86_REG_RSP, STK); u.reg_write(UC_X86_REG_RDI, WP)
        u.emu_start(CAVE, END)
        assert u.reg_read(UC_X86_REG_RAX) & 0xff == 1 and u.reg_read(UC_X86_REG_RSP) == STK + 8
        out = [a + b for a, b in zip(out, struct.unpack('<256f', u.mem_read(MIX, 1024)))]
    return out

fails = 0
def check(ok, what):
    global fails
    if not ok: fails += 1; print('FAIL:', what)

u.mem_write(RS + 0x18, struct.pack('<I', 0xFFFF)); u.mem_write(WP + 0x34, b'\xff\xff'); u.mem_write(MIX, struct.pack('<f', 9) * 256)
check(tick(1)[0] == 9, "a sound of no station is touched while there is no target")
u.mem_write(RS + 0x18, struct.pack('<I', 52)); u.mem_write(WP + 0x34, struct.pack('<H', 52))
push(1000); check(max(tick(1)) == 0, 'plays before enough is queued')
push(20000); b = tick(1); check(b[0] == 0 and b[255] > 0.49, 'no fade in')
b = tick(1); check(abs(b[0] - .5) < 1e-3 and abs(b[255] - .5) < 1e-3, 'steady level')
last = 1; worst = 0
for n in (1, 2, 2, 1, 1, 18, 18, 18, 1, 1, 3, 40, 40, 1):
    push(256); b = tick(n); worst = max(worst, max(b))
    if n == last: check(abs(b[128] - .5) < 1e-3, '%d players: level %.2f' % (n, b[128]))
    last = n
print('changing number of players: loudest sum %.2f (one player: 0.50)' % worst); check(worst < .501, 'sum above the level')
on = starts = played = 0; prev = tick(1)[255]; jump = 0       # a slow producer: 200 frames for every 256 played
for _ in range(1500):
    push(200); b = tick(1); now = max(b) > 0; starts += now and not on; on = now; played += now
    for x in b: jump = max(jump, abs(x - prev)); prev = x
print('slow producer: %d of 1500 blocks with sound, in %d stretches, largest step %.3f' % (played, starts, jump))
check(starts < 60, 'choppy'); check(jump < .01, 'clicks')
r = struct.unpack('<IIII', u.mem_read(RIX, 16)); check(r[3] == 40, 'max players %d' % r[3])
print('inject: %s' % ('%d FAILED' % fails if fails else 'all passed')); sys.exit(fails != 0)
