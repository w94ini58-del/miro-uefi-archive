import os, struct, sys
from capstone import Cs, CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN

# 把 XNUKERNEL 指到从 boot.img 里解出来的 Mach-O 内核（或放在当前目录的 kernel.macho）
BIN = os.environ.get("XNUKERNEL", "kernel.macho")
raw = open(BIN, "rb").read()

magic, cputype, cpusub, ftype, ncmds, sizeofcmds, flags, res = struct.unpack_from("<IIIIIIII", raw, 0)
assert magic == 0xfeedfacf, hex(magic)
segs = []
off = 32
for _ in range(ncmds):
    cmd, cmdsize = struct.unpack_from("<II", raw, off)
    if cmd == 0x19:  # LC_SEGMENT_64
        name = raw[off+8:off+24].split(b"\0")[0].decode()
        vmaddr, vmsize, fileoff, filesize = struct.unpack_from("<QQQQ", raw, off+24)
        segs.append((name, vmaddr, vmsize, fileoff, filesize))
    off += cmdsize

def va2off(va):
    for name, vmaddr, vmsize, fileoff, filesize in segs:
        if vmaddr <= va < vmaddr + vmsize:
            d = va - vmaddr
            return fileoff + d if d < filesize else None
    return None

md = Cs(CS_ARCH_ARM64, CS_MODE_LITTLE_ENDIAN)
start = int(sys.argv[1], 16) if len(sys.argv) > 1 else 0xfffffff00755232c
length = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x900
o = va2off(start)
print(f"segs: {[(s[0], hex(s[1]), hex(s[4])) for s in segs]}")
print(f"start {start:#x} -> fileoff {o}")
code = raw[o:o+length]
for ins in md.disasm(code, start):
    print(f"{ins.address:#x}: {ins.mnemonic}\t{ins.op_str}")
