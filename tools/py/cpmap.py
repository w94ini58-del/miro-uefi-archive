import os, struct, re, bisect
from collections import deque
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN

# 把 XNUKERNEL 指到从 boot.img 里解出来的 Mach-O 内核（或放在当前目录的 kernel.macho）
BIN = os.environ.get("XNUKERNEL", "kernel.macho")
CP = 0xfffffff007566c7c          # _loader_checkpoint
raw = open(BIN, "rb").read()
ncmds, = struct.unpack_from("<I", raw, 16)
off, segs, symtab = 32, [], None
for _ in range(ncmds):
    cmd, cmdsize = struct.unpack_from("<II", raw, off)
    if cmd == 0x19:
        name = raw[off+8:off+24].split(b"\0")[0].decode()
        va, vs, fo, fs = struct.unpack_from("<QQQQ", raw, off+24)
        segs.append((name, va, vs, fo, fs))
    if cmd == 0x2:
        symtab = struct.unpack_from("<IIII", raw, off+8)
    off += cmdsize

symoff, nsyms, stroff, strsize = symtab
syms = []
for i in range(nsyms):
    e = symoff + i * 16
    strx, ntype, nsect, ndesc, value = struct.unpack_from("<IBBHQ", raw, e)
    if not value:
        continue
    nm = raw[stroff + strx: raw.index(b"\0", stroff + strx)].decode("utf-8", "replace")
    syms.append((value, nm))
syms.sort()
saddrs = [v for v, _ in syms]

def sym(a):
    i = bisect.bisect_right(saddrs, a) - 1
    v, n = syms[i]
    return n if a == v else f"{n}+0x{a-v:x}"

name, va, vs, fo, fs = [s for s in segs if s[0] == "__TEXT_EXEC"][0]
md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
md.skipdata = True
buf = deque(maxlen=4)
rows = []
for ins in md.disasm(raw[fo:fo+fs], va):
    if ins.mnemonic == "bl" and ins.op_str in (f"#{CP:#x}", f"#0x{CP:x}"):
        num = None
        for prev, paddr in reversed(buf):
            m = re.match(r"^mov\s+w0, #(0x[0-9a-f]+|\d+)$", prev)
            if m:
                num = int(m.group(1), 0)
                break
        rows.append((paddr if num is not None else ins.address, num, ins.address))
    buf.append((f"{ins.mnemonic} {ins.op_str}", ins.address))
for a, num, call in rows:
    print(f"checkpoint {num} @ {call:#x} in {sym(call)}")
print("total", len(rows))
