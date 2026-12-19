# Emits the BC6H/BC7 tables of Mesa's texcompress_bptc_tmp.h (MIT, Intel 2014) as GLSL.
import re, sys
src = open(sys.argv[1]).read()
def block(name):
    i = src.index(name); j = src.index('};', i); return src[i:j]
# BC6H float modes
fm = block('bptc_float_modes[] = {')
modes = re.split(r'/\*\s*[01]+\s*\*/', fm)[1:]
assert len(modes) == 18, len(modes)
params, fields = [], []
for m in modes:
    if 'true /* reserved */' in m:
        params.append(1); fields.append([]); continue
    head = re.match(r'\s*\{\s*(false|true),\s*(false|true),\s*(\d+),\s*(\d+),\s*(\d+),\s*\{\s*(\d+),\s*(\d+),\s*(\d+)\s*\}', m)
    rs, tr, pb, eb, ib, d0, d1, d2 = head.groups()
    p = (0) | ((tr == 'true') << 1) | (int(pb) << 2) | (int(eb) << 5) | (int(ib) << 10) | (int(d0) << 13) | (int(d1) << 18) | (int(d2) << 23)
    params.append(p)
    fl = []
    for e, c, o, n, r in re.findall(r'\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),\s*(false|true)\s*\}', m):
        fl.append(int(e) | (int(c) << 2) | (int(o) << 4) | (int(n) << 8) | ((r == 'true') << 13))
    fields.append(fl)
out = []
out.append('const uint BC6_PARAMS[18] = uint[18](%s);' % ', '.join('0x%xu' % p for p in params))
flat = []
for fl in fields:
    row = fl + [0xffff] * (24 - len(fl)); assert len(row) == 24; flat += row
out.append('const uint BC6_FIELDS[432] = uint[432](%s);' % ', '.join('0x%xu' % v for v in flat))
def nums(name):
    b = block(name); b = b[b.index('{') + 1:]
    return [int(x, 0) for x in re.findall(r'0x[0-9a-fA-F]+|\b\d+\b', b.replace('U', ''))]
p1 = nums('partition_table1[N_PARTITIONS] = {'); p2 = nums('partition_table2[N_PARTITIONS] = {')
assert len(p1) == 64 and len(p2) == 64
out.append('const uint PART2[64] = uint[64](%s);' % ', '.join('0x%08xu' % v for v in p1))
out.append('const uint PART3[64] = uint[64](%s);' % ', '.join('0x%08xu' % v for v in p2))
an = nums('anchor_indices[][N_PARTITIONS] = {')
assert len(an) == 192, len(an)
for k, nm in enumerate(['ANCHOR2', 'ANCHOR3A', 'ANCHOR3B']):
    out.append('const uint %s[64] = uint[64](%s);' % (nm, ', '.join('%du' % v for v in an[64 * k:64 * k + 64])))
print('\n'.join(out))
