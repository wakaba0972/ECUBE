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

 V sphere[5][9];
 float age=0,ca=1,sa=0,bob=0;
 P projected(V p)const{
  float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z;
  float d=12.f+z, y=p.y+bob;
  return {40.f+105.f*x/d,32.f-87.f*(y+.15f*z)/d,32768.f/d};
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
 void lid(float t){
   float x=2.4f*t,y=-.45f+3.8f*t-2.5f*t*t,z=.65f*t;
   float angle=1.5f*t;float co=cosf(angle),si=sinf(angle);
   V p[8];for(int i=0;i<8;++i){float xx=(i&1)?1.85f:-1.85f,yy=(i&2)?.18f:-.18f;p[i]={x+xx*co-yy*si,y+xx*si+yy*co,z+((i&4)?1.5f:-1.5f)};}
   constexpr int f[6][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};
   for(auto& q:f)face(p[q[0]],p[q[1]],p[q[2]],p[q[3]],rgb(230,65,105),'#');
   auto point=[&](float xx,float yy,float zz){return V{x+xx*co-yy*si,y+xx*si+yy*co,z+zz};};
   for(int i=-2;i<=2;++i){float d=i*.11f;line3(point(d,.20f,-1.5f),point(d,.20f,1.5f),rgb(255,220,100),'=');line3(point(-1.85f,.20f,d),point(1.85f,.20f,d),rgb(255,220,100),'=');}
   for(int sign=-1;sign<=1;sign+=2){V prev=point(0,.21f,0);for(int j=1;j<=12;++j){float u=j*TAU/12;V next=point(sign*.53f*(1-cosf(u)),.22f+.30f*sinf(u),.22f*sinf(u));line3(prev,next,rgb(255,223,100),'o');prev=next;}}
 }
 void gift(float t){
   const uint16_t red=rgb(204,47,91),gold=rgb(255,213,85);
   for(int sign=-1;sign<=1;sign+=2){float z=sign*1.35f;face({-1.7f,-2.2f,z},{1.7f,-2.2f,z},{1.7f,-.65f,z},{-1.7f,-.65f,z},red,'#');
   float x=sign*1.7f;face({x,-2.2f,-1.35f},{x,-2.2f,1.35f},{x,-.65f,1.35f},{x,-.65f,-1.35f},red,'#');
   for(int i=-2;i<=2;++i){float d=i*.10f;line3({d,-2.2f,z},{d,-.65f,z},gold,'|');line3({x,-2.2f,d},{x,-.65f,d},gold,'|');}}
   face({-1.7f,-2.2f,-1.35f},{1.7f,-2.2f,-1.35f},{1.7f,-2.2f,1.35f},{-1.7f,-2.2f,1.35f},red);lid(t);
 }
 void dog(float rise,float t){
   float y=-1.35f+2.65f*rise+.07f*sinf(t*3),z=-.15f-.32f*rise;
   float sway=.14f*sinf(t*2.1f),tilt=.14f*sinf(t*1.8f);
   const uint16_t fur=rgb(246,192,132),cream=rgb(255,239,212),ear=rgb(153,87,48),pink=rgb(255,116,153),dark=rgb(42,25,28),collar=rgb(232,42,76),gold=rgb(255,219,80);
   ball({sway,y-1.16f,z+.2f},{.87f,1.03f,.70f},fur,'#');
   ball({sway,y-1.15f,z-.37f},{.57f,.66f,.23f},cream,'+');
   // Round puppy head and two long, floppy ears.
   ball({sway,y+.12f,z},{1.15f,.90f,.83f},fur,'#',tilt);
   for(int sign=-1;sign<=1;sign+=2){
     float flop=.13f*sinf(t*4.f+sign);
     ball({sway+sign*1.02f,y+.04f,z-.12f},{.35f,.79f,.38f},ear,'#',sign*(.31f+flop));
     ball({sway+sign*1.12f,y-.40f,z-.26f},{.28f,.40f,.30f},ear,'#',sign*.18f);
     float blink=fmodf(t+1.3f,3.7f);float eyeH=blink<.20f?.035f:.23f;
     ball({sway+sign*.44f,y+.30f,z-.76f},{.20f,eyeH,.13f},dark,'@');
     if(eyeH>.1f)put({sway+sign*.44f-.04f,y+.38f,z-.90f},'*',cream);
     ball({sway+sign*.24f,y-.19f,z-.80f},{.37f,.29f,.30f},cream,'+');
     float lift=sign>0?.42f*fmaxf(0.f,sinf(t*4)):0;
     ball({sway+sign*.65f,y-1.16f+lift,z-.78f},{.34f,.37f,.30f},cream,'#');
     for(int j=-1;j<=1;++j)ball({sway+sign*.65f+j*.13f,y-1.25f+lift,z-1.03f},{.07f,.08f,.05f},pink,'o');
   }
   // Short muzzle, large dark nose and a little tongue when panting.
   ball({sway,y-.07f,z-1.12f},{.24f,.15f,.13f},dark,'@');
   line3({sway,y-.17f,z-1.12f},{sway,y-.33f,z-1.11f},dark,'|');
   for(int sign=-1;sign<=1;sign+=2)line3({sway,y-.33f,z-1.10f},{sway+sign*.25f,y-.26f,z-1.06f},dark,'_');
   ball({sway,y-.39f-.05f*sinf(t*5),z-1.09f},{.16f,.19f,.10f},pink,'U');
   // A red collar wraps the neck; the gold round tag hangs at the front.
   for(int i=0;i<24;++i){float a=i*TAU/24,b=(i+1)*TAU/24;
     face({sway+.76f*cosf(a),y-.68f,z+.68f*sinf(a)},
          {sway+.76f*cosf(b),y-.68f,z+.68f*sinf(b)},
          {sway+.78f*cosf(b),y-.94f,z+.70f*sinf(b)},
          {sway+.78f*cosf(a),y-.94f,z+.70f*sinf(a)},collar,'=');}
   ball({sway,y-.96f,z-.81f},{.20f,.23f,.09f},gold,'o');
   // Short raised tail wags side to side behind the puppy.
   for(int i=1;i<=8;++i){float u=i/8.f;V next={sway+.55f+(.55f+.40f*sinf(t*8))*u,y-1.44f+1.04f*u,z+.48f+.70f*u};ball(next,{.19f-.07f*u,.20f-.06f*u,.19f-.07f*u},fur,'#');}

 }
 void raster(){
   memset(live,0,sizeof live);memset(depth,0,sizeof depth);
   float t=age;float rise=fminf(1.f,fmaxf(0.f,(t-3.0f)/.85f));rise=rise*rise*(3-2*rise);
   float open=fminf(1.f,fmaxf(0.f,(t-3.0f)/.72f));
   float angle=(.42f*(1-rise)+.10f*rise)*sinf(t*1.3f)+.24f*(1-rise);ca=cosf(angle);sa=sinf(angle);bob=t>1.4f&&t<3.f?.12f*sinf(t*27):0;
   for(int i=0;i<75;++i)write(hash(i+13)%NX,hash(i+231)%NY,10,i%9==0?'*':'.',rgb(75,95,125));
   for(int x=0;x<NX;++x)for(int y=49;y<NY;++y)if((x+y*3)%7==0)write(x,y,20,'.',rgb(64,55,85));
   gift(open);if(t>=3)dog(rise,t-3);
   if(t>3&&t<5){float u=(t-3)/2;for(int i=0;i<40;++i){float a=unit(i+42)*TAU;put({cosf(a)*u*4, .1f+u*(3+unit(i)*2)-4*u*u,sinf(a)*u*3},i%3?'*':'+',rgb(255,202,100));}}
   if(t>4.4f){for(int i=0;i<4;++i){float u=wrap((t-4.4f)*.45f+i*.25f,1.f);int x=12+(i%2)*55+int(3*sinf(u*5+i)),y=37-int(u*27);uint16_t c=rgb(255,100+int(85*(1-u)),160);write(x-1,y,6000,'o',c);write(x+1,y,6000,'o',c);write(x,y+1,6000,'v',c);} }
   // fade to black before restarting, avoiding a hard cut.
   float fade=fminf(1.f,fminf(t/.45f,(15-t)/.6f));if(fade<1)for(auto& c:live)c.color=shade(c.color,fmaxf(0.f,fade));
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

   raster();return true;
 }
 void update(float dt)override{age=fmodf(age+dt,15.f);raster();}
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
