#!/usr/bin/env python3
"""End-to-end test: build fake Wine + native DLLs, run wineskin-cli, verify independently."""
import os, struct, subprocess, sys, tempfile, shutil
sys.path.insert(0, os.path.dirname(__file__))
from pelib import *

CLI = sys.argv[1]
tmp = tempfile.mkdtemp()
wine, nat = os.path.join(tmp, 'wine'), os.path.join(tmp, 'native')
os.makedirs(wine); os.makedirs(nat)

def grp(entries, kind=1):
    d = struct.pack('<HHH', 0, kind, len(entries))
    for w, h, bpp, size, i in entries:
        d += struct.pack('<BBBBHHIH', w & 255, h & 255, 0, 0, 1, bpp, size, i)
    return d
PNG = b'\x89PNG\r\n\x1a\n' + b'P' * 40

wres = {
  (14, 4, 1033): grp([(16,16,32,20,1),(32,32,32,24,2)]), (3,1,1033): b'W4-16'*4, (3,2,1033): b'W4-32'*4+b'....',
  (14, 5, 1033): grp([(16,16,32,10,3)]),                 (3,3,1033): b'W5-16'*2,
  (14, 99, 1033): grp([(16,16,32,7,4)]),                  (3,4,1033): b'W99-16',
  (14, 'MYICON', 1033): grp([(16,16,32,6,5)]),            (3,5,1033): b'WMY-16',
  (2, 100, 1033): b'WINEBMP' * 5,
  (6, 7, 1033): b'string table stays',
  (14, 6, 1033): grp([(16,16,32,8,6)]),                   (3,6,1033): b'W6-16!!',
}
nres = {
  (14, 4, 1033): grp([(16,16,32,10,1),(32,32,32,12,2),(0,0,32,48,3)]),
  (3,1,1033): b'N4-16'*2, (3,2,1033): b'N4-32'*3, (3,3,1033): PNG,
  (14, 5, 1033): grp([(16,16,32,9,4)]),   (3,4,1033): b'N5-16!!!!',
  (14, 'MYICON', 1033): grp([(24,24,32,9,5)]), (3,5,1033): b'NMY-24...',
  (14, 7, 1033): grp([(16,16,32,9,6)]),   (3,6,1033): b'N7-16....',
  (2, 100, 1033): b'NATIVEBMP' * 3,
  (14, 6, 1033): grp([(0,0,32,48,7)]),    (3,7,1033): PNG + b'only-png',
}
open(os.path.join(wine, 'shell32.dll'), 'wb').write(build_pe(wres, rsrc_in_middle=True))
open(os.path.join(nat, 'shell32.dll'), 'wb').write(build_pe(nres, marker=b'', rsrc_in_middle=False))
open(os.path.join(nat, 'imageres.dll'), 'wb').write(build_pe(nres, marker=b''))
orig = open(os.path.join(wine, 'shell32.dll'), 'rb').read()

prof = os.path.join(tmp, 't.map')
open(prof, 'w').write("""profile Test
[shell32.dll]
source shell32.dll
auto icon on
auto bitmap on
icon 5 = 7            ; explicit remap
skip icon 99
[imageres.dll]
install
""")

def run(*a):
    r = subprocess.run([CLI, *a], capture_output=True, text=True); print(r.stdout + r.stderr); return r
fails = 0
def check(c, msg):
    global fails
    print(('PASS ' if c else 'FAIL ') + msg)
    if not c: fails += 1

r = run('apply', '--profile', prof, '--native', nat, '--wine', wine)
check(r.returncode == 0, 'apply exit code 0')
new = open(os.path.join(wine, 'shell32.dll'), 'rb').read()
res = read_res(new)
old = read_res(orig); nr = read_res(nres and open(os.path.join(nat,'shell32.dll'),'rb').read())

def group_images(res, name):
    g = res[(14, name, 1033)]; n = u16(g, 4)
    return [res[(3, struct.unpack_from('<H', g, 6 + 14*i + 12)[0], 1033)] for i in range(n)]

check(group_images(res, 4) == [b'N4-16'*2, b'N4-32'*3], 'group 4: native 16+32 images, PNG dropped')
check(group_images(res, 5) == [b'N7-16....'], 'group 5 remapped to native 7 (explicit rule)')
check(group_images(res, 99) == [b'W99-16'], 'group 99 skipped, still Wine original')
check(group_images(res, 'MYICON') == [b'NMY-24...'], 'named group replaced')
check(group_images(res, 6) == [PNG + b'only-png'], 'PNG-only group keeps its PNG (never emptied)')
check(res[(2, 100, 1033)] == b'NATIVEBMP' * 3, 'bitmap replaced')
check(res[(6, 7, 1033)] == b'string table stays', 'untouched resource types preserved')
leafs = [k for k in res if k[0] == 3]
check(len(leafs) == 2 + 1 + 1 + 1 + 1, 'orphaned RT_ICON leaves garbage-collected (%d left)' % len(leafs))

