#!/usr/bin/env python3
"""Reject any change to the exact FC-Texturas reference shader bytes."""
import hashlib
import sys
from pathlib import Path

# Extracted SPIR-V from user reference 148 and independently found
# byte-identical in package 165; only hashes are retained in source.
# 118.40.201: mode0 and mode8 (BC1 and BC7 to ASTC) are the same converter fitting the likeliest
# partitions first, exchanged with the user's approval; the ten others are the reference's.
EXPECTED = {'mode0': (168892, '09cafe3a58476ebf7a5d144927eef4c67a9e975f12d6fc09525b08d9b70869eb'), 'mode1': (22900, '378f70131c13d8e1e08fc16b175acbb687ee64f6bd54be2e68ebfa115402c293'), 'mode2': (50812, '19f68e777c090b916645e026403b94a44f83df3410d0668107ab70bd569622f9'), 'mode3': (55620, '4f8d9bcc0d5cd72bbbd36236352c08feecd21afc38bef7d9f52c77832f893e19'), 'mode4': (47920, '3a8e946ac2f44ecf85a3e1f09b64c816bfe6dc782b957899dfb9e430e4db93fb'), 'mode6': (58884, '0de15130fb3fbf523fd4c8be69ca309273e2f708a30b791406fbec339aff471c'), 'mode8': (195728, '5267bb21450690886b859107841dda5a403da4a3ad3ede8c5c8c606e4d9b5cd3'), 's3tc': (18344, '26dd1499facd4b972e79c67324e149d9aaa7600147154eb408bda5ce410979d1'), 'rgtc': (9440, 'c0b814f8e23bbe1efca63caddead10f55116742ec2e823b3705bd285e5df406d'), 'bc6': (54548, 'd494eb5b390db5acf21d61b955a608819a42acbc43ed59ced9428c762b809bd4'), 'bc7': (49624, '3a45300d6ee927dc75aecd9ec51f25832fd6d9a26497aa47ad353a83665e7c83'), 'etc': (107692, '54e5de1aa3dfae635b7d52d6db366bb0da56f891038fce7a24d48e7fb9bb2bd1')}
data=Path(sys.argv[1]).read_bytes()
magic=b"\x03\x02\x23\x07"
offsets=[]
at=-1
while True:
    at=data.find(magic,at+1)
    if at<0: break
    if at%4==0: offsets.append(at)
for name,(size,digest) in EXPECTED.items():
    matches=[at for at in offsets if at+size<=len(data) and hashlib.sha256(data[at:at+size]).hexdigest()==digest]
    assert matches, f"FC148 reference shader changed or missing: {name} {digest}"
    print(f"PASS exact reference shader {name} size={size} sha256={digest}")
print("FC148 shader identity: PASS")
