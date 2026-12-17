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

class Snowman final:public Animation{
 Cell live[NX*NY]{},view[NX*NY]{};
 uint16_t depth[NX*NY]{};
 uint8_t glyphMask[94][CW*CH]{};

 V sphere[7][13];
 float age=0,ca=1,sa=0,bob=0,phase=0,windX=0,windY=0; float dirX=1,dirZ=0; bool falling=false;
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
 void ball(V c,V r,uint16_t col,char ch='#',float tilt=0){
   P mesh[7][13];float co=cosf(tilt),si=sinf(tilt);
   for(int i=0;i<7;++i)for(int j=0;j<13;++j){V u=sphere[i][j];float x=u.x*r.x,y=u.y*r.y;mesh[i][j]=projected({c.x+x*co-y*si,c.y+x*si+y*co,c.z+u.z*r.z});}
   for(int i=0;i<6;++i)for(int j=0;j<12;++j){V n=sphere[i][j],m=sphere[i+1][j+1];float l=.27f+.73f*fmaxf(0.f,(-.35f*(n.x+m.x)+.72f*(n.y+m.y)-.60f*(n.z+m.z))*.5f);quad(mesh[i][j],mesh[i][j+1],mesh[i+1][j+1],mesh[i+1][j],l<.42f?':':l<.65f?'+':l<.82f?'*':ch,shade(col,l));}
 }

