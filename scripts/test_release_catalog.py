"""Exercise the real release script with ephemeral signing keys and synthetic app bytes."""
import hashlib, json, pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
script=root/'scripts/release_catalog.py'
with tempfile.TemporaryDirectory() as d:
    p=pathlib.Path(d); source=p/'source'; index=p/'index'; key=p/'test-key.pem'; binary=p/'firmware.bin'
    for r in [source,index]: (r/'ECUBE_Engine').mkdir(parents=True)
    subprocess.run(['openssl','genpkey','-algorithm','EC','-pkeyopt','ec_paramgen_curve:prime256v1','-out',str(key)],check=True)
    pub=subprocess.check_output(['openssl','pkey','-in',str(key),'-pubout']).decode()
    for r in [source,index]: (r/'ECUBE_Engine/OtaPublicKey.h').write_text(pub)
    binary.write_bytes(b'\xe9'+b'test-only image')
    def release(version, build, tag=None, ok=True):
        (source/'ECUBE_Engine/Version.h').write_text(f'#define ECUBE_VERSION "{version}"\n#define ECUBE_BUILD {build}\n')
        cmd=['python',str(script),'--source',str(source),'--index',str(index),'--bin',str(binary),'--key',str(key),'--tag',tag or 'v'+version]
        run=subprocess.run(cmd,capture_output=True,text=True)
        assert (run.returncode==0)==ok, (version,build,run.stdout,run.stderr)
        if not ok:return
        for name in ['latest.json','versions.json']:
            envelope=json.loads((index/'ota'/name).read_text()); payload=envelope['payload'].encode()
            (p/'payload').write_bytes(payload);(p/'sig').write_bytes(bytes.fromhex(envelope['signature']));(p/'pub').write_text(pub)
            subprocess.run(['openssl','dgst','-sha256','-verify',str(p/'pub'),'-signature',str(p/'sig'),str(p/'payload')],check=True,stdout=subprocess.DEVNULL)
            rows=json.loads(payload)['versions'];assert rows[0]['build']==build and rows[0]['version']==version and rows[0]['sha256']==hashlib.sha256(binary.read_bytes()).hexdigest()
    for v,b in [('0.74',74),('0.75',75),('0.76',76),('1.0',100),('1.1',101),('1.10',110),('2.0',200)]:release(v,b)
    old=(index/'ota/versions.json').read_bytes()
    for v,b,t in [('0.100',100,None),('2.00',200,None),('2.1',200,None),('2.1',201,'v2.2'),('2.0',200,None),('1.99',199,None),('21474836.48',2147483648,None)]:
        release(v,b,t,False);assert (index/'ota/versions.json').read_bytes()==old
    # A modified signed index must not be accepted.
    env=json.loads(old);env['payload']=env['payload'].replace('"build":200','"build":201');(index/'ota/versions.json').write_text(json.dumps(env));release('2.1',201,ok=False)
print('Signed release tests passed (0.x to 1.x to 2.x, monotonicity, tag mismatch, tampering)')
