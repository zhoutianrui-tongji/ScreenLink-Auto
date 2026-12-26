"""Deterministic synthetic frame, reordered fragments, one loss per 4+1 FEC group."""
import struct, subprocess, sys
m = 1160
data = bytes(range(251)) * 100
blocks = [data[i:i+m] for i in range(0,len(data),m)]
packets = []
def put(i, chunk):
    p = struct.pack('!8sIIHH',b'test',1,len(data),i,20+len(chunk)) + chunk
    packets.append(p.ljust(1180,b'\0'))
for a in range(0,len(blocks),4):
    check = bytearray(m)
    for i,b in enumerate(blocks[a:a+4]):
        for j,v in enumerate(b):
            check[j] ^= v
        if i: put(a+i,b)
    put(32768+a//4,check)
result = subprocess.check_output([sys.argv[1]],input=b''.join(reversed(packets)))
assert result == struct.pack('!I',len(data))+data