 V headPoint(V c,V v,float angle,float scale){
  float co=cosf(angle),si=sinf(angle);v={v.x*scale,v.y*scale,v.z*scale};
  // Rodrigues rotation about the horizontal axis perpendicular to travel.
  float ax=dirZ,az=-dirX,dot=ax*v.x+az*v.z;
  return {c.x+v.x*co-az*v.y*si+ax*dot*(1-co),
          c.y+v.y*co+(az*v.x-ax*v.z)*si,
          c.z+v.z*co+ax*v.y*si+az*dot*(1-co)};
 }
 void head(V c,float size,float angle){
  size*=.76f; // head radius .60, middle .90, bottom 1.38
  auto h=[&](float x,float y,float z){return headPoint(c,{x,y,z},angle,size);};
  auto b=[&](float x,float y,float z,float r,uint16_t col,char ch){ball(h(x,y,z),{r*size,r*size,r*size},col,ch);};
  b(0,0,0,.79f,rgb(235,248,255),'#');
  for(int sign=-1;sign<=1;sign+=2)b(sign*.27f,.18f,-.70f,.10f,rgb(25,37,49),'@');
  for(int j=-2;j<=2;++j)b(j*.15f,-.26f+.025f*j*j,-.70f,.067f,rgb(36,47,58),'o');
  for(int j=0;j<5;++j)b(0,-.04f,-.76f-j*.105f,.13f-j*.023f,rgb(255,135,42),'+');
  // Closed hat mesh; all vertices rotate with the rolling head.
  auto ring=[&](float r,float y,float a){return h(r*cosf(a),y,r*sinf(a));};
  for(int j=0;j<16;++j){float a=TAU*j/16,b=TAU*(j+1)/16;
   face(ring(.84f,.61f,a),ring(.84f,.61f,b),ring(.54f,.61f,b),ring(.54f,.61f,a),rgb(55,70,94),'=');
   for(int k=0;k<2;++k){float lo=k==0?.61f:.77f,hi=k==0?.77f:1.18f;face(ring(.54f,lo,a),ring(.54f,lo,b),ring(.54f,hi,b),ring(.54f,hi,a),k==0?rgb(210,47,65):rgb(39,52,72),'#');}
   face(h(0,1.18f,0),ring(.54f,1.18f,a),ring(.54f,1.18f,b),h(0,1.18f,0),rgb(65,82,104),'#');
  }
 }
 float stormStrength()const{return falling&&phase>=4.2f?fmaxf(0.f,fminf(1.f,fminf((phase-4.2f)/.65f,(8.4f-phase)/.85f))):0.f;}
 void raster(){
  memset(live,0,sizeof live);memset(depth,0,sizeof depth);float yaw=.30f+.20f*sinf(age*.55f);ca=cosf(yaw);sa=sinf(yaw);
  const uint16_t snow=rgb(220,240,255),twig=rgb(160,99,52),red=rgb(228,53,76),coal=rgb(37,46,61);
  // Perspective snowfield with a dotted horizon and distant drifts.
  for(int x=0;x<NX;++x){int horizon=35+int(2*sinf(x*.10f)+1.5f*cosf(x*.22f));for(int y=horizon;y<NY;++y){unsigned h=hash(x+y*NX);if(y==horizon||h%5<2)write(x,y,12,y==horizon?'_':h%3==0?':':'.',rgb(82+(y-horizon)*3,120+(y-horizon)*3,157+(y-horizon)*3));}}
  for(int i=0;i<65;++i){float x=-8.f+16.f*unit(i*19+11),z=-2.f+12.f*unit(i*23+5);put({x,-2.76f,z},'.',rgb(155,194,224));}
  for(int i=0;i<12;++i){float x=(i%2?1.f:-1.f)*(2.0f+unit(i*9+1)*4.f),z=-1.5f+unit(i*17+2)*9.f;ball({x,-2.77f,z},{.45f+unit(i*8)*.9f,.18f+unit(i*4)*.33f,.55f+unit(i*13)*.8f},rgb(170,210,240),'+');}
  ball({0,-1.35f,0},{1.38f,1.38f,1.38f},snow,'#');
  ball({0,.73f,0},{.90f,.90f,.90f},snow,'+');
  for(int j=0;j<3;++j){float dy=.38f-.38f*j;ball({0,.73f+dy,-sqrtf(.90f*.90f-dy*dy)},{.105f,.105f,.105f},coal,'@');}
  for(int j=0;j<24;++j){float a=TAU*j/24,b=TAU*(j+1)/24;face({.65f*cosf(a),1.34f,.65f*sinf(a)},{.65f*cosf(b),1.34f,.65f*sinf(b)},{.51f*cosf(b),1.60f,.51f*sinf(b)},{.51f*cosf(a),1.60f,.51f*sinf(a)},red,'=');}
  for(int j=0;j<6;++j)ball({.40f+.025f*j,1.39f-.14f*j,-.73f},{.17f,.18f,.10f},red,'+');
  for(int sign=-1;sign<=1;sign+=2){V a={sign*.75f,.73f,0},b={sign*1.48f,.67f,.08f},c={sign*2.12f,1.05f,.12f};line3(a,b,twig,'/');line3(b,c,twig,'/');line3(b,{sign*1.58f,1.19f,.05f},twig,'|');line3(c,{sign*2.27f,1.38f,.08f},twig,'/');}
  if(!falling)head({0,2.18f,0},1,0);
  else if(phase<2.2f){
    float t=phase,travel=fminf(7.2f,2.f*t+1.1f*t*t);
    // Follow the middle sphere's shoulder until losing contact, then fall.
    float y=fmaxf(-2.17f,2.18f-2.9f*t*t);
    if(travel<1.50f)y=fmaxf(y,.73f+sqrtf(fmaxf(0.f,1.50f*1.50f-travel*travel)));
    float bounce=t>1.23f?.18f*fabsf(sinf((t-1.23f)*10))*fmaxf(0.f,2.2f-t):0;
    head({dirX*travel,y+bounce,dirZ*travel},1,travel/.60f);
  }else if(phase>=4.2f){float u=fmaxf(0.f,fminf(1.f,(phase-4.85f)/2.7f));float s=u*u*(3-2*u);if(s>.03f)head({0,1.58f+.60f*s,0},s,0);}
  float storm=stormStrength();
  int count=190+int(storm*240);for(int i=0;i<count;++i){float z=-3.f+unit(i*31+17)*13.f;float x=wrap(unit(i*71+9)*18.f+age*.34f*(1+unit(i))+windX,18.f)-9.f;float y=5.f-wrap(unit(i*41+4)*9.f+age*(.85f+unit(i*17)*1.1f)+windY,9.f);put({x,y,z},(storm>.55f&&i%3==0)?'-':(i%5==0?'*':'.'),rgb(155+int(storm*75),190+int(storm*45),235));}
  // Screen-space blowing snow / diffuse white veil, independent of geometry depth.
  // No second framebuffer; gentle haze peaks while the new head grows.
  if(storm>0){for(int y=0;y<NY;++y)for(int x=0;x<NX;++x){int i=y*NX+x;float noise=unit(hash(uint32_t(age*18.f)+uint32_t(i)*37u));if(!live[i].glyph&&noise>storm*.075f)continue;float a=storm*(.08f+.16f*noise);uint16_t base=live[i].color;live[i].color=rgb(int((base>>11)*255.f/31*(1-a)+235*a),int(((base>>5)&63)*255.f/63*(1-a)+246*a),int((base&31)*255.f/31*(1-a)+255*a));if(noise<storm*.035f||!live[i].glyph)live[i].glyph=noise<.18f?'#':noise<.48f?'*':noise<.75f?'+':'.';}}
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
 void tilt(float angle)override{if(!falling){
   // Inverse camera yaw maps the tilt's screen-plane azimuth into world space.
   float x=cosf(angle),z=sinf(angle);dirX=ca*x+sa*z;dirZ=-sa*x+ca*z;
   phase=0;falling=true;
 }}
 void update(float dt)override{age=fmodf(age+dt,210.f);if(falling){phase+=dt;if(phase>=8.4f){falling=false;phase=0;}}float wind=stormStrength();windX=wrap(windX+dt*wind*3.f,18.f);windY=wrap(windY+dt*wind*.8f,9.f);raster();}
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
Animation* makeSnowman(){return new(std::nothrow) Snowman;}