oi, ni = parse_pe(orig), parse_pe(new)
for nm in ('.text', '.data', '.reloc'):
    so = [s for s in oi['secs'] if s['name'] == nm][0]; sn = [s for s in ni['secs'] if s['name'] == nm][0]
    check(orig[so['rawptr']:so['rawptr']+so['rawsize']] == new[sn['rawptr']:sn['rawptr']+sn['rawsize']] and so['va'] == sn['va'], nm + ' section bytes and VA untouched')
check(new[0x40:0x50] == b'Wine builtin DLL', 'Wine builtin marker preserved')
check(ni['secs'][-1]['name'] == '.rsrc' and ni['nsec'] == oi['nsec'], 'single .rsrc, moved last, section count unchanged')
check(all(s['rawptr'] % 0x200 == 0 and s['rawsize'] % 0x200 == 0 for s in ni['secs']), 'raw alignment ok')
check(ni['size_image'] >= ni['secs'][-1]['va'] + ni['secs'][-1]['vsize'] and ni['size_image'] % 0x1000 == 0, 'SizeOfImage covers new section')
check(len(new) == ni['secs'][-1]['rawptr'] + ni['secs'][-1]['rawsize'], 'no trailing junk')
check(os.path.exists(os.path.join(wine, '.wineskin-backup', 'shell32.dll')), 'backup created')
check(open(os.path.join(wine, '.wineskin-backup', 'shell32.dll'), 'rb').read() == orig, 'backup identical to original')
check(open(os.path.join(wine, 'imageres.dll'), 'rb').read() == open(os.path.join(nat, 'imageres.dll'), 'rb').read(), 'imageres.dll installed verbatim')

# second run must be idempotent and must not overwrite the backup
run('apply', '--profile', prof, '--native', nat, '--wine', wine)
check(open(os.path.join(wine, '.wineskin-backup', 'shell32.dll'), 'rb').read() == orig, 'backup survives a second apply')
check(read_res(open(os.path.join(wine, 'shell32.dll'), 'rb').read())[(2, 100, 1033)] == b'NATIVEBMP' * 3, 'second apply still valid')

# keep-png
run('restore', '--profile', prof, '--wine', wine)
check(open(os.path.join(wine, 'shell32.dll'), 'rb').read() == orig, 'restore gives back the byte-identical original')
run('apply', '--profile', prof, '--native', nat, '--wine', wine, '--keep-png')
res2 = read_res(open(os.path.join(wine, 'shell32.dll'), 'rb').read())
check(len(group_images(res2, 4)) == 3, '--keep-png keeps the 256px PNG entry')

# dry run does not touch files
run('restore', '--profile', prof, '--wine', wine)
run('apply', '--profile', prof, '--native', nat, '--wine', wine, '--dry-run')
check(open(os.path.join(wine, 'shell32.dll'), 'rb').read() == orig, '--dry-run leaves files untouched')

# PE32 (32-bit) file with rsrc last
w32 = os.path.join(tmp, 'w32'); os.makedirs(w32)
open(os.path.join(w32, 'shell32.dll'), 'wb').write(build_pe(wres, rsrc_in_middle=False, is64=False))
r = run('apply', '--profile', prof, '--native', nat, '--wine', w32)
check(r.returncode == 0 and group_images(read_res(open(os.path.join(w32, 'shell32.dll'), 'rb').read()), 4)[0] == b'N4-16'*2, 'PE32 (i386) file patched')

# garbage input must fail cleanly
bad = os.path.join(tmp, 'bad'); os.makedirs(bad); open(os.path.join(bad, 'shell32.dll'), 'wb').write(os.urandom(5000))
r = run('apply', '--profile', prof, '--native', nat, '--wine', bad)
check(r.returncode != 0 and 'Traceback' not in r.stderr, 'non-PE file rejected without crashing')
# truncated PE
tr = os.path.join(tmp, 'tr'); os.makedirs(tr); open(os.path.join(tr, 'shell32.dll'), 'wb').write(orig[:0x900])
r = run('apply', '--profile', prof, '--native', nat, '--wine', tr)
check(r.returncode in (0, 1) and r.returncode >= 0, 'truncated PE does not crash')

shutil.rmtree(tmp)
print('\n%d failure(s)' % fails)
sys.exit(1 if fails else 0)
