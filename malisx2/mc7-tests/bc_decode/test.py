import os, sys, struct, subprocess, random, io
import numpy as np
from PIL import Image
D = os.path.dirname(os.path.abspath(sys.argv[0]))
rnd = random.Random(1234)
def run(fmt, w, h, data, ts=0, sts=0):
    open(D+'/in.bin','wb').write(data)
    subprocess.check_call([D+'/runner', os.environ.get('BC_SPV', D+'/bc.spv'), str(fmt), str(w), str(h), D+'/in.bin', D+'/out.bin', str(ts), str(sts)])
    return open(D+'/out.bin','rb').read()
def dds(dxgi, w, h, data):
    hdr = bytearray(128)
    struct.pack_into('<4sIIIIIII', hdr, 0, b'DDS ', 124, 0x1007 | 0x80000, h, w, len(data), 0, 1)
    struct.pack_into('<II4s', hdr, 76, 32, 4, b'DX10')
    return bytes(hdr) + struct.pack('<IIIII', dxgi, 3, 0, 1, 0) + data
def blocks(n, bb): return bytes(rnd.getrandbits(8) for _ in range(n*bb))
W = H = 32; nb = (W//4)*(H//4); fails = 0
def cmp(name, got, exp, tol):
    global fails
    d = np.abs(got.astype(np.int32) - exp.astype(np.int32))
    print('%-9s max diff %d, >%d: %d of %d' % (name, d.max(), tol, int((d > tol).sum()), d.size))
    if d.max() > tol: fails += 1
for name, fmt, dxgi, bb in [('BC1A',1,71,8),('BC2',2,74,16),('BC3',3,77,16),('BC4U',4,80,8),('BC5U',6,83,16),('BC7',10,98,16),('BC4S',5,81,8),('BC5S',7,84,16)]:
    data = blocks(nb, bb)
    out = np.frombuffer(run(fmt, W, H, data), np.uint8).reshape(H, W, 4)
    try:
        im = Image.open(io.BytesIO(dds(dxgi, W, H, data))); im.load()
    except Exception as e:
        print(name, 'pillow:', e); continue
    exp = np.array(im); print('   pillow mode', im.mode, exp.shape, exp.dtype)
    if name.startswith('BC4'):
        g = out[:,:,0].view(np.int8) if name=='BC4S' else out[:,:,0]
        e = exp if exp.ndim == 2 else exp[:,:,0]
        if name=='BC4S' and e.dtype==np.uint8: e = e.astype(np.int16) - 128
        cmp(name, g, e, 1); continue
    if name.startswith('BC5'):
        g = out[:,:,:2].view(np.int8) if name=='BC5S' else out[:,:,:2]; e = exp[:,:,:2]
        if name=='BC5S' and e.dtype==np.uint8: e = e.astype(np.int16) - 128
        cmp(name, g, e, 1); continue
    cmp(name, out[:,:,:exp.shape[2]], exp, 1)
for name, fmt in [('BC7mesa',10),('BC6U',8),('BC6S',9)]:
    data = blocks(nb, 16)
    out = run(fmt, W, H, data)
    subprocess.check_call([D+'/ref', str(fmt), str(W), str(H), D+'/in.bin', D+'/ref.bin'])
    if fmt == 10:
        cmp(name, np.frombuffer(out, np.uint8), np.frombuffer(open(D+'/ref.bin','rb').read(), np.uint8), 0)
    else:
        g = np.frombuffer(out, np.float16).astype(np.float32).reshape(H, W, 4)
        e = np.frombuffer(open(D+'/ref.bin','rb').read(), np.float32).reshape(H, W, 4)
        same = (g == e) | (np.isnan(g) & np.isnan(e))
        print('%-9s mismatching floats %d of %d' % (name, int((~same).sum()), same.size))
        if (~same).sum():
            fails += 1; idx = np.argwhere(~same)[:3]
            for i in idx: print('   ', i, g[tuple(i)], e[tuple(i)])
data = blocks(nb, 16)
lin = np.frombuffer(run(10, W, H, data, 0), np.uint32).reshape(H, W)
til = np.frombuffer(run(10, W, H, data, 4), np.uint32)
def spread(v): return (v&1)|((v&2)<<1)|((v&4)<<2)|((v&8)<<3)
un = np.zeros((H, W), np.uint32); tw = (W+15)//16
for y in range(H):
    for x in range(W):
        un[y, x] = til[(y>>4)*tw*256 + (x>>4)*256 + ((spread(y&15)*3) ^ spread(x&15))]
print('tiled     equal:', bool((un == lin).all())); fails += not (un == lin).all()
# a block-compressed alias: the blocks are the texels of a u-interleaved 128-bit image
bw, bh = W//4, H//4; tbw = (bw+15)//16; tbh = (bh+15)//16
src = bytearray(tbw*tbh*256*16)
for by in range(bh):
    for bx in range(bw):
        o = ((by>>4)*tbw*256 + (bx>>4)*256 + ((spread(by&15)*3) ^ spread(bx&15)))*16
        src[o:o+16] = data[(by*bw+bx)*16:(by*bw+bx)*16+16]
ali = np.frombuffer(run(10, W, H, bytes(src), 0, 4), np.uint32).reshape(H, W)
print('alias     equal:', bool((ali == lin).all())); fails += not (ali == lin).all()
data = blocks(4*2, 16)
o = run(10, 13, 7, data)
subprocess.check_call([D+'/ref', '10', '13', '7', D+'/in.bin', D+'/ref.bin'])
cmp('BC7 13x7', np.frombuffer(o, np.uint8), np.frombuffer(open(D+'/ref.bin','rb').read(), np.uint8), 0)
print('FAILS', fails)
