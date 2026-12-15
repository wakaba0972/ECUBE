#include "Animation.h"
#include "SmoothGlyph.h"
#include <math.h>
#include <string.h>
#include <new>
namespace {
constexpr int W=80,H=60,CW=3,CH=4,RINGS=24,N=96;
constexpr float TAU=6.28318530718f, R=2.65f, CAM=12.f, F=405.f;
static_assert(W*CW==LCD_W && H*CH==LCD_H,"Snow globe grid must fit LCD");
struct V {float x,y,z;}; struct P {float x,y,q;};
struct Cell {uint16_t color; uint8_t ch;};
struct Snow {float x,y,z,speed,phase;};
float clamp01(float x){return fmaxf(0.f,fminf(1.f,x));}
float ease(float x){x=clamp01(x);return x*x*(3-2*x);}
float square(float x){return x*x;}
float rnd(){return random(0,10001)*.0001f;}
class SnowGlobe final:public Animation {
 Cell live[W*H]{},view[W*H]{}; uint16_t depth[W*H];
 uint8_t glyphMask[94][CW*CH]{};
 Snow snow[N]; float co[RINGS],si[RINGS];
 float age=0,orbit=.65f,ca=1,sa=0; static constexpr float ce=.989f,se=.148f;
 P project(V v)const {float x=ca*v.x-sa*v.z,z=sa*v.x+ca*v.z,y=v.y-.15f;float q=1.f/(CAM+ce*z-se*y);return {(120+F*x*q)/CW,(104-F*(ce*y+se*z)*q)/CH,q*32768};}
 void write(int x,int y,float q,char c,uint16_t col){if(x<0||x>=W||y<0||y>=H)return;int i=y*W+x;uint16_t d=uint16_t(q);if(d>depth[i]){depth[i]=d;live[i]={col,uint8_t(c)};}}
 void point(V v,char c,uint16_t col,float bias=0){P p=project(v);if(p.x>=0&&p.x<W&&p.y>=0&&p.y<H)write(int(p.x),int(p.y),p.q+bias,c,col);}
 void tri(P a,P b,P c,char glyph,uint16_t color){
   float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
   if(fabsf(area)<.0001f)return;
   if(area<0){P t=b;b=c;c=t;area=-area;}
   int x0=int(ceilf(fminf(a.x,fminf(b.x,c.x))-.5f));if(x0<0)x0=0;
   int x1=int(floorf(fmaxf(a.x,fmaxf(b.x,c.x))-.5f));if(x1>=W)x1=W-1;
   int y0=int(ceilf(fminf(a.y,fminf(b.y,c.y))-.5f));if(y0<0)y0=0;
   int y1=int(floorf(fmaxf(a.y,fmaxf(b.y,c.y))-.5f));if(y1>=H)y1=H-1;
   if(x0>x1||y0>y1)return;
   float dx0=b.y-c.y,dy0=c.x-b.x,dx1=c.y-a.y,dy1=a.x-c.x,dx2=a.y-b.y,dy2=b.x-a.x;
   float px=x0+.5f,py=y0+.5f;
   float w0=dx0*(px-b.x)+dy0*(py-b.y),w1=dx1*(px-c.x)+dy1*(py-c.y),w2=dx2*(px-a.x)+dy2*(py-a.y);
   float inv=1.f/area, dq=(dx0*a.q+dx1*b.q+dx2*c.q)*inv;
   for(int y=y0;y<=y1;++y){float u=w0,v=w1,w=w2,q=(u*a.q+v*b.q+w*c.q)*inv;
     for(int x=x0;x<=x1;++x,u+=dx0,v+=dx1,w+=dx2,q+=dq){
       if(u<-.0001f||v<-.0001f||w<-.0001f)continue;
       int i=y*W+x;uint16_t d=uint16_t(q);if(d<=depth[i])continue;
       depth[i]=d;
       live[i]={color,uint8_t(glyph)};
     }w0+=dy0;w1+=dy1;w2+=dy2;
   }
 }
 void quad(P a,P b,P c,P d,char glyph,uint16_t color){tri(a,b,c,glyph,color);tri(a,c,d,glyph,color);}
 uint16_t shade(int r,int g,int b,float k){return rgb(int(r*k),int(g*k),int(b*k));}
 void face(V a,V b,V c,V d,char ch,uint16_t col){quad(project(a),project(b),project(c),project(d),ch,col);}
 void box(float x,float y,float z,float w,float h,float d,int r,int g,int b,char ch='#'){
   if(h<=.001f)return;float l=x-w/2,u=x+w/2,n=z-d/2,f=z+d/2,t=y+h;
   V a{l,y,n},bb{u,y,n},c{u,y,f},dd{l,y,f},e{l,t,n},ff{u,t,n},gg{u,t,f},hh{l,t,f};
   face(a,bb,ff,e,ch,shade(r,g,b,.95f));face(bb,c,gg,ff,ch,shade(r,g,b,.48f));face(c,dd,hh,gg,ch,shade(r,g,b,.65f));face(dd,a,e,hh,ch,shade(r,g,b,.75f));face(e,ff,gg,hh,'=',shade(r,g,b,1));
 }
 void frustum(float x,float y,float z,float r0,float r1,float h,int r,int g,int b,char ch,bool cap=true){
   if(h<=.001f)return;P lo[RINGS],hi[RINGS];P center=project({x,y+h,z});
   for(int j=0;j<RINGS;++j){lo[j]=project({x+r0*co[j],y,z+r0*si[j]});hi[j]=project({x+r1*co[j],y+h,z+r1*si[j]});}
   for(int j=0;j<RINGS;++j){int k=(j+1)%RINGS;float light=.32f+.68f*clamp01(.55f-.55f*co[j]-.35f*si[j]);quad(lo[j],lo[k],hi[k],hi[j],ch,shade(r,g,b,light));if(cap)tri(center,hi[j],hi[k],'=',shade(r,g,b,.96f));}
 }
 void ball(float x,float y,float z,float radius,int r,int g,int b){
   P prev[RINGS],cur[RINGS];for(int k=0;k<=8;++k){float a=-TAU/4+TAU*.5f*k/8;float rr=radius*cosf(a),yy=y+radius*sinf(a);for(int j=0;j<RINGS;++j)cur[j]=project({x+rr*co[j],yy,z+rr*si[j]});if(k)for(int j=0;j<RINGS;++j){int n=(j+1)%RINGS;float light=.4f+.6f*clamp01(.6f-.55f*co[j]-.25f*si[j]+.3f*sinf(a));quad(prev[j],prev[n],cur[n],cur[j],light>.75f?'#':'+',shade(r,g,b,light));}memcpy(prev,cur,sizeof cur);}
 }
 void tree(float x,float z,float size,float grow,bool decorated){float y=-1.70f; if(grow<=0)return;float s=size*grow;
   frustum(x,y,z,.09f*s,.08f*s,.34f*s,145,85,32,'|');
   for(int k=0;k<3;++k){float base=y+(.20f+k*.43f)*s,rad=(.65f-k*.14f)*s;frustum(x,base,z,rad,.025f*s,.85f*s,18,220,83,k%2?'x':'#',false);frustum(x,base+.02f*s,z,rad*1.01f,rad*.83f,.09f*s,160,224,245,'*',false);}
   if(decorated){for(int j=0;j<36;++j){int tier=j/12,k=(j*7)%RINGS;float u=.18f+.55f*(j%12)/11.f;float rad=(.65f-tier*.14f)*(1-u)*s+.025f;point({x+rad*co[k],y+(.20f+tier*.43f+.85f*u)*s,z+rad*si[k]},j%3?'o':'*',j%3==0?rgb(255,215,25):j%3==1?rgb(255,45,70):rgb(75,170,255),5);}
   point({x,y+1.98f*s,z},'*',rgb(255,235,80),10);}
 }
 void cabin(float s){if(s<=0)return;float x=-.55f,z=.0f,y=-1.70f,w=1.55f*s,d=1.12f*s,h=.92f*s;float l=x-w/2,r=x+w/2,n=z-d/2,f=z+d/2,t=y+h,top=t+.66f*s;
   box(x,y,z,w,h,d,174,82,42,'=');float e=.10f*s;
   V a{l-e,t,n-e},b{r+e,t,n-e},c{r+e,t,f+e},dd{l-e,t,f+e},u{x,top,n-e},v{x,top,f+e};
   face(a,u,v,dd,'#',rgb(220,245,255));face(u,b,c,v,'#',rgb(130,184,220));tri(project(a),project(b),project(u),'=',rgb(135,60,32));tri(project(dd),project(c),project(v),'=',rgb(105,48,27));
   box(x+.37f*s,t+.15f*s,z+.22f*s,.23f*s,.64f*s,.24f*s,170,66,48,'#');
   uint16_t amber=rgb(255,int(190+25*sinf(age*2.f)),40);
   for(int side=-1;side<=1;side+=2){float zz=z+side*(d/2+.012f);for(int k=-1;k<=1;k+=2){float xx=x+k*.42f*s,ww=.14f*s,yy=y+.47f*s;face({xx-ww,yy-.15f*s,zz},{xx+ww,yy-.15f*s,zz},{xx+ww,yy+.15f*s,zz},{xx-ww,yy+.15f*s,zz},'+',amber);}face({x-.13f*s,y,zz},{x+.13f*s,y,zz},{x+.13f*s,y+.42f*s,zz},{x-.13f*s,y+.42f*s,zz},'|',rgb(57,23,16));}
   for(int side=-1;side<=1;side+=2){float xx=x+side*(w/2+.012f);face({xx,y+.35f*s,z-.18f*s},{xx,y+.35f*s,z+.18f*s},{xx,y+.65f*s,z+.18f*s},{xx,y+.65f*s,z-.18f*s},'+',amber);}
   if(s>.95f)for(int k=0;k<5;++k){float u=fmodf(age*.30f+k*.2f,1.f);point({x+.37f*s+.17f*u*sinf(age+u*3),t+.79f*s+.65f*u,z+.22f*s},'~',shade(165,180,205,1-u*.8f));}
 }
 void reset(Snow& f,bool initial){float a=TAU*rnd(),r=2.45f*sqrtf(rnd());f.x=r*cosf(a);f.z=r*sinf(a);float cap=sqrtf(fmaxf(0.f,square(2.48f)-r*r));f.y=initial?(-cap+2*cap*rnd()):cap;f.speed=.32f+.42f*rnd();f.phase=TAU*rnd();}
 void compose(){memset(live,0,sizeof live);memset(depth,0,sizeof depth);ca=cosf(orbit);sa=sinf(orbit);
   float base=ease(age/1.7f),glass=ease((age-1.f)/2.f),land=ease((age-2.f)/1.8f);
   // A real cylindrical pedestal and snow-covered island.
   frustum(0,-2.70f,0,2.45f*base,2.34f*base,.13f*base,255,188,45,'=');
   frustum(0,-2.57f,0,2.34f*base,2.08f*base,.60f*base,179,25,53,'#');
   frustum(0,-1.97f,0,2.10f*base,2.06f*base,.12f*base,255,189,48,'=');
   frustum(0,-1.85f,0,2.0f*land,2.0f*land,.15f*land,225,245,255,'.');
   cabin(ease((age-3.5f)/3.f));tree(1.10f,-.45f,.94f,ease((age-4.5f)/3.3f),true);tree(-1.30f,.92f,.59f,ease((age-5.f)/2.8f),false);tree(.35f,1.40f,.62f,ease((age-5.5f)/2.8f),false);
   float s=ease((age-7.f)/2.f);if(s>0){float x=.72f,z=-1.30f,y=-1.70f;ball(x,y+.27f*s,z,.27f*s,245,250,255);ball(x,y+.65f*s,z,.21f*s,245,250,255);frustum(x,y+.80f*s,z,.26f*s,.26f*s,.055f*s,65,80,115,'=');frustum(x,y+.855f*s,z,.16f*s,.15f*s,.18f*s,45,55,85,'#');frustum(x,y+.43f*s,z,.24f*s,.22f*s,.10f*s,255,32,50,'=');point({x,y+.64f*s,z-.23f*s},'>',rgb(255,120,25),7);for(int k=-1;k<=1;k+=2)point({x+k*.075f*s,y+.71f*s,z-.195f*s},'.',rgb(12,22,35),8);}
   s=ease((age-8.f)/2.f);if(s>0){box(1.20f,-1.70f,.65f,.39f*s,.32f*s,.40f*s,240,35,65);box(.72f,-1.70f,.86f,.32f*s,.28f*s,.32f*s,20,190,120);box(1.20f,-1.70f+.32f*s,.65f,.09f*s,.025f,.42f*s,255,220,60,'+');box(.72f,-1.70f+.28f*s,.86f,.08f*s,.025f,.34f*s,255,220,60,'+');}
   float snowfall=ease((age-2.5f)/5.f);for(int i=0;i<int(N*snowfall);++i){const auto& f=snow[i];float x=f.x+.07f*sinf(age*1.7f+f.phase);if(square(x)+square(f.y)+square(f.z)>square(2.48f)||f.y< -1.68f)continue;point({x,f.y,f.z},i%7==0?'*':i%3==0?'+':'.',rgb(202,229,255));}
   // Transparent glass: view-facing silhouette and sparse highlights, not an opaque mesh.
   if(glass>0){P p=project({0,0,0});float rad=F*R/sqrtf(CAM*CAM-R*R);for(int j=0;j<240;++j){float a=TAU*j/240.f;if(j>int(240*glass))break;float xx=cosf(a),yy=sinf(a);if(yy>.75f)continue;int x=int(p.x+rad*xx/CW),y=int(p.y+rad*yy/CH);float k=xx<-.3f&&yy<0?1.f:.44f;write(x,y,6000, fabsf(xx)<.35f?'_':fabsf(yy)<.35f?'|':xx*yy>0?'/':'\\',shade(170,224,255,k));}
   for(int j=0;j<11;++j){float a=3.60f+j*.075f;write(int(p.x+rad*.83f*cosf(a)/CW),int(p.y+rad*.83f*sinf(a)/CH),6100,j%3?'\'':'+',shade(175,232,255,glass));}}
   if(base>.95f){const char* label="MERRY CHRISTMAS";for(int i=0;label[i];++i)write((W-15)/2+i,49,6500,label[i],rgb(255,221,120));}
 }
 public:
 bool begin()override{age=0;orbit=.65f;
   // Area-average the native 5x7 glyph into a mirrored 3x4 cell.
   // Integer overlap weights conserve thin strokes even at tiny sizes.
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
   for(int j=0;j<RINGS;++j){co[j]=cosf(TAU*j/RINGS);si[j]=sinf(TAU*j/RINGS);}for(auto& f:snow)reset(f,true);compose();snapshot();return true;}
 void update(float dt)override{dt=fmaxf(0.f,fminf(.1f,dt));age+=dt;orbit=fmodf(orbit+dt*.22f,TAU);for(auto& f:snow){f.y-=f.speed*dt;if(f.y< -1.70f||square(f.x)+square(f.y)+square(f.z)>square(2.49f))reset(f,false);}compose();}
 void snapshot()override{memcpy(view,live,sizeof view);}
 void renderStrip(uint16_t* out,int y)override{
   memset(out,0,LCD_W*STRIP*sizeof(uint16_t));
   for(int row=y/CH;row<H&&row*CH<y+STRIP;++row){
     for(int col=0;col<W;++col){
       const Cell& c=view[row*W+col];if(c.ch<33||c.ch>126)continue;
       const uint8_t* mask=glyphMask[c.ch-33];
       int px=LCD_W-(col+1)*CW;
       for(int dy=0;dy<CH;++dy){int py=row*CH+dy-y;if(py<0||py>=STRIP)continue;
         for(int dx=0;dx<CW;++dx){int a=mask[dy*CW+dx];if(a)out[py*LCD_W+px+dx]=smoothglyph::blend(0,c.color,a);}
       }
     }
   }
 }
};
}
Animation* makeSnowGlobe(){return new(std::nothrow) SnowGlobe;}
