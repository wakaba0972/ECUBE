"""Generate a signed, bounded catalog. Existing catalog must validate with the same key."""
import argparse, hashlib, json, pathlib, re, subprocess, tempfile
p=argparse.ArgumentParser();p.add_argument('--source',type=pathlib.Path,required=True);p.add_argument('--index',type=pathlib.Path,required=True);p.add_argument('--bin',type=pathlib.Path,required=True);p.add_argument('--key',type=pathlib.Path,required=True);p.add_argument('--tag',required=True);a=p.parse_args()
version_header=(a.source/'ECUBE_Engine/Version.h').read_text()
version=re.search(r'^#define ECUBE_VERSION "([0-9]+\.[0-9]+)"$',version_header,re.M).group(1)
build=int(re.search(r'^#define ECUBE_BUILD (\d+)$',version_header,re.M).group(1))
if a.tag!='v'+version or version!=f'{build//100}.{build%100}' or not 65<=build<=2147483647: raise SystemExit('Tag/version/build mismatch')
pub=subprocess.check_output(['openssl','pkey','-in',str(a.key),'-pubout']).decode('ascii').strip()
for root in (a.source,a.index):
    if pub not in (root/'ECUBE_Engine/OtaPublicKey.h').read_text(): raise SystemExit('Signing key must match both tagged and main public key headers')
image=a.bin.read_bytes()
if not image or image[0]!=0xe9 or len(image)>1966080: raise SystemExit('Invalid or oversized ESP32 app image')
entry={'version':version,'build':build,'size':len(image),'sha256':hashlib.sha256(image).hexdigest()}
base={'protocol':1,'hardware':'ECUBE-PICO-D4','partition':'ecube-ota-v1'}
folder=a.index/'ota';folder.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory() as tmp:
    t=pathlib.Path(tmp);(t/'pub.pem').write_text(pub+'\n');old=folder/'versions.json';history=[]
    if old.exists():
        envelope=json.loads(old.read_text());data=envelope['payload'].encode('utf-8');(t/'payload').write_bytes(data);(t/'signature').write_bytes(bytes.fromhex(envelope['signature']))
        subprocess.run(['openssl','dgst','-sha256','-verify',str(t/'pub.pem'),'-signature',str(t/'signature'),str(t/'payload')],check=True)
        doc=json.loads(data)
        if any(doc.get(k)!=v for k,v in base.items()): raise SystemExit('Previous catalog incompatible')
        history=doc['versions']
        previous=2147483648
        if not isinstance(history,list) or not 1<=len(history)<=20: raise SystemExit('Invalid previous catalog length')
        for row in history:
            b=row.get('build'); size=row.get('size'); sha=row.get('sha256')
            if type(b) is not int or not 65<=b<previous or row.get('version')!=f'{b//100}.{b%100}' or type(size) is not int or not 1<=size<=1966080 or not isinstance(sha,str) or not re.fullmatch('[0-9a-f]{64}',sha): raise SystemExit('Invalid previous catalog entry')
            previous=b
        if history and build<=max(x['build'] for x in history): raise SystemExit('Release build must increase; never overwrite a released tag')
    history=([entry]+history)[:20]
    for name,rows in [('versions.json',history),('latest.json',[entry])]:
        payload=json.dumps({**base,'versions':rows},separators=(',',':'),ensure_ascii=True)
        sig=subprocess.check_output(['openssl','dgst','-sha256','-sign',str(a.key)],input=payload.encode()).hex()
        output=json.dumps({'payload':payload,'signature':sig},separators=(',',':'))+'\n'
        if len(output)>16384: raise SystemExit('Catalog too large')
        (folder/name).write_text(output,encoding='ascii')
print('Signed release',a.tag,entry['size'],'bytes',entry['sha256'])
