"""Print the exception and faulting module (+offset) from a Windows minidump.
Usage: python dump_info.py crash.dmp"""
import struct
import sys

data = open(sys.argv[1], "rb").read()
sig, ver, nstreams, dir_rva = struct.unpack_from("<IIII", data, 0)
assert sig == 0x504D444D, "not a minidump"
streams = {}
for i in range(nstreams):
    stype, size, rva = struct.unpack_from("<III", data, dir_rva + 12 * i)
    streams[stype] = (size, rva)


def utf16(rva):
    n = struct.unpack_from("<I", data, rva)[0]
    return data[rva + 4:rva + 4 + n].decode("utf-16-le")


modules = []
if 4 in streams:  # ModuleListStream
    _, rva = streams[4]
    count = struct.unpack_from("<I", data, rva)[0]
    for i in range(count):
        base, size, _, _, name_rva = struct.unpack_from("<QIIII", data, rva + 4 + 108 * i)
        modules.append((base, size, utf16(name_rva).split("\\")[-1]))


def where(addr):
    for base, size, name in modules:
        if base <= addr < base + size:
            return "%s+0x%x" % (name, addr - base)
    return hex(addr)


if 6 in streams:  # ExceptionStream
    _, rva = streams[6]
    tid = struct.unpack_from("<I", data, rva)[0]
    code, flags, rec, addr, nparams = struct.unpack_from("<IIQQI", data, rva + 8)
    params = struct.unpack_from("<15Q", data, rva + 8 + 32)
    print("thread %d exception 0x%08X at %s" % (tid, code, where(addr)))
    print("params:", [hex(p) for p in params[:nparams]])
    # Scan the faulting thread's stack for return addresses inside known modules.
    if 3 in streams:  # ThreadListStream
        _, trva = streams[3]
        tcount = struct.unpack_from("<I", data, trva)[0]
        for i in range(tcount):
            t = trva + 4 + 48 * i
            thread_id = struct.unpack_from("<I", data, t)[0]
            if thread_id != tid:
                continue
            stack_start, stack_size, stack_rva = struct.unpack_from("<QII", data, t + 24)
            seen = 0
            for off in range(0, min(stack_size, 0x8000), 8):
                v = struct.unpack_from("<Q", data, stack_rva + off)[0]
                w = where(v)
                if "+0x" in w and ("gta4" in w or "rex" in w or "Liberty" in w):
                    print("  stack:", w)
                    seen += 1
                    if seen > 25:
                        break
else:
    print("no exception stream; streams:", sorted(streams))
