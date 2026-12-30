"""Add local video files to an extracted Onyx Local title. Requires FFmpeg."""
from pathlib import Path
import argparse, json, shutil, subprocess, tempfile, unicodedata, os

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path, help='Extracted ONYX01777 folder')
    parser.add_argument('videos', nargs='+', type=Path)
    args = parser.parse_args()
    root = args.folder.resolve(strict=True)
    media = root/'media'
    if (root.name != 'ONYX01777' or media.is_symlink() or not (root/'eboot.bin').is_file()
            or json.loads((root/'sce_sys/param.json').read_text())['titleId'] != 'ONYX01777'):
        parser.error('Select the extracted Onyx Local folder.')
    ffmpeg=shutil.which('ffmpeg')
    if not ffmpeg: parser.error('FFmpeg is missing from PATH.')
    names=media/'titles.txt'
    if names.is_symlink(): parser.error('Refusing to edit a symbolic link.')
    titles=names.read_text(encoding='ascii').splitlines() if names.exists() else []
    for source in args.videos:
        if not source.is_file(): parser.error(f'Missing local file: {source}')
        index=next((i for i in range(1,100) if not os.path.lexists(media/f'{i:02}.mpg')),None)
        if not index: parser.error('All 99 media slots are occupied.')
        target=media/f'{index:02}.mpg'
        with tempfile.TemporaryDirectory(dir=media) as tmp:
            out=Path(tmp)/'movie.mpg'
            command=[ffmpeg,'-v','error','-nostdin','-n','-protocol_whitelist','file',
                     '-i',str(source.resolve()),'-map','0:v:0','-map','0:a:0?',
                     '-vf','scale=960:540:force_original_aspect_ratio=decrease:force_divisible_by=2,pad=960:540:(ow-iw)/2:(oh-ih)/2,setsar=1,fps=25',
                     '-c:v','mpeg1video','-g','12','-bf','0','-q:v','4','-pix_fmt','yuv420p',
                     '-c:a','mp2','-ar','48000','-ac','2','-b:a','192k','-f','mpeg',str(out)]
            subprocess.run(command,check=True)
            if out.stat().st_size<32: parser.error('Empty conversion.')
            title=unicodedata.normalize('NFKD',source.stem).encode('ascii','ignore').decode()
            while len(titles)<index: titles.append('')
            titles[index-1]=''.join(c for c in title if 32<=ord(c)<=126)[:63] or f'Video {index:02}'
            updated=Path(tmp)/'titles.txt'
            updated.write_text('\n'.join(titles)+'\n',encoding='ascii')
            if os.path.lexists(target): parser.error('Slot was used during conversion.')
            out.rename(target)
            updated.replace(names)
        print(f'Added {target.name} as {titles[index-1]}')

if __name__=='__main__': main()
