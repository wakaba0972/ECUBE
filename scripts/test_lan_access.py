from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'ECUBE_Engine/Settings.cpp').read_text()
fn=s[s.index('bool authorized(){'):s.index('String pageHeader(')]
mock=r'''
#include <cstdint>
#include <cassert>
struct IPAddress {uint32_t v; IPAddress(unsigned a,unsigned b,unsigned c,unsigned d):v(a|(b<<8)|(c<<16)|(d<<24)){} operator uint32_t() const{return v;} bool operator==(IPAddress x)const{return v==x.v;} bool operator!=(IPAddress x)const{return v!=x.v;}};
constexpr int WL_CONNECTED=3;
struct Wifi {IPAddress ap{192,168,4,1},sta{192,168,137,80},mask{255,255,255,0};int state=WL_CONNECTED; IPAddress softAPIP(){return ap;} IPAddress localIP(){return sta;} IPAddress subnetMask(){return mask;} int status(){return state;}} WiFi;
struct Client {IPAddress local{192,168,4,1},remote{192,168,4,2};IPAddress localIP(){return local;} IPAddress remoteIP(){return remote;}};
struct Server {Client c; int status=0;Client client(){return c;}void send(int n,const char*,const char*){status=n;}} obj,*server=&obj;
bool apOK=true,idleTracking=false;uint32_t idleSince=0;uint32_t millis(){return 1234;}
'''
main=r'''
int main(){assert(authorized()&&idleTracking&&idleSince==1234);obj.c.local=WiFi.sta;obj.c.remote=IPAddress(192,168,137,99);assert(authorized());obj.c.remote=IPAddress(8,8,8,8);idleSince=0;assert(!authorized()&&obj.status==403&&idleSince==0);obj.c.remote=IPAddress(192,168,137,99);WiFi.state=0;assert(!authorized());WiFi.state=WL_CONNECTED;WiFi.mask=IPAddress(0,0,0,0);assert(!authorized());obj.c.local=WiFi.ap;assert(authorized());apOK=false;assert(!authorized());}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'test.cpp'; exe=Path(d)/'test.exe';p.write_text(mock+fn+main)
    subprocess.run(['g++','-std=c++11',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
assert 'server->arg("token")!=formToken' in s
assert 'server->on("/api/keepalive",HTTP_GET,keepalive)' in s
print('AP/LAN authorization and idle refresh host tests passed')

# Exercise the actual idle service block, including wraparound and busy grace.
start=s.index('   if(probeBusy||scanPending||staPending){idleTracking=false;return false;}')
end=s.index('\n }',start)
block=s[start:end]
config=(root/'ECUBE_Engine/Config.h').read_text()
import re
limit=re.search(r'constexpr uint32_t SETTINGS_AP_IDLE_MS=\d+;',config).group()
assert limit.endswith('60000;')
idle_test=r'''
#include <cstdint>
#include <cassert>
struct Log {void println(const char*){}} Serial;
bool idleTracking=false,exitRequested=false,probeBusy=false,scanPending=false,staPending=false,pageStarting=true,pageDirty=false;
uint32_t idleSince=0;
'''+limit+'\nbool service(uint32_t now){\n'+block+r'''
return exitRequested;}
int main(){
 assert(!service(100));assert(!pageStarting&&pageDirty);assert(!service(60099));assert(service(60100));
 exitRequested=false;idleTracking=true;idleSince=100;
 // Both interfaces reset the same timer, as checked in the authorization test.
 for(uint32_t t=5100;t<120000;t+=5000){idleSince=t;assert(!service(t));}
 assert(!service(idleSince+59999));assert(service(idleSince+60000));
 exitRequested=false;probeBusy=true;assert(!service(900000));assert(!idleTracking);
 probeBusy=false;assert(!service(900001));assert(!service(960000));assert(service(960001));
 exitRequested=false;idleTracking=true;idleSince=0xfffffff0u;
 assert(!service(idleSince+59999u));assert(service(idleSince+60000u));
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'idle.cpp'; exe=Path(d)/'idle.exe';p.write_text(idle_test)
    subprocess.run(['g++','-std=c++11',str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
header=s[s.index('String pageHeader('):s.index('void formStart(')]
assert 'if(!wifi&&!firmware)h+=F("<script>' not in header
assert 'setInterval(heartbeat,5000)' in header and "fetch('/api/keepalive'" in header
assert 'softAPgetStationNum' not in block
print('Unified 60-second idle, busy grace and wraparound tests passed')
