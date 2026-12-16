#!/usr/bin/env python3
"""Publish a bounded, independently signed Lua catalog for an immutable commit."""
import argparse, hashlib, json, pathlib, re, subprocess, tempfile
MAX_SCRIPT=8192; MAX_TOTAL=40*1024; MAX_EXTRA=5; API=4
BUILTINS={'rain','aquarium','christmas','snow_globe','santa_sleigh'}

def canonical(obj): return json.dumps(obj,separators=(',',':'),ensure_ascii=True).encode('ascii')
def openssl(*args, data=None): return subprocess.check_output(['openssl',*map(str,args)],input=data)
def validate_previous(path,pub):
    if not path.exists():return 0
    envelope=json.loads(path.read_text(encoding='utf-8'));payload=envelope['payload'].encode('ascii')
    with tempfile.TemporaryDirectory() as d:
        p=pathlib.Path(d);(p/'pub.pem').write_bytes(pub);(p/'sig').write_bytes(bytes.fromhex(envelope['signature']));(p/'payload').write_bytes(payload)
        openssl('dgst','-sha256','-verify',p/'pub.pem','-signature',p/'sig',p/'payload')
    doc=json.loads(payload)
    if doc.get('hardware')!='ECUBE-PICO-D4' or doc.get('protocol')!=1 or type(doc.get('engine_api')) is not int or not 2<=doc['engine_api']<=API:raise ValueError('Previous script catalog incompatible')
    rev=doc['revision']
    if type(rev) is not int or not 0<rev<2147483647:raise ValueError('Invalid revision')
    return rev

def make_catalog(root,key,commit,output):
    if not re.fullmatch('[0-9a-f]{40}',commit):raise ValueError('Invalid immutable commit')
    pub=openssl('pkey','-in',key,'-pubout')
    if pub.decode('ascii').strip() not in (root/'ECUBE_Engine/OtaPublicKey.h').read_text():raise ValueError('Signing key does not match firmware public key')
    rows=[];extra=total=0
    for path in sorted((root/'animations').glob('*.lua')):
        name=path.stem
        if not re.fullmatch('[a-z0-9_]{1,20}',name):raise ValueError(f'Invalid script ID: {name}')
        # Git object is authoritative: reject uncommitted content and symlinks.
        if path.is_symlink():raise ValueError(f'Symlink not permitted: {path}')
        body=path.read_bytes()
        committed=subprocess.check_output(['git','-C',str(root),'show',f'{commit}:animations/{path.name}'])
        if body!=committed:raise ValueError(f'Uncommitted animation: {name}')
        if not 0<len(body)<=MAX_SCRIPT or b'\0' in body:raise ValueError(f'Invalid size or content: {name}')
        body.decode('utf-8');total+=len(body);extra+=name not in BUILTINS
        rows.append({'id':name,'size':len(body),'sha256':hashlib.sha256(body).hexdigest()})
    if total>MAX_TOTAL or extra>MAX_EXTRA or len(rows)>10:raise ValueError('Animation catalog exceeds device capacity (40 KiB, five extras)')
    old=validate_previous(output,pub)
    payload=canonical({'protocol':1,'hardware':'ECUBE-PICO-D4','engine_api':API,'revision':old+1,'commit':commit,'animations':rows})
    signature=openssl('dgst','-sha256','-sign',key,data=payload).hex()
    encoded=canonical({'payload':payload.decode('ascii'),'signature':signature})+b'\n'
    if len(encoded)>4096:raise ValueError('Catalog too large')
    output.parent.mkdir(parents=True,exist_ok=True);tmp=output.with_suffix('.tmp');tmp.write_bytes(encoded);tmp.replace(output)
    print(f'Signed animation revision {old+1}: {len(rows)} scripts, {total} bytes, commit {commit}')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);p.add_argument('--key',type=pathlib.Path,required=True);p.add_argument('--commit',required=True);p.add_argument('--output',type=pathlib.Path,required=True);a=p.parse_args();make_catalog(a.source,a.key,a.commit,a.output)
