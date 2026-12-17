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

class GiftDog final:public Animation{
 Cell live[NX*NY]{},view[NX*NY]{};
 uint16_t depth[NX*NY]{};
 uint8_t glyphMask[94][CW*CH]{};

 V sphere[7][13];
 float age=0,ca=1,sa=0,bob=0,petAge=10.f; uint32_t petSeed=0;
 float wagPhase=0.f;
 float ambientAge=0.f; uint32_t ambientSeed=0;
 P projected(V p)const{
  float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z;
  float d=12.f+z, y=p.y+bob;
  return {40.f+119.f*x/d,30.f-99.f*(y+.15f*z)/d,32768.f/d};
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
   P mesh[7][13];float co=cosf(tilt),si=sinf(tilt);
   for(int i=0;i<7;++i)for(int j=0;j<13;++j){V u=sphere[i][j];float x=u.x*r.x,y=u.y*r.y;mesh[i][j]=projected({c.x+x*co-y*si,c.y+x*si+y*co,c.z+u.z*r.z});}
   for(int i=0;i<6;++i)for(int j=0;j<12;++j){V n=sphere[i][j],m=sphere[i+1][j+1];float l=.58f+.42f*fmaxf(0.f,(-.35f*(n.x+m.x)+.72f*(n.y+m.y)-.60f*(n.z+m.z))*.5f);quad(mesh[i][j],mesh[i][j+1],mesh[i+1][j+1],mesh[i+1][j],ch,shade(col,l));}
 }
 float smooth(float x){x=fmaxf(0.f,fminf(1.f,x));return x*x*(3.f-2.f*x);}
 float pressure(){return smooth((petAge-.22f)/.28f)*(1.f-smooth((petAge-1.55f)/.28f));}
 void dog(float t){
   // Adult collie proportions: long muzzle, smaller skull, deep chest, long forelegs.
   const float y=1.35f+.055f*sinf(t*2.1f),z=-1.0f;
   const float press=pressure();
   const float shake=petAge>=2.05f&&petAge<2.62f? .19f*sinf((petAge-2.05f)*TAU*5.f)*sinf((petAge-2.05f)*3.14159f/.57f):0.f;
   const float sway=.035f*sinf(t*1.7f)+shake*.65f,tilt=.07f*sinf(t*1.7f)+shake;
   const uint16_t fur=rgb(71,78,92),cream=rgb(248,245,231),ear=rgb(49,55,68),pink=rgb(233,119,143),dark=rgb(12,15,22),collar=rgb(230,42,65),gold=rgb(255,210,78);
   // Tail sweeps behind the seated body, with a tapered white feathered tip.
   float wag=.85f*sinf(wagPhase);
   for(int i=0;i<=10;++i){float v=i/10.f;float angle=.8f+wag;V p={.55f+2.25f*v*sinf(angle),-2.36f+.24f*sinf(v*3.14f),z+ .85f+2.25f*v*cosf(angle)};ball(p,{.29f-.16f*v,.23f-.12f*v,.29f-.16f*v},v>.69f?cream:fur,i%2?'#':'+');}
   ball({0,y-2.25f,z+.64f},{.93f,1.25f,1.06f},fur,'#');
   for(int sign=-1;sign<=1;sign+=2){
     ball({sign*.78f,y-2.72f,z+.52f},{.54f,.68f,.76f},fur,'#');
     ball({sign*.80f,y-3.27f,z-.05f},{.38f,.22f,.50f},cream,'+');
     ball({sign*.44f,y-1.88f,z-.22f},{.38f,.83f,.43f},fur,'#');
     ball({sign*.43f,y-2.75f,z-.55f},{.23f,.76f,.25f},cream,'+');
     ball({sign*.43f,y-3.29f,z-.78f},{.31f,.21f,.43f},cream,'#');
     for(int j=-1;j<=1;++j)line3({sign*.43f+j*.13f,y-3.28f,z-1.19f},{sign*.43f+j*.13f,y-3.39f,z-1.14f},fur,'.');
   }
   ball({0,y-1.55f,z-.30f},{.64f,1.02f,.49f},cream,'#');
   for(int j=-3;j<=3;++j){float x=j*.15f;ball({x,y-1.55f-.12f*(3-abs(j)),z-.69f},{.13f,.45f,.14f},cream,j<0?'\\':'/');}
   ball({0,y-.77f-.09f*press,z+.04f-.15f*press},{.57f,.70f,.53f+.12f*press},fur,'#');
   // Head-local rotation keeps facial features aligned while leaning into a pet.
   float co=cosf(tilt),si=sinf(tilt);
   auto h=[&](float x,float yy,float zz){return V{sway+x*co-yy*si,y+x*si+yy*co-.22f*press,z+zz-.28f*press};};
   ball(h(0,.04f,0),{.91f,.65f,.76f},fur,'#',tilt);
   for(int sign=-1;sign<=1;sign+=2){
     float x=sign*.68f;
     ball(h(x,.52f,.12f),{.24f,.44f,.24f},ear,'#',tilt-sign*.30f);
     ball(h(x+sign*.12f,.76f,.04f),{.16f,.23f,.19f},ear,'#',tilt+sign*.48f);
     ball(h(x,.52f,-.10f),{.10f,.23f,.055f},rgb(153,104,119),'+',tilt-sign*.30f);
     // Relaxed, half-closed smiling eyes; occasional soft blink.
     float blink=fmodf(t+1.1f,4.2f),eh=(press>.15f||blink<.23f)?.025f:.075f+.025f*sinf(t*1.7f);
     ball(h(sign*.43f,.16f,-.66f),{.19f,eh,.11f},dark,'@',tilt+sign*.15f);
     if(eh>.06f)put(h(sign*.43f-.035f,.19f,-.78f),'.',cream);
     ball(h(sign*.24f,-.23f,-.76f),{.34f,.24f,.47f},cream,'#',tilt);
     line3(h(sign*.12f,-.40f,-1.13f),h(sign*.39f,-.32f,-.98f),dark,'_');
   }
   ball(h(0,.33f,-.60f),{.14f,.36f,.17f},cream,'+');
   ball(h(0,-.04f,-.84f),{.24f,.26f,.36f},cream,'#');
   ball(h(0,-.20f,-1.20f),{.22f,.13f,.14f},dark,'@');
   ball(h(0,-.41f,-1.00f),{.32f,.14f,.27f},dark,'#');
   ball(h(0,-.46f,-1.16f),{.15f,.12f,.10f},pink,'U');
   for(int i=0;i<24;++i){float a=i*TAU/24,b=(i+1)*TAU/24;face({.61f*cosf(a),y-.68f,z+.57f*sinf(a)},{.61f*cosf(b),y-.68f,z+.57f*sinf(b)},{.65f*cosf(b),y-.92f,z+.61f*sinf(b)},{.65f*cosf(a),y-.92f,z+.61f*sinf(a)},collar,'=');}
   ball({0,y-1.00f,z-.76f},{.17f,.20f,.075f},gold,'o');
   // A loose leash clips beside the tag, hangs in a shallow arc, then
   // extends toward the viewer beyond the bottom edge of the screen.
   // Sample a cubic Bezier in world space, sharing the dog's depth buffer.
   V a={.20f,y-.93f,z-.66f};
   V b={.38f,y-2.42f,z-1.32f};
   V c={1.10f+.13f*sinf(t*1.4f),-3.35f,-4.10f};
   V d={1.30f,-3.15f,-7.40f};
   ball(a,{.095f,.12f,.095f},gold,'o');
   V prev=a;
   for(int i=1;i<=40;++i){float u=i/40.f,v=1.f-u;
     float A=v*v*v,B=3*v*v*u,C=3*v*u*u,D=u*u*u;
     V next={A*a.x+B*b.x+C*c.x+D*d.x,A*a.y+B*b.y+C*c.y+D*d.y,A*a.z+B*b.z+C*c.z+D*d.z};
     line3(prev,next,rgb(190,49,71),'/');
     // Narrow highlight gives the woven strap a visible edge.
     line3({prev.x+.065f,prev.y,prev.z-.025f},{next.x+.065f,next.y,next.z-.025f},rgb(245,105,119),'+');
     prev=next;
   }
 }
 void hand(){
   if(petAge>=2.05f)return;
   float approach=smooth(petAge/.30f),lift=smooth((petAge-1.65f)/.40f);
   float contact=approach*(1.f-lift), rub=sinf(petAge*TAU*2.5f)*pressure();
   float x=.14f+.18f*rub, y=2.17f+1.65f*(1.f-contact)-.22f*pressure(),z=-.72f-.28f*pressure();
   uint16_t skin=rgb(249,193,159),shadeSkin=rgb(222,147,119),nail=rgb(255,225,207);
   // Palm above crown; fingers extend toward the muzzle, thumb to the side.
   ball({x+.30f,y+.12f,z+.30f},{.52f,.20f,.46f},skin,'#',-.12f);
   ball({x+.77f,y+.25f,z+.62f},{.32f,.20f,.37f},skin,'+');
   for(int i=0;i<4;++i){float fx=x-.32f+i*.21f;float len=(i==0||i==3)?.36f:.48f;
     ball({fx,y+.02f,z-.30f},{.115f,.12f,len},skin,'#');
     ball({fx,y-.035f,z-.56f},{.105f,.10f,.15f},shadeSkin,'+');
     ball({fx,y+.055f,z-.62f},{.074f,.035f,.095f},nail,'.');
   }
   ball({x-.52f,y-.04f,z+.02f},{.29f,.13f,.15f},skin,'#',-.35f);
 }
 void heart(int x,int y,int size,float u,uint32_t seed,float q){
   static const char* shapes[3][5]={{"o o","ooo"," o ","",""},{"oo oo","ooooo"," ooo ","  o  ",""},{" oo oo ","ooooooo"," ooooo ","  ooo  ","   o   "}};
   int w=2*size+1,h=size+2;
   float f=fminf(1.f,fminf(u*12,(1-u)*5));
   uint16_t c=shade(rgb(255,85+int(unit(seed+8)*95),150+int(unit(seed+9)*65)),f);
   for(int j=0;j<h;++j)for(int k=0;k<w;++k)if(shapes[size-1][j][k]!=' ')write(x+k-w/2,y+j,q,'o',c);
 }
 void raster(){
   memset(live,0,sizeof live);memset(depth,0,sizeof depth);
   float t=age,angle=.25f+.15f*sinf(t*.62f);ca=cosf(angle);sa=sinf(angle);bob=0;
   for(int i=0;i<45;++i)write(hash(i+13)%NX,hash(i+231)%NY,10,i%11==0?'*':'.',rgb(49,45,66));
   for(int x=17;x<65;++x)for(int y=47;y<54;++y)if((x+y*3)%5==0)write(x,y,20,'.',rgb(63,53,78));
   dog(t);
   hand();
   // One ambient heart every 1.5 seconds; lasts 2.4 seconds, at most two alive.
   for(int i=0;i<2;++i){
     if(ambientSeed<=uint32_t(i))continue;
     uint32_t seed=(ambientSeed-uint32_t(i))*193u+17u;
     float u=(ambientAge+1.5f*i)/2.4f;
     if(u>=1.f)continue;
     float side=(ambientSeed-uint32_t(i))%2?1.f:-1.f;
     int x=int(40+side*(22+unit(seed)*8+3*u)+2*sinf(u*4));
     int y=int(40+unit(seed+1)*8-27*u);
     heart(x,y,1+int(unit(seed+7)*2.99f),u,seed,5000);
   }
   // One burst per pet; screen-space particles spread outward, rise and fade.
   if(petAge>=2.62f&&petAge<5.f)for(int i=0;i<9;++i){
     uint32_t seed=petSeed*101u+i*17u;
     float u=(petAge-2.62f-unit(seed+1)*.25f)/(1.25f+unit(seed+2)*.65f);
     if(u<0||u>=1)continue;
     float side=i%2?1.f:-1.f;
     int x=int(40+side*(5+unit(seed+3)*9+u*(9+unit(seed+4)*9))+2*sinf(u*5+i));
     int y=int(15+unit(seed+5)*9-u*(10+unit(seed+6)*13));
     int size=1+int(unit(seed+7)*2.99f); // 3x3, 5x4, 7x5 ASCII hearts
     heart(x,y,size,u,seed,6000);

   }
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
   for(int i=0;i<7;++i)for(int j=0;j<13;++j){float a=-TAU*.25f+TAU*.5f*i/6.f,b=TAU*j/12.f;sphere[i][j]={cosf(a)*cosf(b),sinf(a),cosf(a)*sinf(b)};}

   raster();return true;
 }
 void pet()override{if(petAge>=2.62f){petAge=0;++petSeed;}}
 void update(float dt)override{petAge=fminf(10.f,petAge+dt);wagPhase=wrap(wagPhase+dt*(6.2f+9.f*pressure()),TAU);ambientAge+=dt;while(ambientAge>=1.5f){ambientAge-=1.5f;++ambientSeed;}age=fmodf(age+dt,210.f);raster();}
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
Animation* makeGiftDog(){return new(std::nothrow) GiftDog;}
