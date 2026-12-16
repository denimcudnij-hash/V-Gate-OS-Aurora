"""Prepare user-supplied startup recording; requires an already installed ffmpeg."""
from pathlib import Path
import subprocess
root=Path(__file__).resolve().parents[1]
build=root/'build'
build.mkdir(exist_ok=True)
full=build/'startup-full.pcm'
subprocess.run(['ffmpeg','-v','error','-y','-i',str(root/'assets/startup.mp3'),
                '-ar','44100','-ac','1','-f','s16le',str(full)],check=True)
pcm=full.read_bytes()
# Four even chunks fit individual real-mode file reads and DMA buffers.
chunk=((len(pcm)+7)//8)*2
if not 1024<=chunk<=56000:
    raise ValueError('Startup audio must fit four bounded conventional-memory buffers')
for i in range(4):
    name='STARTUP.PCM' if i==0 else f'STARTUP{i+1}.PCM'
    (build/name).write_bytes(pcm[i*chunk:(i+1)*chunk])
print(f'Prepared {len(pcm)/88200:.3f}s, 44.1kHz mono signed 16-bit PCM')
