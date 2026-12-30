"""Static layout checks. These cannot establish console compatibility."""
from pathlib import Path
import json
import struct
import zipfile

folder = Path("out/ONYX01777")
elf = Path("eboot.elf").read_bytes()
assert elf[:6] == b"\x7fELF\x02\x01"
assert struct.unpack_from("<HH", elf, 16) == (0xfe10, 62)
entry, offset = struct.unpack_from("<QQ", elf, 24)
size, count = struct.unpack_from("<HH", elf, 54)
assert size == 56 and count >= 4
executable = False
for i in range(count):
    typ, flags, off, addr, _, length, memory, align = struct.unpack_from("<IIQQQQQQ", elf, offset+i*size)
    if typ == 1:
        assert off % 16384 == addr % 16384 and length <= memory and off+length <= len(elf)
        if flags & 1 and addr <= entry < addr+length:
            executable = True
assert executable and entry != 0
assert (folder/"eboot.bin").read_bytes()[:4] == bytes.fromhex("4f153d1d")
metadata = json.loads((folder/"sce_sys/param.json").read_text())
assert metadata["titleId"] == folder.name
assert metadata["contentId"].split("-")[1] == folder.name+"_00"
names = ["eboot.bin","sce_module/libc.prx","sce_sys/icon0.png","sce_sys/param.json",
         "media/01.mpg","media/titles.txt","NOTICE.txt"]
with zipfile.ZipFile("Onyx-Local.zip","w") as archive:
    for name in names:
        info = zipfile.ZipInfo(folder.name+"/"+name)
        info.external_attr = (0o100755 if name.endswith((".bin",".prx")) else 0o100644) << 16
        archive.writestr(info,(folder/name).read_bytes(),compress_type=zipfile.ZIP_DEFLATED)
print("Native ELF, entry point, segment alignment and title metadata checked.")
