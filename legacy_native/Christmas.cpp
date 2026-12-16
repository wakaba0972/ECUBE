#include "Animation.h"
#include "SmoothGlyph.h"
#include <math.h>
#include <string.h>
#include <new>

namespace {
// 80 x 60 ASCII cells on the original 240 x 240 LCD.
// Compact depth buffer, immutable display snapshot, no full framebuffer.
constexpr int NX=80, NY=60, CW=3, CH=4, RINGS=48, FLAKES=64;
constexpr int LEVELS=12;
// A short luminous ribbon travels along a fixed 3-D spiral.
constexpr int SWEEP_POINTS=288, SWEEP_TAIL=78;
constexpr float SWEEP_START=11.f, SWEEP_PERIOD=8.f, SWEEP_DURATION=4.2f;
constexpr float TAU=6.28318530718f, FOCAL=365.f, CAMERA=9.6f;
constexpr float TREE_TIME=7.f, DECOR_TIME=3.f;
static_assert(NX*CW==LCD_W && NY*CH==LCD_H,"Christmas grid must fit LCD");
struct Cell { uint16_t color; uint8_t glyph; };
// Cache tiny mirrored glyph coverage once; no per-frame resampling.
struct V {float x,y,z;};
struct P {float x,y,q;};
struct Deco {V p; float phaseSin,phaseCos,reveal;};
struct Ground {V p; float reveal;};
struct Flake {float x,y,z,speed,phase;};
float sat(float x){return fmaxf(0.f,fminf(1.f,x));}
float ease(float x){x=sat(x);return x*x*(3.f-2.f*x);}
uint32_t hash(uint32_t n){n^=n>>16;n*=0x7feb352du;n^=n>>15;n*=0x846ca68bu;return n^(n>>16);}
float unit(uint32_t n){return (hash(n)&65535u)/65535.f;}
struct Tier {float bottom,height,radius;};
constexpr Tier tiers[]={{.45f,1.70f,1.65f},{1.30f,1.62f,1.36f},{2.12f,1.48f,1.05f},{2.87f,1.38f,.77f},{3.55f,1.10f,.48f}};
struct Gift {float x,z,w,h,d; int r,g,b;};
constexpr Gift gifts[]={{-1.33f,.82f,.82f,.65f,.72f,255,40,65},{.99f,.97f,.88f,.74f,.78f,40,135,255},{.12f,-1.43f,.82f,.57f,.69f,195,55,245},{1.51f,-.49f,.61f,.49f,.61f,255,105,24},{-.43f,1.48f,.60f,.46f,.56f,25,220,172}};
class Christmas final: public Animation {
 Cell live[NX*NY]{}, view[NX*NY]{};
 uint8_t glyphMask[94][CW*CH]{};
 uint16_t depth[NX*NY]; // larger reciprocal depth is closer
 P rings[2][RINGS];
 Deco ornaments[475]; Ground groundPoints[240];
 float key[RINGS], facing[RINGS], bowX[20],bowY[20];
 uint16_t greens[32], sweepColors[32];
 V sweepPath[SWEEP_POINTS];
 float co[RINGS],si[RINGS],scallop[RINGS],profile[LEVELS+1];
 Flake flakes[FLAKES];
 float age=0,angle=.35f,ca=1,sa=0,ce=1,se=0;
 float rand01(){return random(0,10001)*.0001f;}
 void reset(Flake& f,bool initial){f.x=(rand01()-.5f)*6.8f;f.z=(rand01()-.5f)*5.4f;f.y=initial?rand01()*6.f:5.8f+rand01();f.speed=.35f+rand01()*.55f;f.phase=rand01()*TAU;}
 P projected(V p)const{
   float xx=ca*p.x-sa*p.z,zz=sa*p.x+ca*p.z,yy=p.y-2.30f;
   float inv=1.f/(CAMERA+ce*zz-se*yy);
   return {(120.f+FOCAL*xx*inv)/CW,(120.f-FOCAL*(ce*yy+se*zz)*inv)/CH,inv*32768.f};
 }
 bool project(V p,int& x,int& y,float& z)const{
   P v=projected(p); if(v.x<0||v.x>=NX||v.y<0||v.y>=NY)return false;
   x=int(v.x);y=int(v.y);z=32768.f/v.q;return true;
 }
 void write(int x,int y,float q,char ch,uint16_t color){
   if(x<0||x>=NX||y<0||y>=NY)return;
   unsigned i=y*NX+x;uint16_t d=uint16_t(q);
   if(d<=depth[i])return;depth[i]=d;live[i]={color,uint8_t(ch)};
 }
 void cell(int x,int y,float z,char ch,uint16_t color){if(z>1.f)write(x,y,32768.f/z,ch,color);}
 void put(V p,char ch,uint16_t color){P v=projected(p);if(v.x>=0&&v.x<NX&&v.y>=0&&v.y<NY)write(int(v.x),int(v.y),v.q,ch,color);}
 // Rasterize only the character cells covered by a triangle. Interpolate
 // reciprocal depth in screen space; all geometry stays in front of camera.
 void tri(P a,P b,P c,char glyph,uint16_t color,bool foliage=false,int shade=0){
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
       if(foliage){unsigned noise=hash(unsigned(i)*7919u)&7u;int l=shade+int(noise)-3;if(l<0)l=0;if(l>31)l=31;constexpr char ramp[]=".:*+x#@";live[i]={greens[l],uint8_t(ramp[l*6/31])};}
       else live[i]={color,uint8_t(glyph)};
     }w0+=dy0;w1+=dy1;w2+=dy2;
   }
 }
 void quad(P a,P b,P c,P d,char glyph,uint16_t color,bool leaf=false,int shade=0){tri(a,b,c,glyph,color,leaf,shade);tri(a,c,d,glyph,color,leaf,shade);}
 float radius(const Tier& t,float v,int j)const{return t.radius*powf(1.f-v,.86f)*scallop[j];}
 float outer(float y,int j)const{float r=0;for(const auto& t:tiers){float h=(y-t.bottom)/t.height;if(h>=0&&h<=1)r=fmaxf(r,radius(t,h,j));}return r;}
 void tree(float grown){
   float top=4.65f*grown;
   for(int k=0;k<12;++k){float y=.04f+k*.055f;if(y>top)break;for(int j=0;j<RINGS;j+=4){float light=.4f+.6f*facing[j];put({.17f*co[j],y,.17f*si[j]},'|',rgb(int(180*light),int(100*light),int(35*light)));}}
   for(const auto& t:tiers){
     if(top<t.bottom)continue;
     float end=sat((top-t.bottom)/t.height);
     int steps=int(ceilf(end*LEVELS));if(steps<1)steps=1;
     for(int k=0;k<=steps;++k){float v=fminf(float(k)/LEVELS,end),y=t.bottom+t.height*v;
       float shape=k==steps&&v<1.f?powf(1.f-v,.86f):profile[k];
       float base=t.radius*shape*ease((top-y+.08f)/.42f);
       P* curr=rings[k&1];P* prev=rings[(k+1)&1];
       for(int j=0;j<RINGS;++j){float r=base*scallop[j];curr[j]=projected({r*co[j],y,r*si[j]});}
       if(!k)continue;
       float skirt=ease((v-.5f/LEVELS)/.17f),tip=1.f-.2f*v;
       for(int j=0;j<RINGS;++j){int next=(j+1)%RINGS;
         // Outer surface winds clockwise in screen space on its visible side.
         P a=prev[j],b=prev[next],c=curr[next],d=curr[j];
         float cross=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
         if(cross>=0)continue;
         float light=ease(sat((sat((.06f+.46f*facing[j]+.60f*key[j])*(.24f+.76f*skirt)*tip+.04f)-.12f)*1.32f));
         int shade=int(light*31.f);quad(a,b,c,d,'#',0,true,shade);
       }
     }
   }
 }
 void decorations(float progress){
   float ss=sinf(age*2.5f),cs=cosf(age*2.5f),so=sinf(age*2.1f),coo=cosf(age*2.1f);
   for(int i=0;i<475;++i){const auto& d=ornaments[i];if(d.reveal>progress)continue;
     P p=projected(d.p);if(p.x<0||p.x>=NX||p.y<0||p.y>=NY)continue;
     if(uint16_t(p.q)<=depth[int(p.y)*NX+int(p.x)])continue;
     if(i<390){float glow=.80f+.20f*(ss*d.phaseCos+cs*d.phaseSin);write(int(p.x),int(p.y),p.q,i%5==0?'*':'+',rgb(int(255*glow),int(218*glow),12));}
     else {int n=i-390,c=n%4;float glow=.84f+.16f*(so*d.phaseCos+coo*d.phaseSin);
       uint16_t col=c==0?rgb(int(255*glow),35,65):c==1?rgb(45,int(178*glow),255):c==2?rgb(255,int(230*glow),75):rgb(240,65,int(245*glow));write(int(p.x),int(p.y),p.q,n%3?'o':'@',col);}
   }
   float s=ease((progress-.70f)/.30f);if(s<=0)return;
   int x,y;float z;if(project({0,4.89f,0},x,y,z)){
     float glow=s*(.85f+.15f*sinf(age*3.f));uint16_t gold=rgb(int(255*glow),int(231*glow),int(90*glow));z-=.15f;
     cell(x,y,z,'@',gold);cell(x-1,y,z,'-',gold);cell(x+1,y,z,'-',gold);cell(x,y-1,z,'*',gold);cell(x,y+1,z,'+',gold);
     if(s>.6f){cell(x-2,y,z,'*',gold);cell(x+2,y,z,'*',gold);cell(x-1,y+1,z,'/',gold);cell(x+1,y+1,z,'\\',gold);}
   }
 }
 void boxes(float progress){
   constexpr float split[]={-.5f,-.12f,.12f,.5f};
   for(int n=0;n<5;++n){const auto& g=gifts[n];float s=ease(progress*1.65f-n*.15f);if(s<=0)continue;
     // Each visible face is divided into ribbon and wrapping-paper rectangles.
     for(int face=0;face<5;++face){
       float light=face==0?.68f:face==1?.24f:face==2?.92f:face==3?.38f:1.f;
       // View direction in world coordinates, with finite-distance correction.
       float eyeX=-CAMERA*ce*sa,eyeZ=-CAMERA*ce*ca;
       if((face==0&&eyeX>=g.x-g.w*s*.5f)||(face==1&&eyeX<=g.x+g.w*s*.5f)||(face==2&&eyeZ>=g.z-g.d*s*.5f)||(face==3&&eyeZ<=g.z+g.d*s*.5f))continue;
       auto point=[&](float u,float v){V p;if(face<2)p={face?.5f:-.5f,v+.5f,u};else if(face<4)p={u,v+.5f,face==2?-.5f:.5f};else p={u,1.f,v};return projected({g.x+p.x*g.w*s,p.y*g.h*s,g.z+p.z*g.d*s});};
       for(int a=0;a<3;++a)for(int b=0;b<3;++b){bool ribbon=a==1||(face==4&&b==1);
         uint16_t color=ribbon?rgb(int(255*(.45f+.55f*light)),int(210*(.45f+.55f*light)),int(24*light)):rgb(int(g.r*light),int(g.g*light),int(g.b*light));
         quad(point(split[a],split[b]),point(split[a+1],split[b]),point(split[a+1],split[b+1]),point(split[a],split[b+1]),ribbon?'+':face==4?'x':face<2?':':'=',color);
       }
       // Sample only the four thin edges, not the full face.
       uint16_t edge=rgb(int(g.r*fminf(1.f,light+.27f)),int(g.g*fminf(1.f,light+.27f)),int(g.b*fminf(1.f,light+.27f)));
       for(int k=0;k<=12;++k){float u=float(k)/12.f-.5f;P ps[]={point(u,-.5f),point(u,.5f),point(-.5f,u),point(.5f,u)};for(P p:ps)if(p.x>=0&&p.x<NX&&p.y>=0&&p.y<NY)write(int(p.x),int(p.y),p.q+12.f,'#',edge);}
     }
     for(int k=0;k<20;++k)for(int sign=-1;sign<=1;sign+=2)put({g.x+sign*bowX[k]*s,g.h*s+.075f+bowY[k]*s,g.z},'*',rgb(255,221,74));
   }
 }
 void lightSweep(){
   if(age<SWEEP_START)return;
   float phase=fmodf(age-SWEEP_START,SWEEP_PERIOD);
   if(phase>=SWEEP_DURATION)return;
   float head=(phase/SWEEP_DURATION)*(SWEEP_POINTS-1+SWEEP_TAIL);
   int first=int(head)-SWEEP_TAIL;if(first<0)first=0;
   int last=int(head);if(last>=SWEEP_POINTS)last=SWEEP_POINTS-1;
   for(int i=first;i<=last;++i){
     float intensity=sat(1.f-(head-i)/SWEEP_TAIL);
     if(intensity<.06f)continue;
     P p=projected(sweepPath[i]);
     if(p.x<0||p.x>=NX||p.y<0||p.y>=NY)continue;
     // Same depth buffer as the tree, gifts and snow; far side is hidden.
     int shade=int(intensity*31.f);
     write(int(p.x),int(p.y),p.q,shade>26?'@':shade>17?'#':shade>7?'*':'+',sweepColors[shade]);
   }
 }
 void snowGround(float grown){
   if(grown<=0.f)return;
   // Three radial bands form an irregular, shallow snow bank under the tree.
   // The ground expands from the centre and uses the existing triangle rasterizer.
   constexpr int BANDS=3;
   P ring[BANDS+1][RINGS];
   for(int k=0;k<=BANDS;++k){
     float u=float(k)/BANDS;
     for(int j=0;j<RINGS;++j){
       float outline=1.f+.035f*co[(j*5)%RINGS]+.025f*si[(j*7)%RINGS];
       float r=2.55f*grown*u*outline;
       float y=-.095f+.025f*u*(1.f-u)*co[(j*3)%RINGS];
       ring[k][j]=projected({r*co[j],y,r*si[j]});
     }
   }
   for(int k=0;k<BANDS;++k)for(int j=0;j<RINGS;++j){
     int n=(j+1)%RINGS;
     float light=.82f-.12f*float(k)+.09f*key[j];
     uint16_t col=rgb(int(205*light),int(230*light),int(255*light));
     char ch=k==2?':':k==1?'x':'#';
     quad(ring[k][j],ring[k+1][j],ring[k+1][n],ring[k][n],ch,col);
   }
   // Sparse brighter crystals sit above the snow, behind the gifts and tree.
   for(int i=0;i<240;++i){const auto& g=groundPoints[i];
     if(g.reveal>grown)continue;
     V p={g.p.x*grown,g.p.y,g.p.z*grown};
     put(p,i%11==0?'*':i%3==0?'+':'.',i%5==0?rgb(245,250,255):rgb(150,190,225));
   }
 }
 void raster(){
   memset(live,0,sizeof live);memset(depth,0,sizeof depth);
   ca=cosf(angle);sa=sinf(angle);float elevation=.16f+.045f*sinf(angle*.65f);ce=cosf(elevation);se=sinf(elevation);
   for(int j=0;j<RINGS;++j)facing[j]=fmaxf(0.f,-(sa*co[j]+ca*si[j]));
   float growth=ease(age/TREE_TIME),ground=ease(age/2.f);
   snowGround(ground);
   if(growth>0)tree(growth);
   if(age>TREE_TIME)decorations(ease((age-TREE_TIME)/DECOR_TIME));
   if(age>TREE_TIME+1.f)boxes(sat((age-TREE_TIME-1.f)/3.f));
   lightSweep();
   float snow=ease((age-1.f)/3.f);
   for(int i=0;i<FLAKES;++i){if(float(i)/FLAKES>=snow)break;const auto& f=flakes[i];float x=f.x+.18f*sinf(age*1.35f+f.phase),light=.48f+.52f*unit(i+111);put({x,f.y,f.z},i%7==0?'*':i%3==0?'+':'.',rgb(int(228*light),int(240*light),int(255*light)));}
 }
 public:
 bool begin()override{
   age=0;angle=.35f;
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
   for(int j=0;j<RINGS;++j){co[j]=cosf(TAU*j/RINGS);si[j]=sinf(TAU*j/RINGS);key[j]=fmaxf(0.f,-.72f*co[j]-.69f*si[j]);}
   for(int j=0;j<RINGS;++j)scallop[j]=.94f+.10f*co[(j*9)%RINGS]+.04f*si[(j*5)%RINGS];
   for(int k=0;k<=LEVELS;++k)profile[k]=powf(1.f-float(k)/LEVELS,.86f);
   for(int k=0;k<32;++k){float l=k/31.f;greens[k]=rgb(int(2+30*l),int(24+231*l),int(10+48*l));}
   for(int i=0;i<475;++i){int n=i-390;float v=i<390?i/389.f:unit(n+1500);float y=i<390?.62f+3.68f*v:.65f+3.45f*v;int j=i<390?int(4.2f*v*RINGS)%RINGS:hash(n+2900)%RINGS;float r=outer(y,j)+(i<390?.085f:.13f);float phase=i<390?i*.21f:n*1.7f;ornaments[i]={{r*co[j],y,r*si[j]},sinf(phase),cosf(phase),v};}
   for(int i=0;i<240;++i){float r=2.5f*sqrtf(unit(i+600)),a=TAU*unit(i+900);groundPoints[i]={{r*cosf(a),-.04f,r*sinf(a)},unit(i+1200)};}
   for(int i=0;i<20;++i){float a=TAU*i/20.f;bowX[i]=.10f+.10f*cosf(a);bowY[i]=.065f*sinf(a);}
   // Continuous conical spiral well clear of the scalloped tree silhouette.
   // Cache positions and the saturated gold gradient once, not per frame.
   for(int i=0;i<SWEEP_POINTS;++i){
     float v=float(i)/(SWEEP_POINTS-1),a=TAU*3.6f*v;
     float y=.48f+4.16f*v;
     // Smooth conical orbit with extra clearance from the widest branch tips.
     int j=int(a/TAU*RINGS)%RINGS;
     float r=fmaxf(2.32f-1.74f*v,outer(y,j)+.62f);
     sweepPath[i]={r*cosf(a),y,r*sinf(a)};
   }
   for(int i=0;i<32;++i){float l=i/31.f;
     // Keep the visible tail golden instead of fading into brown/white.
     float glow=sqrtf(l);
     sweepColors[i]=rgb(int(255*glow),int((175.f+45.f*l)*glow),int((12.f+48.f*l*l)*glow));
   }
   for(auto& f:flakes)reset(f,true);raster();return true;
 }
 void update(float dt)override{age+=dt;angle=fmodf(angle+dt*.23f,TAU);for(auto& f:flakes){f.y-=f.speed*dt;if(f.y<0)reset(f,false);}raster();}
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
Animation* makeChristmas(){return new(std::nothrow) Christmas;}
