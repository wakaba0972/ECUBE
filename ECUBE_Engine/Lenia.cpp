#include "Animation.h"
#include <math.h>
#include <string.h>
namespace {
static constexpr char seedRLE[] =
"10.EL2QLE$7.TpU2qHqCpXpUpNpFL$4.JrVtTuKuPuKtLrXqTqHqCpPpDG$3.qWtDqRpKqEsMuXvBtGrApXpUpSpIO$2.rQrN4.pAuAvRtTrIpUpIpKpFO$.pSsM6.tJwFuNsPsFrVpPpDL$.uFB6.tJ2yO2yLyOyDsKL$pDuC6.pFxW3yOwIwD2xPqH$rNtV5.EsMxCyIyOwXtJsMtJwFuX$sHuSV3.EpDvOwFxEwQsRqR2qHsFvWE$rQvJsWpPQpKpSqCvEvBuCpD3.BpDtGrQ$pXuKvMuPtLsWsCrIuCtBrS6.qWrQ$EsKvEwXyBwLtVrVsCrDqH6.pXrG$.qHtVxJyOwQrQpNqJpPV6.qJqE$.JsUxMyOrX10.pFqRJ$2.rQxPwIpI9.pKqJT$2.qJxEuPpKB7.qCpP$2.EvOvMpPO5.TrGqH$3.sCyOqEpIOEBOqHqEsRtG$4.xMsMqJqCpXqJqRpIqOuCtBsF$5.xPrAqTqMpSE.rSsMrLqRqHV.TpS$6.vErDE2.VpPB$7.pIrNqHpKQ!";
class Lenia final: public Animation {
 static constexpr int W=64,H=64,N=W*H,SCREEN_W=240;
static constexpr float R=13.0f, MU=0.156f, SIGMA=0.0224f, DT=0.1f;
static constexpr bool AUTO_RESEED=false;
struct Complex{float re,im;};
 float fieldA[N],kernelSpectrum[N]; Complex work[N],twiddle[W/2];
 uint8_t bitrev[W],renderSnapshot[N],sampleIndex[240],sampleFrac[240]; uint16_t colorLUT[256]; uint32_t generation=0;
void fftLine(Complex *p, int stride, bool inverse) {
  for (int i=0;i<W;++i) {
    int j=bitrev[i];
    if (j>i) { Complex t=p[i*stride]; p[i*stride]=p[j*stride]; p[j*stride]=t; }
  }
  for (int len=2;len<=W;len*=2) {
    int half=len/2, step=W/len;
    for (int j=0;j<half;++j) {
      float wr=twiddle[j*step].re, wi=twiddle[j*step].im;
      if (inverse) wi=-wi;
      for (int i=j;i<W;i+=len) {
        Complex &a=p[i*stride], &b=p[(i+half)*stride];
        float br=b.re*wr-b.im*wi, bi=b.re*wi+b.im*wr;
        float ar=a.re, ai=a.im;
        a.re=ar+br; a.im=ai+bi; b.re=ar-br; b.im=ai-bi;
      }
    }
  }
}
void fft2(bool inverse) {
  for (int y=0;y<H;++y) fftLine(work+y*W,1,inverse);
  for (int x=0;x<W;++x) fftLine(work+x,W,inverse);
}
float kernelWeight(int x,int y) {
  float r=sqrtf(float(x*x+y*y))/R;
  if (r>=1.0f) return 0;
  float v=4.0f*r*(1.0f-r); v*=v; return v*v;
}
void buildKernel() {
  for (int i=0;i<W;++i) {
    int v=i,b=0; for(int j=0;j<6;++j){b=(b<<1)|(v&1);v>>=1;} bitrev[i]=b;
  }
  for(int i=0;i<W/2;++i){float a=-6.283185307179586f*i/W;twiddle[i]={cosf(a),sinf(a)};}
  float sum=0;
  for(int y=0;y<H;++y) for(int x=0;x<W;++x){
    float k=kernelWeight(x<W/2?x:x-W,y<H/2?y:y-H);
    work[y*W+x]={k,0}; sum+=k;
  }
  for(int i=0;i<N;++i) work[i].re/=sum;
  fft2(false);
  // Radially symmetric kernel has a real-valued Fourier spectrum.
  for(int i=0;i<N;++i) kernelSpectrum[i]=work[i].re;
}
// Gyrorbium gyrans (OG2g) seed data from Bert Chan's Lenia catalogue:
// https://github.com/Chakazul/Lenia/blob/master/Python/animals.json
// R=13, T=10, b=1, m=.156, s=.0224, kn=1, gn=1 (both polynomial quad4).
void seedField() {
  memset(fieldA,0,sizeof(float)*N);
  int x=0,y=0,count=0;
  for(const char *p=seedRLE;*p && *p!='!';++p){
    char c=*p;
    if(c>='0'&&c<='9'){count=count*10+c-'0';continue;}
    int run=count?count:1; count=0;
    if(c=='$'){y+=run;x=0;continue;}
    int value=0;
    if(c>='p'&&c<='y'){value=(c-'p')*24+(*++p-'A')+25;}
    else if(c>='A'&&c<='X') value=c-'A'+1;
    else if(c=='o') value=255;
    for(int j=0;j<run;++j,++x) fieldA[((y+22)&63)*W+((x+22)&63)]=value/255.0f;
  }
  generation=0;
}
void buildRenderTables(){
  for(int i=0;i<256;++i){uint16_t c=((i&248)<<8)|((i&252)<<3)|(i>>3);colorLUT[i]=c;}
  for(int i=0;i<SCREEN_W;++i){unsigned q=i*W*256u/SCREEN_W;sampleIndex[i]=q>>8;sampleFrac[i]=q&255;}
}
void publishSnapshot(){for(int i=0;i<N;++i) renderSnapshot[i]=(uint8_t)(fieldA[i]*255.0f+0.5f);}
uint32_t updateField(){
  uint32_t started=micros();
  for(int i=0;i<N;++i) work[i]={fieldA[i],0};
  fft2(false);
  for(int i=0;i<N;++i){work[i].re*=kernelSpectrum[i];work[i].im*=kernelSpectrum[i];}
  fft2(true);
  float mass=0;
  for(int i=0;i<N;++i){
    float u=work[i].re*(1.0f/N), d=(u-MU)/(3.0f*SIGMA);
    float g=1.0f-d*d; if(g<0)g=0; g*=g;g*=g;
    float a=fieldA[i]+DT*(2.0f*g-1.0f);
    fieldA[i]=a<0?0:(a>1?1:a); mass+=fieldA[i];
  }
  ++generation;
  if(AUTO_RESEED && mass<0.01f) seedField();
  return micros()-started;
}
public:
 bool begin() override {buildKernel();buildRenderTables();seedField();return true;}
 void update(float) override {updateField();}
 void snapshot() override {publishSnapshot();}
void renderStrip(uint16_t* pixels,int y0) override {
 for(int py=0;py<STRIP;++py){int sy=y0+py,ya=sampleIndex[sy],fy=sampleFrac[sy];
 const uint8_t *a=renderSnapshot+ya*W,*b=renderSnapshot+((ya+1)&63)*W;
 int vertical[W]; for(int x=0;x<W;++x) vertical[x]=a[x]*(256-fy)+b[x]*fy;
 for(int px=0;px<LCD_W;++px){int x=sampleIndex[px],fx=sampleFrac[px]; unsigned v=vertical[x]*(256-fx)+vertical[(x+1)&63]*fx; pixels[py*LCD_W+px]=colorLUT[(v+32768u)>>16];}}
}
}; }
Animation* makeLenia(){return new(std::nothrow) Lenia;}
