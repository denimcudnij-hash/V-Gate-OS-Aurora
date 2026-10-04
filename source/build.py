"""Build Aurora on Windows or Linux using Python and an existing NASM installation."""
from pathlib import Path
import argparse,re,shutil,subprocess,sys
root=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--nasm',default='nasm',help='NASM executable name or absolute path')
parser.add_argument('--gui-only',action='store_true',help='Build SYSTEM/GE.VGE only')
parser.add_argument('--program',help='Build one NAME.ASM (VGE) or NAME.C (VGS) without rebuilding the disk')
args=parser.parse_args()
if args.gui_only and args.program:parser.error('Choose --gui-only or --program')
(root/'build').mkdir(exist_ok=True)
def run(*command):subprocess.run(command,cwd=root,check=True)
def assemble(source,output):
    if not shutil.which(args.nasm):raise RuntimeError('NASM was not found; use --nasm with its installed path')
    run(args.nasm,'-f','bin',str(source),'-o',str(output))
def compile_program(source):
    output=root/'build'/(source.stem.upper()+('.VGE' if source.suffix.upper()=='.ASM' else '.VGS'))
    if source.suffix.upper()=='.ASM':assemble(source,output)
    else:run(sys.executable,str(root/'tools/vgcc.py'),str(source),str(output))
    print('Built',output.relative_to(root))
try:
    if args.gui_only:compile_program(root/'programs/GE.ASM')
    elif args.program:
        name=args.program.upper()
        if not re.fullmatch(r'[A-Z0-9]{1,8}',name):raise ValueError('Use a NAME of 1-8 ASCII letters/digits without extension')
        choices=[root/'programs'/(name+ext) for ext in ('.ASM','.C')]
        source=next((p for p in choices if p.is_file()),None)
        if source is None:raise FileNotFoundError(f'No programs/{name}.ASM or .C')
        compile_program(source)
    else:
        assemble(root/'boot/stage1.asm',root/'build/stage1.bin')
        assemble(root/'boot/stage2.asm',root/'build/stage2.bin')
        for source in sorted((root/'programs').iterdir()):
            if source.suffix.upper() in ('.ASM','.C'):compile_program(source)
        for tool in ('wallpaper.py','boot_logo.py','startup_audio.py'):
            run(sys.executable,str(root/'tools'/tool))
        run(sys.executable,str(root/'make_disk.py'))
        print('Fresh image: build/vgate-bios-hdd.img')
except (OSError,ValueError,RuntimeError,subprocess.CalledProcessError) as error:
    print(f'Build failed: {error}',file=sys.stderr);raise SystemExit(1)
