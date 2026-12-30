"""Generate the bounded, freestanding decoder for the local player."""
from pathlib import Path
src = Path('pl_mpeg.h').read_text()
def replace(old,new):
    global src
    assert src.count(old)==1, old
    src=src.replace(old,new)
# The player provides its own memory primitives on the console.
for name in ['stdlib.h','string.h','stdint.h']:
    replace('#include <'+name+'>','')
replace('self->width <= 0 || self->height <= 0',
        'self->width <= 0 || self->height <= 0 || self->width > 1280 || self->height > 720 || ((self->width | self->height) & 1)')
start=src.index('if (bytes_available < length) {')
end=src.index('memcpy(self->bytes + self->length',start)
src=src[:start]+'if (bytes_available < length) { media_error = 1; return 0; }\n\t'+src[end:]
replace('int64_t clock = plm_buffer_read(self->buffer, 3) << 30;', 'int64_t clock = (int64_t)plm_buffer_read(self->buffer, 3) << 30;')
Path('decoder.h').write_text('// Adapted for Onyx Local, see prepare.py and NOTICE.txt.\n'+src)
