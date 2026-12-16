#!/usr/bin/env python3
"""Host-only tests: actual OTA.cpp catalog block, real ECDSA/SHA256 (OpenSSL), fake HTTP/FS."""
from pathlib import Path
import os, shutil, subprocess, tempfile, ctypes.util
import publish_animations as publisher
from publish_animations import make_catalog
root=Path(__file__).resolve().parents[1]
lib=ctypes.util.find_library('cjson')
if not lib:raise SystemExit('Host test needs libcjson1/libcjson-dev and OpenSSL development headers')
def run(*cmd,**kw):return subprocess.run(list(map(str,cmd)),check=True,**kw)
with tempfile.TemporaryDirectory() as d:
    t=Path(d);repo=t/'repo';repo.mkdir();(repo/'animations').mkdir();(repo/'ECUBE_Engine').mkdir()
    key=t/'private.pem';pub=t/'public.pem';run('openssl','ecparam','-name','prime256v1','-genkey','-noout','-out',key);run('openssl','pkey','-in',key,'-pubout','-out',pub)
    (repo/'ECUBE_Engine/OtaPublicKey.h').write_text(pub.read_text())
    run('git','init','-q',repo);run('git','-C',repo,'config','user.name','Host test');run('git','-C',repo,'config','user.email','host@example.invalid')
    def rev(n,galaxy):
        (repo/'animations/rain.lua').write_text('function init() end\nfunction update(dt) end\n')
        g=repo/'animations/galaxy.lua'
        if galaxy:g.write_text('function init() end\nfunction update(dt) end\n--'+galaxy+'\n')
        elif g.exists():g.unlink()
        run('git','-C',repo,'add','-A');run('git','-C',repo,'commit','-qm',f'revision {n}');commit=subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD']).decode().strip();out=t/'manifest.json';make_catalog(repo,key,commit,out)
        dest=t/f'rev{n}';dest.mkdir();shutil.copy(out,dest/'manifest.json');(dest/'commit.txt').write_text(commit);[shutil.copy(p,dest/p.name) for p in (repo/'animations').glob('*.lua')];return dest
    # Preserve monotonic revisions and load a previous API-2 bank on API-4 firmware.
    publisher.API=2
    a=rev(1,'FIRST')
    publisher.API=4
    b,c=rev(2,'SECOND'),rev(3,None)
    text=(root/'ECUBE_Engine/OTA.cpp').read_text()
    (t/'catalog_actual.inc').write_text(text[text.index('// Signed, independent animation distribution.'):])
    (t/'catalog_helpers.inc').write_text(text[text.index('int nibble('):text.index('bool versionValid(')]+'\nusing Json=std::unique_ptr<cJSON,decltype(&cJSON_Delete)>;\n')
    exe=t/'catalog_test';run('g++','-std=c++11','-O2','-I'+str(t),'-I'+str(root/'tests/host'),'-I'+str(root/'ECUBE_Engine'),root/'tests/host/script_catalog_test.cpp','-l:'+lib,'-lcrypto','-o',exe);run(exe,pub,a,b,c)
