"""Generate one EC P-256 signing key outside the repository; retain it securely."""
import argparse, pathlib, subprocess, os
ROOT=pathlib.Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser();p.add_argument('private_key',type=pathlib.Path);a=p.parse_args();key=a.private_key.expanduser().resolve()
if ROOT in key.parents: raise SystemExit('Private key must be outside the repository')
if not key.exists():
    key.parent.mkdir(parents=True,exist_ok=True)
    fd=os.open(key,os.O_WRONLY|os.O_CREAT|os.O_EXCL,0o600)
    try:
        with os.fdopen(fd,'wb') as out: subprocess.run(['openssl','genpkey','-algorithm','EC','-pkeyopt','ec_paramgen_curve:prime256v1'],stdout=out,check=True)
    except BaseException:
        key.unlink(missing_ok=True);raise
pub=subprocess.check_output(['openssl','pkey','-in',str(key),'-pubout']).decode('ascii').strip()
header=ROOT/'ECUBE_Engine/OtaPublicKey.h'
header.write_text('#pragma once\n// Public signing key only; never include the private key.\nstatic const char ECUBE_OTA_PUBLIC_KEY[] = R"PEM('+pub+'\n)PEM";\n',encoding='ascii')
print('Public key header updated. Keep the private key outside Git, back it up securely, and set repository Actions secret ECUBE_OTA_SIGNING_KEY from the PEM file.')
