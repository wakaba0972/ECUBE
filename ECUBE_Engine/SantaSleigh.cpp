#include "Animation.h"
#include "SmoothGlyph.h"
#include <math.h>
#include <string.h>
#include <new>
namespace {
constexpr int NX=80,NY=60,CW=3,CH=4;
constexpr float TAU=6.28318530718f;
struct V{float x,y,z;}; struct P{float x,y,q;};
struct Cell{uint16_t color;uint8_t glyph;};
uint32_t hash(uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
float unit(uint32_t n){return (hash(n)&65535u)/65535.f;}
float wrap(float x,float w){return x-w*floorf(x/w);}
struct Snow{float x,y,z,v,phase;};
class SantaSleigh final:public Animation{
 Cell live[NX*NY]{},view[NX*NY]{};
 uint16_t depth[NX*NY]{};
 uint8_t glyphMask[94][CW*CH]{};
 Snow flakes[88];
 V sphere[5][9];
 float age=0,ca=1,sa=0,bob=0;
 int target=-1, destroyedCycle[7]={-999999,-999999,-999999,-999999,-999999,-999999,-999999};
 float eventAge=0, launchX=0,launchY=0;
 unsigned burstSeed=0;
 float villageX(int i)const{return wrap(i*19.f-age*2.1f,133.f)-12.f;}
 int villageCycle(int i)const{return int(floorf((i*19.f-age*2.1f)/133.f));}
 int villageY(int i)const{return 46+i%3;}
 bool ruined(int i)const{return destroyedCycle[i]==villageCycle(i);}
 float blastAge()const{return target>=0?eventAge-1.35f:-1.f;}

 P projected(V p)const{
  float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z;
  float d=12.f+z, y=p.y+bob;
  return {41.f+78.f*x/d,26.f-58.5f*(y+.11f*z)/d,32768.f/d};
 }
 void write(int x,int y,float q,char ch,uint16_t color){if(x<0||x>=NX||y<0||y>=NY||q<=0||q>65535)return;int i=y*NX+x;uint16_t d=uint16_t(q);if(d<=depth[i])return;depth[i]=d;live[i]={color,uint8_t(ch)};}
 void put(V v,char c,uint16_t col){P p=projected(v);if(p.x>=0&&p.x<NX&&p.y>=0&&p.y<NY)write(int(p.x),int(p.y),p.q,c,col);}
 uint16_t shade(uint16_t c,float l){return rgb(int((c>>11)*255.f/31*l),int(((c>>5)&63)*255.f/63*l),int((c&31)*255.f/31*l));}
 void tri(P a,P b,P c,char glyph,uint16_t color){
   float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
   if(fabsf(area)<.0001f)return;
   if(area<0){P t=b;b=c;c=t;area=-area;}
   int x0=int(ceilf(fminf(a.x,fminf(b.x,c.x))-.5f));if(x0<0)x0=0;
   int x1=int(floorf(fmaxf(a.x,fmaxf(b.x,c.x))-.5f));if(x1>=NX)x1=NX-1;
   int y0=int(ceilf(fminf(a.y,fminf(b.y,c.y))-.5f));if(y0<0)y0=0;
   int y1=int(floorf(fmaxf(a.y,fmaxf(b.y,c.y))-.5f));if(y1>=NY)y1=NY-1;
   if(x0>x1||y0>y1)return;
   float dx0=b.y-c.y,dy0=c.x-b.x,dx1=c.y-a.y,dy1=a.x-c.x,dx2=a.y-b.y,dy2=b.x-a.x;
   float px=x0+.5f,py=y0+.5f;
   float w0=dx0*(px-b.x)+dy0*(py-b.y),w1=dx1*(px-c.x)+dy1*(py-c.y),w2=dx2*(px-a.x)+dy2*(py-a.y);
   float inv=1.f/area, dq=(dx0*a.q+dx1*b.q+dx2*c.q)*inv;
   for(int y=y0;y<=y1;++y){float u=w0,v=w1,w=w2,q=(u*a.q+v*b.q+w*c.q)*inv;
     for(int x=x0;x<=x1;++x,u+=dx0,v+=dx1,w+=dx2,q+=dq){
       if(u<-.0001f||v<-.0001f||w<-.0001f)continue;
       int i=y*NX+x;uint16_t d=uint16_t(q);if(d<=depth[i])continue;
       depth[i]=d;
       live[i]={color,uint8_t(glyph)};
     }w0+=dy0;w1+=dy1;w2+=dy2;
   }
 }
 void quad(P a,P b,P c,P d,char glyph,uint16_t color){tri(a,b,c,glyph,color);tri(a,c,d,glyph,color);}

 void face(V a,V b,V c,V d,uint16_t col,char ch='#'){
   V u={b.x-a.x,b.y-a.y,b.z-a.z},v={d.x-a.x,d.y-a.y,d.z-a.z};
   V n={u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
   float len=sqrtf(n.x*n.x+n.y*n.y+n.z*n.z);if(len<.00001f)return;
   float l=.48f+.52f*fabsf((-.32f*n.x+.74f*n.y-.59f*n.z)/len);
   quad(projected(a),projected(b),projected(c),projected(d),ch,shade(col,l));
 }
 void line3(V a,V b,uint16_t col,char ch){P p=projected(a),q=projected(b);int steps=int(ceilf(fmaxf(fabsf(q.x-p.x),fabsf(q.y-p.y))))+1;for(int i=0;i<=steps;++i){float t=float(i)/steps;float x=p.x+(q.x-p.x)*t,y=p.y+(q.y-p.y)*t;if(x>=0&&x<NX&&y>=0&&y<NY)write(int(x),int(y),p.q+(q.q-p.q)*t+6,ch,col);}}
 void ball(V c,V r,uint16_t col,char ch='#',float tilt=0){
   P mesh[5][9];float co=cosf(tilt),si=sinf(tilt);
   for(int i=0;i<5;++i)for(int j=0;j<9;++j){V u=sphere[i][j];float x=u.x*r.x,y=u.y*r.y;mesh[i][j]=projected({c.x+x*co-y*si,c.y+x*si+y*co,c.z+u.z*r.z});}
   for(int i=0;i<4;++i)for(int j=0;j<8;++j){V n=sphere[i][j],m=sphere[i+1][j+1];float l=.58f+.42f*fmaxf(0.f,(-.35f*(n.x+m.x)+.72f*(n.y+m.y)-.60f*(n.z+m.z))*.5f);quad(mesh[i][j],mesh[i][j+1],mesh[i+1][j+1],mesh[i+1][j],ch,shade(col,l));}
 }
 void box(V c,V r,uint16_t col){V p[8];for(int i=0;i<8;++i)p[i]={c.x+((i&1)?r.x:-r.x),c.y+((i&2)?r.y:-r.y),c.z+((i&4)?r.z:-r.z)};constexpr int f[6][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};for(auto& a:f)face(p[a[0]],p[a[1]],p[a[2]],p[a[3]],col,'x');}
 void background(){
   // Fixed stars/moon; three independent scrolling parallax layers below.
   for(int i=0;i<92;++i){int x=hash(i+17)%NX,y=hash(i+431)%37;float l=.55f+.45f*sinf(age*1.9f+unit(i+70)*TAU);write(x,y,12,i%13==0?'*':'.',shade(rgb(160,205,255),l));}
   for(int y=4;y<18;++y)for(int x=58;x<78;++x){float dx=(x-68.f)/8.5f,dy=(y-10.5f)/6.4f;float r=dx*dx+dy*dy;if(r<1){float l=.84f+.16f*unit(x+NX*y);write(x,y,20,r>.82f?':':'@',shade(rgb(255,237,174),l));}}
   for(int layer=0;layer<2;++layer){float off=age*(layer?1.35f:.52f);for(int x=0;x<NX;++x){float u=x+off;float ridge=layer?40.f:35.f;float a=wrap(u,layer?27.f:38.f);ridge-= (layer?7.f:12.f)*(1.f-fabsf(a/(layer?13.5f:19.f)-1.f));ridge+=2.f*sinf(u*.19f+layer);int top=int(ridge);for(int y=top;y<NY;++y){bool cap=y<top+3;uint16_t col=layer?(cap?rgb(92,149,198):rgb(25,53,88)):(cap?rgb(111,153,187):rgb(35,61,102));write(x,y,30+layer*10,cap?'*':y%3==0?':':'.',col);}}}
   for(int x=0;x<NX;++x){float u=x+age*3.1f;int top=48+int(2*sinf(u*.14f)+1.4f*sinf(u*.31f));for(int y=top;y<NY;++y){bool glint=hash(int(u)+y*311)%17==0;write(x,y,60,glint?'*':y==top?'_':'.',glint?rgb(194,231,255):rgb(74,117,160));}}
   // Small warm-lit village, roofs and snowy pine trees drift beneath the flight.
   for(int i=0;i<7;++i){int x=int(villageX(i));int y=villageY(i);if(i%3==1){for(int k=0;k<8;++k){int w=k/2;for(int j=-w;j<=w;++j)write(x+j,y-9+k,83,'^',j==-w?rgb(180,221,246):rgb(35,118,112));}write(x,y-1,84,'|',rgb(108,79,59));}else if(ruined(i)){for(int j=-4;j<=4;++j){write(x+j,y,81,'#',rgb(69,56,58));if(hash(i*31+j+10)%3==0)write(x+j,y-1,82,'*',rgb(115,74,56));}}else{for(int k=0;k<5;++k)for(int j=-k;j<=k;++j)write(x+j,y-9+k,80,k==4?'_':'#',rgb(177,207,232));for(int k=0;k<5;++k)for(int j=-4;j<=4;++j)write(x+j,y-4+k,81,'#',rgb(89,65,69));for(int j=-2;j<=2;j+=4)write(x+j,y-2,82,'@',rgb(255,190,55));write(x,y,82,'|',rgb(125,89,60));}}
 }
 void sleigh(){
   const uint16_t red=rgb(240,32,53),gold=rgb(255,202,53),white=rgb(249,247,232);
   // Sculpted side profile, extruded across both sides; curved gold runners.
   constexpr float xs[]={-4.75f,-4.30f,-3.60f,-2.65f,-1.75f,-1.44f};
   constexpr float ys[]={.45f,.02f,-.13f,-.10f,.12f,.58f};
   for(int j=0;j<5;++j){float a=xs[j],b=xs[j+1],ya=ys[j],yb=ys[j+1];for(int sign=-1;sign<=1;sign+=2){float z=sign*.79f;face({a,-.7f,z},{b,-.7f,z},{b,yb,z},{a,ya,z},red,'#');line3({a,ya,z},{b,yb,z},gold,'=');}face({a,-.7f,-.79f},{a,-.7f,.79f},{b,-.7f,.79f},{b,-.7f,-.79f},red);}
   face({xs[0],-.7f,-.79f},{xs[0],-.7f,.79f},{xs[0],ys[0],.79f},{xs[0],ys[0],-.79f},red);
   face({xs[5],-.7f,-.79f},{xs[5],-.7f,.79f},{xs[5],ys[5],.79f},{xs[5],ys[5],-.79f},red);
   for(int s=-1;s<=1;s+=2){float z=s*.86f;line3({-4.7f,-1.06f,z},{-1.8f,-1.06f,z},gold,'=');line3({-1.8f,-1.06f,z},{-1.36f,-.84f,z},gold,'/');line3({-1.36f,-.84f,z},{-1.25f,-.52f,z},gold,'*');for(float x=-4.1f;x< -2.f;x+=1.9f)line3({x,-1.06f,z},{x,-.63f,z},gold,'|');}
   ball({-4.05f,.35f,0},{.7f,.86f,.72f},rgb(166,83,36),'#',.18f);line3({-4.1f,1.06f,-.25f},{-3.8f,1.12f,.25f},gold,'*');
   box({-4.18f,.72f,-.47f},{.32f,.29f,.29f},rgb(38,210,132));box({-3.78f,.82f,.52f},{.27f,.26f,.24f},rgb(210,65,210));line3({-4.18f,1.02f,-.76f},{-4.18f,1.02f,-.18f},gold,'+');
   // Santa: rounded red coat, fur trim, black belt, mittens, face and floppy hat.
   float sx=-2.88f;
   ball({sx,.55f,0},{.59f,.75f,.56f},red,'#',-.13f);
   ball({sx,.28f,0},{.60f,.13f,.57f},rgb(30,32,43),'@');box({sx+.29f,.29f,-.52f},{.13f,.10f,.055f},gold);
   ball({sx,1.13f,0},{.46f,.12f,.45f},white,'@');
   ball({sx+.12f,1.50f,0},{.39f,.43f,.37f},rgb(255,184,142),'#');
   ball({sx+.26f,1.29f,0},{.37f,.31f,.38f},white,'@',-.22f);
   ball({sx+.43f,1.48f,-.02f},{.13f,.12f,.14f},rgb(255,153,117),'o');
   put({sx+.31f,1.60f,-.29f},'o',rgb(40,35,44));put({sx+.31f,1.60f,.29f},'o',rgb(40,35,44));
   ball({sx+.08f,1.82f,0},{.44f,.115f,.41f},white,'@');ball({sx-.09f,2.00f,0},{.34f,.32f,.32f},red,'#',.55f);ball({sx-.34f,2.16f,0},{.24f,.15f,.19f},red,'#');ball({sx-.55f,2.14f,0},{.15f,.15f,.15f},white,'@');
   for(int s=-1;s<=1;s+=2){float z=s*.43f;float lift=.08f*sinf(age*4.f+s);if(s<0&&target>=0&&eventAge<.42f)lift+=.58f*sinf(eventAge/.42f*3.14159265f);ball({sx+.46f,.83f+lift,z},{.44f,.20f,.20f},red,'#',-.25f);ball({sx+.79f,.74f+lift,z},{.12f,.17f,.17f},white,'@');ball({sx+.93f,.74f+lift,z},{.16f,.14f,.15f},rgb(54,32,36),'@');}
 }
 void deer(float x,float z,float phase){
   float t=age*7.f+phase, y=.17f*sinf(t);const uint16_t fur=rgb(193,117,54),cream=rgb(255,215,151),horn=rgb(231,199,137),hoof=rgb(55,41,39);
   ball({x,y+.15f,z},{.65f,.40f,.35f},fur,'#');ball({x+.43f,y+.46f,z},{.26f,.50f,.25f},fur,'#',-.45f);
   ball({x+.78f,y+.83f,z},{.38f,.25f,.24f},fur,'#',-.14f);ball({x+1.03f,y+.74f,z},{.25f,.15f,.20f},cream,'o');ball({x+1.23f,y+.75f,z},{.11f,.11f,.11f},x>2?rgb(255,42,50):hoof,'@');
   for(int s=-1;s<=1;s+=2){float zz=z+s*.20f;put({x+.84f,y+.92f,zz+s*.03f},'o',hoof);ball({x+.57f,y+1.03f,zz},{.20f,.11f,.10f},fur,'^',-.6f);V a={x+.64f,y+1.0f,zz},b={x+.43f,y+1.37f,zz+s*.09f},c={x+.59f,y+1.68f,zz+s*.18f};line3(a,b,horn,'/');line3(b,c,horn,'|');line3(b,{x+.15f,y+1.55f,zz+s*.17f},horn,'Y');line3({x+.51f,y+1.51f,zz+s*.13f},{x+.77f,y+1.62f,zz+s*.24f},horn,'/');}
   ball({x-.73f,y+.36f,z},{.22f,.13f,.15f},cream,'*',.45f);
   for(int i=0;i<4;++i){float a=t+(i%2?3.14159f:0)+(i>=2?1.2f:0),xx=x+(i>=2?.41f:-.42f),zz=z+(i%2?.24f:-.24f);V hip={xx,y-.08f,zz},knee={xx+.33f*sinf(a),y-.46f+.12f*cosf(a),zz},foot={knee.x+.29f*sinf(a+.85f),knee.y-.33f+.12f*sinf(a),zz};line3(hip,knee,fur,'#');line3(knee,foot,cream,'/');ball(foot,{.12f,.085f,.12f},hoof,'@');}
   // Red harness and bell, with reins connected to the moving heads.
   for(int s=-1;s<=1;s+=2){float zz=z+s*.32f;line3({x+.30f,y+.45f,zz},{x+.05f,y-.13f,zz},rgb(247,49,56),'#');put({x+.18f,y+.10f,zz},'*',rgb(255,220,60));}
 }
 void giftEffect(){
   if(target<0)return;
   float cx=villageX(target),cy=villageY(target)-4.f;
   if(eventAge<1.35f){
     float u=fmaxf(0.f,(eventAge-.22f)/1.13f);
     float x=launchX+(cx-launchX)*u,y=launchY+(cy-launchY)*u-7.f*sinf(u*3.14159265f);
     if(eventAge<.22f)return;
     for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)write(int(x)+dx,int(y)+dy,4100,dx==0||dy==0?'+':'#',dx==0||dy==0?rgb(255,225,95):rgb(230,45,60));
     return;
   }
   float t=blastAge(),flash=expf(-t*3.8f),fire=fmaxf(0.f,1.f-t/3.2f);
   // Warm reflected light on existing scenery and a sparse luminous sky veil.
   for(int y=0;y<NY;++y)for(int x=0;x<NX;++x){int i=y*NX+x;float dx=x-cx,dy=(y-cy)*1.15f;float a=(.72f*flash+.19f*fire)*expf(-(dx*dx+dy*dy)/850.f);if(a<.025f)continue;
     Cell& c=live[i];if(!c.glyph){if(unit(i+burstSeed*91)<a*.85f){c.glyph='.';c.color=rgb(int(240*a),int(145*a),int(55*a));depth[i]=10;}continue;}
     uint16_t b=c.color;c.color=rgb(int((b>>11)*255.f/31*(1-a)+255*a),int(((b>>5)&63)*255.f/63*(1-a)+150*a),int((b&31)*255.f/31*(1-a)+48*a));
   }
   if(t<.48f){float radius=2.f+14.f*t;for(int y=-9;y<=9;++y)for(int x=-13;x<=13;++x){float d=sqrtf(x*x+y*y*1.65f);if(d<radius)write(int(cx)+x,int(cy)+y,130,d<radius*.48f?'@':'*',d<radius*.48f?rgb(255,250,210):rgb(255,154,32));}}
   // Stylized expanding sparks, roof fragments and rising smoke; no new framebuffer.
   for(int j=0;j<78;++j){float life=.5f+1.7f*unit(j+burstSeed*101);if(t>=life)continue;float ang=TAU*unit(j*19+burstSeed*7),speed=5.f+15.f*unit(j*13+9);float x=cx+cosf(ang)*speed*t,y=cy+sinf(ang)*speed*t*.68f+3.f*t*t;float fade=1-t/life;uint16_t color=j%7==0?rgb(150,104,74):shade(rgb(255, j%3==0?220:94,35),.25f+.75f*fade);write(int(x),int(y),125,j%7==0?'#':j%3==0?'*':'+',color);}
   for(int j=0;j<32;++j){float u=t-.20f-unit(j*31+8)*.9f;if(u<0||u>2.4f)continue;float x=cx+(unit(j*17+2)-.5f)*(3+5*u)-u*1.4f,y=cy-u*(3+4*unit(j+29));write(int(x),int(y),100,j%3==0?'o':':',shade(rgb(130,123,135),fmaxf(.12f,1-u/2.4f)));}
   for(int j=0;j<14&&t<2.8f;++j){float x=cx+(unit(j*31+2)-.5f)*7,y=cy+3-unit(j*11+int(t*14))*4;write(int(x),int(y),135,j%2?'*':'^',shade(rgb(255,100+int(100*unit(j+5)),24),fmaxf(.1f,fire)));}
 }
 void raster(){
   memset(live,0,sizeof live);memset(depth,0,sizeof depth);background();if(eventAge>=1.35f)giftEffect();
   float angle=.18f+.38f*sinf(age*.28f);ca=cosf(angle);sa=sinf(angle);bob=.25f*sinf(age*1.7f)+.09f*sinf(age*3.7f);
   sleigh();deer(.05f,.58f,.4f);deer(.48f,-.88f,1.7f);deer(2.74f,0,2.9f);
   for(int s=-1;s<=1;s+=2){float z=s*.5f;float y=.17f*sinf(age*7.f+(s>0?.4f:1.7f));float x=s>0?.05f:.48f;V a={-1.95f,.74f+.08f*sinf(age*4.f+s),z},b={x-.9f,.35f,z},c={x+.68f,.62f+y,z};line3(a,b,rgb(219,167,83),'.');line3(b,c,rgb(219,167,83),'-');line3({x+.85f,.48f+y,z},{3.40f,.62f+.17f*sinf(age*7.f+2.9f),z*.3f},rgb(204,155,79),'-');}
   if(eventAge<1.35f)giftEffect();
   // Golden trail curves away behind the sleigh, twinkling at varying depths.
   for(int i=0;i<46;++i){float t=wrap(age*.65f+float(i)/46.f,1.f);float x=-4.9f-2.5f*t,y=-.55f-.8f*t+.25f*sinf(t*16.f+age*3.f);float z=(unit(i+12)-.5f)*1.6f;put({x,y,z},i%5==0?'*':'.',shade(rgb(255,203,52),.35f+.65f*(1-t)));}
   for(int i=0;i<88;++i){const auto& f=flakes[i];float x=wrap(f.x-age*f.v+1.5f*sinf(age*1.4f+f.phase),80.f);float y=wrap(f.y+age*(1.8f+f.v*.4f),60.f);float q=f.z;write(int(x),int(y),q,i%9==0?'*':i%3==0?'+':'.',shade(rgb(222,240,255),q>3000?.95f:.6f));}
 }
 public:
 bool begin()override{
   for(int c=33;c<=126;++c){
     const uint8_t* src=glyphLevel0+(c-32)*18;
     for(int y=0;y<CH;++y)for(int x=0;x<CW;++x){
       int sum=0, mx=CW-1-x;
       for(int sy=0;sy<7;++sy)for(int sx=0;sx<5;++sx){
         int wx=(mx+1)*5<(sx+1)*CW?(mx+1)*5:(sx+1)*CW;
         wx-=mx*5>sx*CW?mx*5:sx*CW;
         int wy=(y+1)*7<(sy+1)*CH?(y+1)*7:(sy+1)*CH;
         wy-=y*7>sy*CH?y*7:sy*CH;
         if(wx>0&&wy>0)sum+=wx*wy*smoothglyph::coverage(src,sy*5+sx);
       }
       glyphMask[c-33][y*CW+x]=uint8_t((sum+17)/35);
     }
   }
   for(int i=0;i<5;++i)for(int j=0;j<9;++j){float a=-TAU*.25f+TAU*.5f*i/4.f,b=TAU*j/8.f;sphere[i][j]={cosf(a)*cosf(b),sinf(a),cosf(a)*sinf(b)};}
   for(int i=0;i<88;++i)flakes[i]={80*unit(i+100),60*unit(i+200),i%4==0?3700.f:1500.f+900.f*unit(i+300),2.f+5.f*unit(i+400),TAU*unit(i+500)};
   raster();return true;
 }
 void throwGift()override{
   if(target>=0)return;
   P hand=projected({-1.95f,.74f,-.43f});float best=1e9f;
   for(int i=0;i<7;++i){if(i%3==1||ruined(i))continue;float x=villageX(i);if(x<8||x>NX-6)continue;float dx=x-hand.x,dy=villageY(i)-4-hand.y;float d=dx*dx+dy*dy;if(d<best){best=d;target=i;}}
   if(target>=0){eventAge=0;launchX=hand.x;launchY=hand.y;++burstSeed;}
 }
 void update(float dt)override{age+=dt;if(target>=0){float old=eventAge;eventAge+=dt;if(old<1.35f&&eventAge>=1.35f)destroyedCycle[target]=villageCycle(target);if(eventAge>=5.f){target=-1;eventAge=0;}}raster();}
 void snapshot()override{memcpy(view,live,sizeof view);}
 void renderStrip(uint16_t* out,int y)override{
   memset(out,0,LCD_W*STRIP*sizeof(uint16_t));
   for(int row=y/CH;row<NY&&row*CH<y+STRIP;++row){
     for(int col=0;col<NX;++col){
       const Cell& c=view[row*NX+col];if(c.glyph<33||c.glyph>126)continue;
       const uint8_t* mask=glyphMask[c.glyph-33];
       int px=LCD_W-(col+1)*CW;
       for(int dy=0;dy<CH;++dy){int py=row*CH+dy-y;if(py<0||py>=STRIP)continue;
         for(int dx=0;dx<CW;++dx){int a=mask[dy*CW+dx];if(a)out[py*LCD_W+px+dx]=smoothglyph::blend(0,c.color,a);}
       }
     }
   }
 }
};
}
Animation* makeSantaSleigh(){return new(std::nothrow) SantaSleigh;}
