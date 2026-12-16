#!/usr/bin/env python3
"""Compile and run the host engine against the prepared, pinned Lua source.
Requires a host C/C++ compiler (gcc/g++ or CC/CXX environment variables).
The mock Arduino/FS HAL does not replace an ESP32 build or flash test.
"""
import argparse, os, pathlib, subprocess, sys, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('--no-sanitizers',action='store_true');a=p.parse_args()
subprocess.run([sys.executable,str(root/'scripts/prepare_lua.py'),'--embed-only'],check=True)
engine=root/'ECUBE_Engine'; vendor=engine/'src/lua'; stub=root/'tests/host'
if not (vendor/'SOURCE_SHA256.txt').exists() or not (vendor/'lapi.c').exists():
    raise SystemExit('Prepare the real Lua source first: python scripts/prepare_lua.py')
cc=os.environ.get('CC','gcc');cxx=os.environ.get('CXX','g++')
flags=['-O1','-g','-fno-omit-frame-pointer']
if not a.no_sanitizers:flags+=['-fsanitize=address,undefined']
with tempfile.TemporaryDirectory(prefix='ecube-lua-host-') as temp:
    temp=pathlib.Path(temp);objs=[]
    for source in sorted(vendor.glob('*.c')):
        obj=temp/(source.stem+'.o');subprocess.run([cc,'-std=c99',*flags,'-I',str(vendor),'-c',str(source),'-o',str(obj)],check=True);objs.append(str(obj))
    exe=temp/'lua_engine_test'
    subprocess.run([cxx,'-std=c++11',*flags,'-I',str(stub),'-I',str(engine),str(stub/'lua_engine_test.cpp'),str(engine/'LuaAnimation.cpp'),str(stub/'script_catalog_mock.cpp'),*objs,'-lm','-o',str(exe)],check=True)
    r=subprocess.run([str(exe),*[str(x) for x in sorted((root/"animations").glob("*.lua"))+sorted((root/"examples").glob("*.lua"))]],check=True,capture_output=True,text=True)
    print(r.stdout,end='');print(r.stderr,end='',file=sys.stderr)
    # A built-in failure could draw an error message, so do not rely on pixel count alone.
    first=r.stdout.split('Lua rain: override,',1)[0]
    if first.count('BUILTIN ')!=5 or any(x in first for x in ('budget exceeded','not enough memory','non-string error','rejected','allocation failed','missing function')):
        raise SystemExit('Built-in script error in host run')
    if 'Lua engine host integration:' not in r.stdout:raise SystemExit('Host run incomplete')

    # Exercise the ESP-specific storage policy with an address-checked mock.
    fs_exe=temp/'script_storage_test'
    subprocess.run([cxx,'-std=c++11',*flags,'-DARDUINO_ARCH_ESP32','-I',str(stub),'-I',str(engine),str(stub/'script_storage_test.cpp'),str(engine/'LuaAnimation.cpp'),str(stub/'script_catalog_mock.cpp'),*objs,'-lm','-o',str(fs_exe)],check=True)
    subprocess.run([str(fs_exe)],check=True)
