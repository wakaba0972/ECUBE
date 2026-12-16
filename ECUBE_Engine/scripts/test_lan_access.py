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
