"""Usage: python3 tools/add_song.py path/to/song.mp3  (then run build.py)."""
from pathlib import Path
import subprocess,sys
root=Path(__file__).resolve().parents[1]
if len(sys.argv)!=2:raise SystemExit(__doc__)
(root/'build').mkdir(exist_ok=True)
out=root/'build/SONG.PCM'
subprocess.run(['ffmpeg','-v','error','-y','-i',sys.argv[1],'-vn','-ar','44100','-ac','2','-f','s16le',str(out)],check=True)
print(f'build/SONG.PCM: {out.stat().st_size/176400:.0f} s')
