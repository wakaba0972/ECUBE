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
 float age=0,ca=1,sa=0,bob=0;
 P projected(V p)const{
  float x=ca*p.x-sa*p.z,z=sa*p.x+ca*p.z;
  float d=12.f+z, y=p.y+bob;
  return {40.f+91.f*x/d,30.f-76.f*(y+.15f*z)/d,32768.f/d};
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
 void box(V c,V r,uint16_t col){V p[8];for(int i=0;i<8;++i)p[i]={c.x+((i&1)?r.x:-r.x),c.y+((i&2)?r.y:-r.y),c.z+((i&4)?r.z:-r.z)};constexpr int f[6][4]={{0,1,3,2},{4,6,7,5},{0,4,5,1},{2,3,7,6},{0,2,6,4},{1,5,7,3}};for(auto& a:f)face(p[a[0]],p[a[1]],p[a[2]],p[a[3]],col,'x');}
 void lid(float t){
   float x=4.5f*t,y=-.45f+5.2f*t-7.0f*t*t,z=1.1f*t;
   float angle=1.15f*t;float co=cosf(angle),si=sinf(angle);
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
   // Three phases: vertical clearance, hop forward above rim, land in front.
   float u=fminf(1.f,fmaxf(0.f,(t-.95f)/.65f));u=u*u*(3-2*u);
   float land=fminf(1.f,fmaxf(0.f,(t-1.60f)/.65f));land=land*land*(3-2*land);
   float y=-1.65f+3.85f*rise-2.10f*land+.04f*land*sinf(t*3),z=.15f-3.65f*u;
   float sway=.07f*land*sinf(t*2.1f),tilt=.10f*land*sinf(t*1.8f);
   const uint16_t fur=rgb(78,85,101),cream=rgb(250,249,240),ear=rgb(58,64,78),pink=rgb(255,125,158),dark=rgb(8,12,18),collar=rgb(240,45,75),gold=rgb(255,219,80);
   // Seated collie: separate haunches, shoulders, chest ruff and long front legs.
   ball({sway,y-1.12f,z+.35f},{.81f,.91f,.81f},fur,'#');
   for(int sign=-1;sign<=1;sign+=2){
     ball({sway+sign*.65f,y-1.52f,z+.42f},{.40f,.55f,.57f},fur,'#');
     ball({sway+sign*.66f,y-1.91f,z+.02f},{.34f,.20f,.42f},cream,'+');
     ball({sway+sign*.42f,y-.97f,z-.20f},{.32f,.56f,.35f},fur,'#');
     float lift=sign>0?.42f*land*fmaxf(0.f,sinf(t*3.3f)):0;
     ball({sway+sign*.43f,y-1.50f+lift,z-.47f},{.24f,.58f,.24f},cream,'+');
     ball({sway+sign*.43f,y-1.96f+lift,z-.66f},{.32f,.20f,.36f},cream,'#');
     for(int j=-1;j<=1;++j)line3({sway+sign*.43f+j*.12f,y-1.96f+lift,z-.99f},{sway+sign*.43f+j*.12f,y-2.05f+lift,z-.94f},fur,'.');
   }
   ball({sway,y-1.03f,z-.40f},{.57f,.69f,.36f},cream,'+');
   for(int j=-2;j<=2;++j){float x=j*.18f;ball({sway+x,y-.98f-.09f*(2-abs(j)),z-.64f},{.15f,.36f,.15f},cream,'/');}
   // Black-and-white head, tapered semi-pricked ears and central white blaze.
   ball({sway,y+.12f,z},{1.08f,.82f,.77f},fur,'#',tilt);
   for(int sign=-1;sign<=1;sign+=2){
     float x=sway+sign*.79f;
     ball({x,y+.70f,z+.04f},{.30f,.50f,.27f},ear,'#',-sign*.32f);
     ball({x+sign*.16f,y+.94f,z-.06f},{.20f,.24f,.23f},ear,'#',sign*.54f);
     ball({x,y+.72f,z-.22f},{.13f,.25f,.065f},rgb(155,104,120),'+',-sign*.32f);
     float blink=fmodf(t+1.3f,3.7f),eyeH=blink<.17f?.035f:.19f;
     ball({sway+sign*.47f,y+.29f,z-.66f},{.23f,eyeH,.15f},dark,'@');
     if(eyeH>.1f)put({sway+sign*.47f-.04f,y+.35f,z-.82f},'*',cream);
     ball({sway+sign*.27f,y-.18f,z-.70f},{.43f,.30f,.40f},cream,'+');
   }
   ball({sway,y+.44f,z-.61f},{.19f,.43f,.17f},cream,'+');
   ball({sway,y+.02f,z-.77f},{.30f,.28f,.22f},cream,'+');
   ball({sway,y-.06f,z-1.12f},{.24f,.15f,.13f},dark,'@');
   line3({sway,y-.17f,z-1.12f},{sway,y-.30f,z-1.13f},dark,'|');
   for(int sign=-1;sign<=1;sign+=2)line3({sway,y-.30f,z-1.13f},{sway+sign*.30f,y-.24f,z-1.08f},dark,'_');
   ball({sway,y-.36f-.04f*sinf(t*5),z-1.13f},{.15f,.18f,.10f},pink,'U');
   for(int i=0;i<24;++i){float a=i*TAU/24,b=(i+1)*TAU/24;
     face({sway+.73f*cosf(a),y-.56f,z+.66f*sinf(a)}, {sway+.73f*cosf(b),y-.56f,z+.66f*sinf(b)}, {sway+.77f*cosf(b),y-.81f,z+.75f*sinf(b)}, {sway+.77f*cosf(a),y-.81f,z+.75f*sinf(a)},collar,'=');}
   ball({sway,y-.86f,z-.87f},{.19f,.22f,.09f},gold,'o');
   // Long feathered tail; unmistakable white collie tip.
   for(int i=0;i<=9;++i){float v=i/9.f;V next={sway+.52f+(1.12f+.38f*sinf(t*7))*v,y-1.45f+.83f*v,z+.78f+.48f*sinf(v*2)};ball(next,{.24f-.09f*v,.24f-.09f*v,.23f-.08f*v},v>.68f?cream:fur,'#');}

 }
 void raster(){
   memset(live,0,sizeof live);memset(depth,0,sizeof depth);
   float t=age;float rise=fminf(1.f,fmaxf(0.f,(t-3.60f)/.35f));rise=rise*rise*(3-2*rise);
   float open=fminf(1.f,fmaxf(0.f,(t-3.0f)/.60f));
   float angle=(.42f*(1-rise)+.10f*rise)*sinf(t*1.3f)+.24f*(1-rise);ca=cosf(angle);sa=sinf(angle);bob=t>1.4f&&t<3.f?.12f*sinf(t*27):0;
   for(int i=0;i<75;++i)write(hash(i+13)%NX,hash(i+231)%NY,10,i%9==0?'*':'.',rgb(75,95,125));
   for(int x=0;x<NX;++x)for(int y=49;y<NY;++y)if((x+y*3)%7==0)write(x,y,20,'.',rgb(64,55,85));
   gift(open);if(t>=3.60f)dog(rise,t-3);
   if(t>3&&t<5){float u=(t-3)/2;for(int i=0;i<40;++i){float a=unit(i+42)*TAU;put({cosf(a)*u*4, .1f+u*(3+unit(i)*2)-4*u*u,sinf(a)*u*3},i%3?'*':'+',rgb(255,202,100));}}
   if(t>5.3f){for(int i=0;i<4;++i){float u=wrap((t-5.3f)*.45f+i*.25f,1.f);int x=12+(i%2)*55+int(3*sinf(u*5+i)),y=37-int(u*27);uint16_t c=rgb(255,100+int(85*(1-u)),160);write(x-1,y,6000,'o',c);write(x+1,y,6000,'o',c);write(x,y+1,6000,'v',c);} }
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
   for(int i=0;i<7;++i)for(int j=0;j<13;++j){float a=-TAU*.25f+TAU*.5f*i/6.f,b=TAU*j/12.f;sphere[i][j]={cosf(a)*cosf(b),sinf(a),cosf(a)*sinf(b)};}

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
