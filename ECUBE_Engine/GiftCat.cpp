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

class GiftCat final:public Animation{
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
 void cat(float rise,float t){
   float y=-1.35f+2.65f*rise+.07f*sinf(t*3),z=-.15f-.32f*rise;
   float sway=.14f*sinf(t*2.1f),tilt=.14f*sinf(t*1.8f);
   const uint16_t fur=rgb(255,195,130),cream=rgb(255,237,208),pink=rgb(255,124,166),dark=rgb(46,25,40);
   ball({sway,y-1.07f,z+.2f},{.85f,1.05f,.69f},fur,'#');
   ball({sway,y-1.12f,z-.36f},{.54f,.65f,.19f},cream,'+');
   ball({sway,y,z},{1.12f,.94f,.83f},fur,'#',tilt);
   for(int sign=-1;sign<=1;sign+=2){float x=sway+sign*.70f;
     V a={x-sign*.39f,y+.48f,z-.25f},b={x+sign*.39f,y+.48f,z-.25f},c={x+sign*.15f,y+1.47f,z-.14f},d={x,y+.57f,z+.46f};
     tri(projected(a),projected(b),projected(c),'#',fur);tri(projected(a),projected(c),projected(d),'#',shade(fur,.7f));tri(projected(b),projected(c),projected(d),'#',shade(fur,.8f));
     tri(projected({x-sign*.20f,y+.67f,z-.28f}),projected({x+sign*.23f,y+.67f,z-.28f}),projected({x+sign*.12f,y+1.24f,z-.19f}),'+',pink);
     float blink=fmodf(t+1.3f,3.7f);float eyeH=(blink<.20f||fmodf(t,6.f)>5.4f)?.035f:.20f;
     ball({sway+sign*.43f,y+.12f,z-.75f},{.18f,eyeH,.10f},dark,'@');
     if(eyeH>.1f)put({sway+sign*.43f-.04f,y+.18f,z-.85f},'*',cream);
     ball({sway+sign*.24f,y-.31f,z-.73f},{.30f,.22f,.15f},cream,'+');
     ball({sway+sign*.71f,y-.28f,z-.59f},{.17f,.09f,.07f},pink,'.');
     for(int j=0;j<3;++j)line3({sway+sign*.42f,y-.23f-.12f*j,z-.85f},{sway+sign*(1.30f+.06f*j),y-.08f-.24f*j,z-.74f},cream,'-');
     float lift=sign>0?.38f*fmaxf(0.f,sinf(t*4)):0;
     ball({sway+sign*.65f,y-1.03f+lift,z-.72f},{.31f,.39f,.28f},fur,'#');
     for(int j=-1;j<=1;++j)ball({sway+sign*.65f+j*.13f,y-1.15f+lift,z-.96f},{.07f,.08f,.04f},pink,'o');
   }
   ball({sway,y-.17f,z-.85f},{.14f,.10f,.08f},pink,'@');
   line3({sway,y-.22f,z-.90f},{sway,y-.38f,z-.91f},dark,'|');
   for(int sign=-1;sign<=1;sign+=2)line3({sway,y-.38f,z-.91f},{sway+sign*.17f,y-.30f,z-.89f},dark,'_');
   for(int i=1;i<=9;++i){float u=i/9.f;V next={sway+.63f+1.05f*sinf(u*2.1f),y-1.5f+1.15f*u,z+.43f+.30f*sinf(u*3+t*3)};ball(next,{.16f,.19f,.16f},fur,'#');}
 }
 void raster(){
   memset(live,0,sizeof live);memset(depth,0,sizeof depth);
   float t=age;float rise=fminf(1.f,fmaxf(0.f,(t-3.0f)/.85f));rise=rise*rise*(3-2*rise);
   float open=fminf(1.f,fmaxf(0.f,(t-3.0f)/.72f));
   float angle=(.42f*(1-rise)+.10f*rise)*sinf(t*1.3f)+.24f*(1-rise);ca=cosf(angle);sa=sinf(angle);bob=t>1.4f&&t<3.f?.12f*sinf(t*27):0;
   for(int i=0;i<75;++i)write(hash(i+13)%NX,hash(i+231)%NY,10,i%9==0?'*':'.',rgb(75,95,125));
   for(int x=0;x<NX;++x)for(int y=49;y<NY;++y)if((x+y*3)%7==0)write(x,y,20,'.',rgb(64,55,85));
   gift(open);if(t>=3)cat(rise,t-3);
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
Animation* makeGiftCat(){return new(std::nothrow) GiftCat;}
