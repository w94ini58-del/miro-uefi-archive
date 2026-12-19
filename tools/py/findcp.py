import os, struct, re
from collections import deque
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN

# 已弃用：早期粗精版检查点扫描，仅留作对照。用 cpmap.py。
BIN = os.environ.get("XNUKERNEL", "kernel.macho")
raw = open(BIN, "rb").read()
ncmds, = struct.unpack_from("<I", raw, 16)
segs = []
off = 32
for _ in range(ncmds):
    cmd, cmdsize = struct.unpack_from("<II", raw, off)
    if cmd == 0x19:
        name = raw[off+8:off+24].split(b"\0")[0].decode()
        vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<QQQQ", raw, off+24)
        segs.append((name, vmaddr, vmsize, fileoff, filesize))
    off += cmdsize
name, va, vsz, fo, fsz = [s for s in segs if s[0] == "__TEXT_EXEC"][0]
md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
md.skipdata = True
buf = deque(maxlen=8)
hits = []
for ins in md.disasm(raw[fo:fo+fsz], va):
    line = f"{ins.mnemonic} {ins.op_str}"
    if ins.mnemonic == "cmp":
        m = re.match(r"^\w+, #(\d+)$", ins.op_str)
        if m and int(m.group(1)) <= 24:
            ctx = [f"{x[0]}" for x in buf]
            if any("0x7f0" in c for c in ctx) and any("7550000" in c for c in ctx):
                hits.append((ins.address, m.group(1), ctx[-6:]))
    buf.append((line, ins.address))
for addr, num, ctx in hits:
    print(f"=== slot check #{num} at {addr:#x}")
    for c in ctx:
        print("   ", c)
print("total", len(hits))
