"""Generate adapted copies for the build. The downloaded sources stay unchanged."""
import os
from pathlib import Path
src=Path(os.environ['BUILD_ROOT'])/'tooling/native'
p=Path('cacert.pem').read_bytes()+b'\0'
Path('trust.c').write_text('const unsigned long roots_size='+str(len(p))+';\nconst unsigned char roots[]={'+','.join(str(x) for x in p)+'};\n')
# Keep the loader companion separate from the real C runtime, following ProsperoTV fa44ad4.
f='elf_object.cpp'
Path(f).write_text((src/f).read_text().replace('    constexpr std::string_view suffix = ".sprx";',
    '''    if (name == "libSceLibcInternal.sprx") return name;
    constexpr std::string_view suffix = ".sprx";'''))
f='sce_module_writer.cpp'
Path(f).write_text((src/f).read_text().replace('''    for (const std::string &needed : image.needed)
    {''','''    const Stub facade{"libSceLibcInternal.prx", "libSceLibcInternal", "libSceLibcInternal", {}};
    for (const std::string &needed : image.needed)
    {
        if (needed == "libSceLibcInternal.sprx") module_order.push_back(&facade);'''))
s=(Path(os.environ['SDK'])/'libc/netdb.c').read_text()
start=s.index('addrconfig(int family) {')
end=s.index('\n}',start)
s=s[:start]+'''addrconfig(int family) {
  return family == AF_INET || family == AF_UNSPEC;'''+s[end:]
s=s.replace('  sock_addr->sin_family = AF_INET;', '''  memset(sock_addr,0,sizeof *sock_addr);
  sock_addr->sin_len = sizeof *sock_addr;
  sock_addr->sin_family = AF_INET;''')
s=s.replace('if(info_tmpl.ai_flags & AI_NUMERICHOST) {','if (inet_aton(hostname, &tmp)) { ip_addr=tmp.s_addr; } else if(info_tmpl.ai_flags & AI_NUMERICHOST) {')
Path('netdb.c').write_text(s)
