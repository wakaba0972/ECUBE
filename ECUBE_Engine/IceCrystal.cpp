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

class IceCrystal final:public Animation{
 Cell live[NX*NY]{},view[NX*NY]{};
 uint16_t depth[NX*NY]{};
 uint8_t glyphMask[94][CW*CH]{};

 float age=0,ca=1,sa=0,bob=0;
 P projected(V p)const{
  float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z;
  float d=12.f+z, y=p.y+bob;
  return {40.f+145.f*x/d,31.f-120.f*(y+.15f*z)/d,32768.f/d};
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
 void crystal(V center,float radius,float turn,bool small){
  float co=cosf(turn),si=sinf(turn);
  auto transform=[&](float x,float y,float z){return V{center.x+radius*(x*co-z*si),center.y+radius*y,center.z+radius*(x*si+z*co)};};
  auto beam=[&](float x,float y,float X,float Y,float width){
    float dx=X-x,dy=Y-y,len=sqrtf(dx*dx+dy*dy);if(len<.001f)return;
    float u=-dy*width/len,v=dx*width/len;
    V a=transform(x+u,y+v,0),b=transform(X+u,Y+v,0),c=transform(X-u,Y-v,0),d=transform(x-u,y-v,0);
    V e=transform((x+X)*.5f,(y+Y)*.5f,-width*.9f),f=transform((x+X)*.5f,(y+Y)*.5f,width*.9f);
    face(a,b,e,e,rgb(85,190,255),'*');face(b,c,e,e,rgb(170,235,255),'#');face(c,d,e,e,rgb(45,125,235),'+');face(d,a,e,e,rgb(105,210,255),'*');
    face(a,b,f,f,rgb(65,150,240),'+');face(b,c,f,f,rgb(160,235,255),'*');face(c,d,f,f,rgb(55,135,230),'+');face(d,a,f,f,rgb(95,200,255),'*');
    line3(a,b,rgb(150,225,255),'.');line3(c,d,rgb(95,175,245),'.');
  };
  for(int k=0;k<6;++k){float angle=TAU*k/6.f+TAU/4,dx=cosf(angle),dy=sinf(angle);
    if(small){line3(center,transform(dx,dy,0),rgb(115,195,245),'+');continue;}
    beam(0,0,dx,dy,.055f);
    for(int j=0;j<2;++j){float t=.48f+j*.25f,len=.28f-j*.06f;for(int side=-1;side<=1;side+=2){float a=angle+side*.98f;beam(dx*t,dy*t,dx*t+cosf(a)*len,dy*t+sinf(a)*len,.034f);}}
    float a2=angle+TAU/6;beam(dx*.24f,dy*.24f,cosf(a2)*.24f,sinf(a2)*.24f,.045f);
  }
 }
 void raster(){
  memset(live,0,sizeof live);memset(depth,0,sizeof depth);ca=1;sa=0;
  for(int i=0;i<100;++i){float z=-2+unit(i*31+8)*12;float x=wrap(unit(i*71+3)*18+age*(.12f+.2f*unit(i)),18)-9;float y=5-wrap(unit(i*41+7)*10+age*(.35f+.7f*unit(i*17)),10);put({x,y,z},i%7==0?'*':'.',rgb(85+int(unit(i)*90),145+int(unit(i)*85),245));}
  for(int i=0;i<9;++i){float x=wrap(unit(i*29+17)*15+age*.23f,15)-7.5f;float y=5-wrap(unit(i*43+1)*10+age*(.35f+.12f*i),10);crystal({x,y,2+unit(i*11)*6},.22f+.30f*unit(i*13),age*.7f+i,true);}
  crystal({0,0,0},2.55f,age*.70f,false);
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
   raster();return true;
 }
 void update(float dt)override{age=fmodf(age+dt,8975.979f);raster();}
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
Animation* makeIceCrystal(){return new(std::nothrow) IceCrystal;}
