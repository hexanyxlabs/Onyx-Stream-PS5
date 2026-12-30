from pathlib import Path
import re
p=Path('ps/config.h')
p.write_text(re.sub(r'(?m)^(#define HAVE_(GMTIME_R|LOCALTIME_R|PTHREAD_SET_?NAME_NP|GETAUXVAL|GETRANDOM|ARC4RANDOM_BUF|SYSCTLBYNAME|GETOPT|GETENTROPY|GETADDRINFO_A|CLOCK_NANOSLEEP|GETRUSAGE|GETRLIMIT|SYSCTL|ISATTY|STRERROR_R|GETENV|MACH_ABSOLUTE_TIME|CLOSESOCKET|GETHRTIME|INET_ATON|LSTAT|MEMALIGN|MKSTEMP|SCHED_GETAFFINITY|SETRLIMIT|TEMPNAM|SYSCONF|FORK|PTHREAD_CANCEL|ARC4RANDOM|FACCESSAT|SECURE_GETENV|ALIGNED_MALLOC)) 1$',r'\1 0',p.read_text()))
# Notice buttons quickly while a poster is loading.
p=Path('ff/libavformat/network.h')
s=p.read_text();assert s.count('#define POLLING_TIME 100 ')==1
p.write_text(s.replace('#define POLLING_TIME 100 ','#define POLLING_TIME 10 '))
p=Path('ff/libavformat/tls_mbedtls.c')
s=p.read_text()
p.write_text(s[:s.index('    // load trusted CA')]+'''    // Onyx requires a verified server certificate and the bundled root list.
    extern const unsigned char roots[];
    extern const size_t roots_size;
    shr->verify=1;
    if(shr->listen || shr->cert_file || shr->key_file)goto fail;
    ret=mbedtls_x509_crt_parse(&tls_ctx->ca_cert,roots,roots_size);
    if(ret<0||!tls_ctx->ca_cert.raw.p)goto fail;
''' +s[s.index('    // seed the random'):])
# The console refuses fcntl(F_SETFL) on sockets. See onyx_unblock in compat.c.
p=Path('ff/libavformat/os_support.c')
s=p.read_text();old='    if (enable)\n        return fcntl(socket, F_SETFL'
assert s.count(old)==1
p.write_text(s.replace(old,'    extern int onyx_unblock(int, int);\n    return onyx_unblock(socket, enable);\n'+old))
# Threads get only 64 KB of stack on the console by default. See compat.c.
p=Path('ps/config.h')
s=p.read_text();assert s.count('#define FFMPEG_CONFIG_H\n')==1
p.write_text(s.replace('#define FFMPEG_CONFIG_H\n','#define FFMPEG_CONFIG_H\n#define pthread_create onyx_thread\n'))
