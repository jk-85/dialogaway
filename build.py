#!/usr/bin/env python3
"""Build 32-bit native Windows executable using clang and lld-link on Linux."""
import pathlib, re, struct, subprocess
root=pathlib.Path(__file__).resolve().parent
build=root/'build';build.mkdir(exist_ok=True)
def call(*args): subprocess.run(args,cwd=build,check=True)
header=(root/'miniwin.h').read_text()
groups={'kernel32': [], 'user32': [], 'gdi32': [], 'shell32': [], 'advapi32': [], 'ole32': [], 'oleaut32': []}
kernel=True
for line in header.splitlines():
    m=re.match(r'API .+? WINAPI (\w+)\((.*)\);$',line)
    if not m: continue
    name,args=m.groups()
    if name=='RegisterClassExW': kernel=False
    lib='ole32' if name in ('CoInitializeEx','CoUninitialize','CoCreateInstance') else 'oleaut32' if name in ('SysStringLen','SysFreeString') else 'advapi32' if name.startswith('Reg') and name not in ('RegisterClassExW','RegisterHotKey','RegisterWindowMessageW') else 'gdi32' if name in ('GetStockObject','CreateFontW','DeleteObject','SetBkColor','SetTextColor','SelectObject','GetTextExtentPoint32W') else 'shell32' if name=='Shell_NotifyIconW' else 'kernel32' if kernel else 'user32'
    size=0 if args=='void' else sum(8 if arg.strip()=='POINT' else 4 for arg in args.split(','))
    groups[lib].append(f'_{name}@{size}')
libs=[]
for lib,names in groups.items():
    definition=build/(lib+'.def');definition.write_text('LIBRARY '+lib.upper()+'.dll\nEXPORTS\n'+'\n'.join(names)+'\n')
    path=build/(lib+'.lib');call('lld-link','/lib','/machine:x86',f'/def:{definition}',f'/out:{path}')
    # COFF short import objects: UNDECORATE maps _Name@N to the real DLL export Name.
    raw=bytearray(path.read_bytes());pos=8
    while pos+60<=len(raw):
        size=int(raw[pos+48:pos+58].decode('ascii').strip());off=pos+60
        if raw[off:off+4]==b'\x00\x00\xff\xff':
            flags,=struct.unpack_from('<H',raw,off+18);struct.pack_into('<H',raw,off+18,(3<<2)|(flags&3))
        pos=off+size+(size&1)
    path.write_bytes(raw);libs.append(str(path))
call('clang','--target=i686-pc-windows-msvc','-DDIALOGAWAY_MINI_WINAPI','-ffreestanding','-fno-stack-protector','-Os','-Wall','-Wextra','-Werror','-c',str(root/'DialogAway.c'),'-o','DialogAway.obj')
call('lld-link','/subsystem:windows,6.01','/entry:start','/nodefaultlib','/machine:x86','/dynamicbase','/nxcompat','/safeseh:no','/manifest:embed',"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'",'/opt:ref','/opt:icf',f'/out:{root/"DialogAway.exe"}','DialogAway.obj',str(root/'DialogAway.res'),*libs)
