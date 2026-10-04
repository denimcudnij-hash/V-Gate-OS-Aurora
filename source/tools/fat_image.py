"""FAT16 image builder/migration; only named image files, never physical drives."""
from pathlib import Path
import struct
SECTOR=512
TOTAL=262144
RESERVED=80
SPF=128
ROOT=336
DATA=368
CLUSTER=4096

def name83(name):
    parts=name.upper().split('.')
    if len(parts)>2 or not 1<=len(parts[0])<=8 or len(parts[-1])>3 and len(parts)>1:
        raise ValueError(f'Invalid 8.3 name: {name}')
    return (parts[0].ljust(8)+(parts[1] if len(parts)>1 else '').ljust(3)).encode('ascii')

def read_tree(path, with_attributes=False):
    image=Path(path).read_bytes()
    if len(image)!=TOTAL*SECTOR or image[3:11]!=b'VGATEOS ' or image[510:512]!=b'\x55\xaa':
        raise ValueError('Unexpected image geometry/signature')
    fat=image[RESERVED*SECTOR:(RESERVED+SPF)*SECTOR]
    result={}
    attributes={}
    visited=set()
    def chain(cluster):
        out=bytearray(); seen=set()
        while 2<=cluster<0xfff8:
            if cluster in seen or cluster>32723: raise ValueError('Invalid FAT chain')
            seen.add(cluster)
            offset=DATA*SECTOR+(cluster-2)*CLUSTER
            out.extend(image[offset:offset+CLUSTER])
            cluster=struct.unpack_from('<H',fat,cluster*2)[0]
        return bytes(out)
    def directory(prefix,cluster):
        if cluster in visited: raise ValueError('Directory loop')
        visited.add(cluster)
        entries=chain(cluster) if cluster else image[ROOT*SECTOR:DATA*SECTOR]
        for offset in range(0,len(entries),32):
            e=entries[offset:offset+32]
            if e[0]==0: break
            if e[0]==229 or e[0]==46 or e[11]&8: continue
            base=e[:8].decode('ascii').rstrip(); ext=e[8:11].decode('ascii').rstrip()
            name=base+('.'+ext if ext else '')
            path=prefix+name
            attributes[path]=e[11]
            first=struct.unpack_from('<H',e,26)[0]
            if e[11]&16:
                result[path]=None
                directory(path+'/',first)
            else:
                size=struct.unpack_from('<I',e,28)[0]
                result[path]=chain(first)[:size] if size else b''
    directory('',0)
    return (result,attributes) if with_attributes else result

def build_image(stage1,stage2,tree,attributes=None):
    attributes=attributes or {}
    if len(stage2)>65*SECTOR: raise ValueError('stage2 exceeds boot window')
    image=bytearray(TOTAL*SECTOR)
    image[:SECTOR]=stage1
    # Fresh builds and migrations must advertise the actual volume geometry.
    struct.pack_into('<H',image,19,0)
    struct.pack_into('<I',image,32,TOTAL)
    image[SECTOR:SECTOR+len(stage2)]=stage2
    fat=bytearray(SPF*SECTOR)
    struct.pack_into('<HH',fat,0,0xfff8,0xffff)
    next_cluster=2
    def allocate(content):
        nonlocal next_cluster
        count=max(1,(len(content)+CLUSTER-1)//CLUSTER)
        start=next_cluster
        if start+count>32724: raise ValueError('Volume full')
        for i in range(count):
            c=start+i
            struct.pack_into('<H',fat,2*c,0xffff if i==count-1 else c+1)
            offset=DATA*SECTOR+(c-2)*CLUSTER
            chunk=content[i*CLUSTER:(i+1)*CLUSTER]
            image[offset:offset+len(chunk)]=chunk
        next_cluster+=count
        return start
    dirs={'':0}
    for path,content in tree.items():
        components=path.split('/')
        for n in range(1,len(components)+(content is None)):
            directory='/'.join(components[:n])
            if directory not in dirs: dirs[directory]=allocate(b'')
    entries={d:bytearray(16384 if d=='' else CLUSTER) for d in dirs}
    counts={d:0 if d=='' else 2 for d in dirs}
    def entry(name,attr,cluster,size):
        e=bytearray(32);e[:11]=name83(name);e[11]=attr
        struct.pack_into('<H',e,26,cluster);struct.pack_into('<I',e,28,size)
        return e
    for directory,cluster in dirs.items():
        if not directory: continue
        parent=directory.rpartition('/')[0]
        for i,(name,link) in enumerate((('.',cluster),('..',dirs[parent]))):
            e=bytearray(b' '*11+b'\0'*21);e[0]=46
            if name=='..':e[1]=46
            e[11]=16;struct.pack_into('<H',e,26,link)
            entries[directory][i*32:(i+1)*32]=e
    def add(path,attr,cluster,size):
        parent,_,name=path.rpartition('/')
        index=counts[parent]
        if (index+1)*32>=len(entries[parent]):raise ValueError(f'Directory full: {parent}')
        entries[parent][index*32:(index+1)*32]=entry(name,attr,cluster,size)
        counts[parent]+=1
    for directory,cluster in dirs.items():
        if directory:add(directory,attributes.get(directory,16)|16,cluster,0)
    for path,content in tree.items():
        if content is not None:add(path,attributes.get(path,32)&~16,allocate(content),len(content))
    for directory,content in entries.items():
        offset=ROOT*SECTOR if directory=='' else DATA*SECTOR+(dirs[directory]-2)*CLUSTER
        image[offset:offset+len(content)]=content
    image[RESERVED*SECTOR:(RESERVED+SPF)*SECTOR]=fat
    image[(RESERVED+SPF)*SECTOR:ROOT*SECTOR]=fat
    return image

def shortcut(target,x,y):
    raw=target.encode('ascii')
    if len(raw)>63:raise ValueError('Shortcut target too long')
    return b'VGL1'+struct.pack('<HH',x,y)+raw.ljust(64,b'\0')

def upgrade_tree(tree,root):
    tree=dict(tree)
    for name in ('SYSTEM','DESKTOP'):
        if name in tree and tree[name] is not None:
            raise ValueError(f'{name} exists as a regular file; refusing to replace it')
    tree['SYSTEM']=None;tree['DESKTOP']=None
    tree.pop('GE.VGE',None)
    tree['SYSTEM/GE.VGE']=(root/'build/GE.VGE').read_bytes()
    tree['SYSTEM/WALLPAPR.VGP']=(root/'build/WALLPAPR.VGP').read_bytes()
    tree['SYSTEM/STARTUP.PCM']=(root/'build/STARTUP.PCM').read_bytes()
    tree['SYSTEM/STARTUP2.PCM']=(root/'build/STARTUP2.PCM').read_bytes()
    for n in (3,4):tree[f'SYSTEM/STARTUP{n}.PCM']=(root/f'build/STARTUP{n}.PCM').read_bytes()
    tree['SYSTEM/BOOTLOGO.VGP']=(root/'build/BOOTLOGO.VGP').read_bytes()
    for name in ('GE.INI','SYSTEM.CFG'):
        if name in tree:tree.setdefault('SYSTEM/'+name,tree.pop(name))
    tree.setdefault('SYSTEM/TASKBAR.CFG',b'\0')
    tree.setdefault('DESKTOP/FINDER.LNK',shortcut('@FINDER',8,8))
    tree.setdefault('DESKTOP/TERMINAL.LNK',shortcut('@TERMINAL',8,64))
    tree.setdefault('DESKTOP/EDIT.LNK',shortcut('@EDIT',8,120))
    return tree
