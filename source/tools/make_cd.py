"""macOS: python3 tools/make_cd.py path/to/song.mp3  -> build/NAME.iso for V-Gate PLAY.VGE."""
from pathlib import Path
import subprocess,sys,tempfile
root=Path(__file__).resolve().parents[1]
if len(sys.argv)!=2:raise SystemExit(__doc__)
song=Path(sys.argv[1]).expanduser()
(root/'build').mkdir(exist_ok=True)
iso=root/'build'/(song.stem+'.iso')
with tempfile.TemporaryDirectory() as folder:
    subprocess.run(['ffmpeg','-v','error','-y','-i',str(song),'-vn','-ar','44100','-ac','2',
                    '-f','s16le',str(Path(folder)/'SONG.PCM')],check=True)
    subprocess.run(['hdiutil','makehybrid','-ov','-iso','-joliet','-o',str(iso),folder],check=True)
print('Disc ready:',iso)
