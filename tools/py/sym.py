import os, struct, sys, bisect

# 把 XNUKERNEL 指到从 boot.img 里解出来的 Mach-O 内核（或放在当前目录的 kernel.macho）
BIN = os.environ.get("XNUKERNEL", "kernel.macho")
raw = open(BIN, "rb").read()
ncmds, sizeofcmds = struct.unpack_from("<II", raw, 16)
off = 32
symtab = None
for _ in range(ncmds):
    cmd, cmdsize = struct.unpack_from("<II", raw, off)
    if cmd == 0x2:  # LC_SYMTAB
        symoff, nsyms, stroff, strsize = struct.unpack_from("<IIII", raw, off + 8)
        symtab = (symoff, nsyms, stroff)
    off += cmdsize

symoff, nsyms, stroff = symtab
syms = []
for i in range(nsyms):
    e = symoff + i * 16
    strx, ntype, nsect, ndesc, value = struct.unpack_from("<IBBHQ", raw, e)
    if value == 0:
        continue
    name = raw[stroff + strx: raw.index(b"\0", stroff + strx)].decode("utf-8", "replace")
    syms.append((value, name))
syms.sort()
addrs = [v for v, _ in syms]

def lookup(a):
    i = bisect.bisect_right(addrs, a) - 1
    if i < 0:
        return "?"
    v, n = syms[i]
    return f"{n}+0x{a - v:x} ({v:#x})" if a != v else f"{n}"

for t in sys.argv[1:]:
    a = int(t, 16)
    print(f"{a:#x} -> {lookup(a)}")
