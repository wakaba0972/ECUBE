#include "Animation.h"
#include "SmoothGlyph.h"
#include "Config.h"
#include <Wire.h>
#include <math.h>
#include <string.h>
namespace {
constexpr float TAU=6.28318530718f;
constexpr int MAX_GLYPHS=64, BUBBLE_COUNT=6, FLOOR_BUBBLE_COUNT=5, FOOD_COUNT=3;
constexpr float BASE_SCALE=2.f, MAX_SCALE=5.7f, GROWTH_CURVE_MAX=7.5f, SHAKE_SECONDS=1.2f;
// Falling leaf motion: screen coordinates, pixels and seconds.
constexpr float FALL_SPEED=36.f, FALL_ACCEL=48.f;
constexpr float FALL_SWAY=16.f, FALL_OMEGA=4.5f, FALL_TILT=.23f;
constexpr int MEALS_TO_GROW=8;
constexpr float FOOD_INTERVAL_MIN=16.f, FOOD_INTERVAL_MAX=22.f; // normal viewing cadence
constexpr float GROWTH_POWER=2.6f, GROW_SPEED=4.f, FINAL_GROW_SECONDS=.25f, SHRINK_SPEED=12.f;
constexpr float TEXT_SCALE=1.6f, STAR_SCALE=.8f;
constexpr float TEXT_ADVANCE=10.f, STAR_GAP=3.f, STAR_RAISE=5.f;
constexpr int BUBBLE_CHANCE=30; // percent per breath; previously effectively 15%
struct Glyph { int16_t x,y; uint16_t color; uint8_t c,w,h; bool mirrorX; float angle; };
struct Bubble { float x,y,speed,age,phase,size; bool active,large; };
struct FloatingText { const char* word=nullptr; float x=0,y=0,age=0,life=0; };
struct Food { float x,y,size; bool active,large; };
constexpr float BODY_RATIO[7]={1.25f,.85f,1.f,1.08f,1.f,1.15f,1.10f};
constexpr float SWIM_LEFT=24.f, SWIM_RIGHT=216.f;
// Signed spacing between glyph cells; negative values overlap the blank cell margins.
constexpr float BODY_GAP[6]={1.f,1.f,-1.25f,-1.25f,1.f,1.f};
float glyphOffset(int i){
  float total=0, pos=0;
  for(int j=0;j<7;++j) total+=5.f*BODY_RATIO[j]+(j<6?BODY_GAP[j]:0.f);
  for(int j=0;j<i;++j) pos+=5.f*BODY_RATIO[j]+BODY_GAP[j];
  return pos+2.5f*BODY_RATIO[i]-total*.5f;
}
float randf(float lo,float hi){return lo+(hi-lo)*float(random(0,10000))/10000.f;}
float approach(float a,float b,float step){return a<b?fminf(a+step,b):fmaxf(a-step,b);}
// Boot-owned IMU configuration and reference; retained across scene changes.
bool imuOK=false, referenced=false;
const char* imuStatus="not initialized";
uint8_t imuID=0;
float lastAccel[3]={0,0,0};
float reference[2]={0,0}, gyroBias[3]={0,0,0}, lastGyro[3]={0,0,0};
float fused[2]={0,0}, motion[2]={0,0};
int selectedAxis=AQUARIUM_IMU_X_AXIS==1?1:0;
bool writeIMU(uint8_t reg,uint8_t val){Wire.beginTransmission(0x68);Wire.write(reg);Wire.write(val);return Wire.endTransmission()==0;}
bool readIMU(uint8_t reg,uint8_t* data,int n){Wire.beginTransmission(0x68);Wire.write(reg);if(Wire.endTransmission(false)!=0)return false;if(Wire.requestFrom(uint8_t(0x68),uint8_t(n))!=n)return false;for(int i=0;i<n;++i)data[i]=Wire.read();return true;}
int16_t signedWord(const uint8_t* b){return int16_t((uint16_t(b[0])<<8)|b[1]);}
bool readMotion(){
  uint8_t b[14];if(!readIMU(0x3B,b,14))return false;
  for(int i=0;i<3;++i){lastAccel[i]=signedWord(b+2*i)/16384.f;lastGyro[i]=signedWord(b+8+2*i)/131.f;}
  return true;
}
// Always fuse both physical planes independently, even when auto selection is off.
int horizontal(int k){return k;}
int vertical(){return AQUARIUM_IMU_Y_AXIS;}
float accelRoll(int k){return atan2f(lastAccel[horizontal(k)],lastAccel[vertical()]);}
float projection(int k){return hypotf(lastAccel[horizontal(k)],lastAccel[vertical()]);}
float accelNorm(){return sqrtf(lastAccel[0]*lastAccel[0]+lastAccel[1]*lastAccel[1]+lastAccel[2]*lastAccel[2]);}
float rollRate(int k){
  int h=horizontal(k),v=vertical(),n=3-h-v;
  if(h==v||n<0||n>2)return 0;
  // d(a_h)/dt = -(omega cross a)_h. XZ -> -gyroY; YZ -> +gyroX.
  float sign=((h==0&&v==1)||(h==1&&v==2)||(h==2&&v==0))?1.f:-1.f;
  return sign*(lastGyro[n]-gyroBias[n])*.01745329252f;
}
float wrap(float a){return remainderf(a,TAU);}
void fuseMotion(float dt,bool immediate){
  const float norm=accelNorm();
  for(int k=0;k<2;++k){
    float rate=rollRate(k), mag=projection(k), measured=wrap(accelRoll(k)-reference[k]);
    fused[k]=wrap(fused[k]+rate*dt);
    if(mag>.12f&&norm>.65f&&norm<1.45f){
      float confidence=fmaxf(.15f,1.f-fabsf(norm-1.f)*2.f);
      float gain=immediate?1.f:1.f-expf(-dt*confidence/AQUARIUM_IMU_TAU);
      fused[k]=wrap(fused[k]+gain*wrap(measured-fused[k]));
    }
    float weight=1.f-expf(-dt/.45f);
    motion[k]+=(fabsf(rate)-motion[k])*weight;
  }
  if(AQUARIUM_IMU_AUTO_AXIS){
    int other=1-selectedAxis;
    // Hysteresis: do not switch at rest, or simply because an angle crosses zero.
    if((motion[other]>.30f&&motion[other]>2.2f*motion[selectedAxis]&&projection(other)>.20f)||
       (immediate&&fabsf(fused[other])>.30f&&fabsf(fused[other])>2.2f*fabsf(fused[selectedAxis]))) selectedAxis=other;
  }
}
class Aquarium final:public Animation {
 Glyph live[MAX_GLYPHS],view[MAX_GLYPHS]; int liveCount=0,viewCount=0;
 Bubble bubbles[BUBBLE_COUNT]{}, floorBubbles[FLOOR_BUBBLE_COUNT]{}; Food food[FOOD_COUNT]{};
 float x=120,y=105,t=0,scale=BASE_SCALE,shake=0,foodTimer=1.5f,breath=0,turnTimer=0,floorTimer=.8f;
 FloatingText text;
 float angle=0, cs=1, sn=0, imuLog=0;
 float finalGrowSpeed=0.f, fallAge=0.f, fallOriginX=120.f;
 bool unconscious=false;
 int dir=-1,meals=0; bool shrinking=false;
 // World coordinates use gravity-down +Y. Screen coordinates rotate about its center.
 void screen(float wx,float wy,float& sx,float& sy) const {wx-=120;wy-=120;sx=120+cs*wx-sn*wy;sy=120+sn*wx+cs*wy;}
 void world(float sx,float sy,float& wx,float& wy) const {sx-=120;sy-=120;wx=120+cs*sx+sn*sy;wy=120-sn*sx+cs*sy;}
 void rebase(float& px,float& py,float oldC,float oldS){float sx=120+oldC*(px-120)-oldS*(py-120),sy=120+oldS*(px-120)+oldC*(py-120);world(sx,sy,px,py);}
 void updateGravity(float dt,bool immediate=false){
   if(!imuOK||!referenced)return;
   float goal=wrap(AQUARIUM_IMU_SIGN*fused[selectedAxis]);
   float delta=wrap(goal-angle),oldC=cs,oldS=sn;
   angle=wrap(angle+delta*(immediate?1.f:1.f-expf(-dt/.035f)));cs=cosf(angle);sn=sinf(angle);
   rebase(x,y,oldC,oldS);for(auto& f:food)if(f.active)rebase(f.x,f.y,oldC,oldS);for(auto& b:bubbles)if(b.active)rebase(b.x,b.y,oldC,oldS);for(auto& b:floorBubbles)if(b.active)rebase(b.x,b.y,oldC,oldS);
   if(text.word)rebase(text.x,text.y,oldC,oldS);
   if(unconscious)fallOriginX=x-FALL_SWAY*sinf(fallAge*FALL_OMEGA);


 }
 bool inside(float wx,float wy,float margin=0) const {float sx,sy;screen(wx,wy,sx,sy);return sx>=margin&&sx<=240-margin&&sy>=margin&&sy<=240-margin;}
 // Vertical slice of the actual screen rectangle in world coordinates.
 bool slice(float wx,float margin,float& lo,float& hi) const {
   lo=-1000;hi=1000;float u=wx-120,limit=120-margin;
   const float A[2]={-sn,cs},B[2]={cs*u,sn*u};
   for(int i=0;i<2;++i){if(fabsf(A[i])<.0001f){if(fabsf(B[i])>limit)return false;continue;}float a=(-limit-B[i])/A[i]+120,b=(limit-B[i])/A[i]+120;lo=fmaxf(lo,fminf(a,b));hi=fminf(hi,fmaxf(a,b));}return lo<=hi;
 }
 void clampFish(){float sx,sy;screen(x,y,sx,sy);sx=fmaxf(24,fminf(216,sx));sy=fmaxf(24,fminf(216,sy));world(sx,sy,x,y);}
 float mouthOffset() const {return -glyphOffset(0)*scale;}
 float fallTilt() const {return unconscious?FALL_TILT*sinf(fallAge*FALL_OMEGA):0.f;}
 float bodyX(int i) const {return -dir*glyphOffset(i)*scale;}
 float mouthX() const {return x+bodyX(0);}
 float mouthSway() const {return 2.f*sinf(t*7.f+.6f);}
 float mouthShake() const {return shake>0.f?1.5f*fminf(1.f,shake/.25f)*sinf(t*47.f):0.f;}
 float mouthY() const {return y+scale*.55f+mouthSway()+mouthShake()+bodyX(0)*fallTilt();}
 void put(float x0,float y0,char c,uint16_t color,float s,float verticalScale=0.f,bool mirrorX=false,bool fixedScreen=false){
   if(!fixedScreen){float sx,sy;screen(x0,y0,sx,sy);x0=sx;y0=sy;}
   int w=int(lroundf(5*s)),h=int(lroundf(7*(verticalScale>0.f?verticalScale:s)));
   int px=int(lroundf(x0-w*.5f)),py=int(lroundf(y0-h*.5f));
   if(liveCount>=MAX_GLYPHS)return;
   live[liveCount++]={int16_t(px),int16_t(py),color,uint8_t(c),uint8_t(w),uint8_t(h),mirrorX,angle};
 }
 // Every reaction has two decorative stars; measure actual glyph bounds.
 float textHalf(const char* word) const {
   const int n=int(strlen(word))-2;
   return ((n-1)*TEXT_ADVANCE+5.f*TEXT_SCALE+2.f*(STAR_GAP+5.f*STAR_SCALE))*.5f;
 }
 // Single independent floating label: newer events replace older ones.
 void say(const char* word,float life=1.4f){
   float half=textHalf(word);
   float cx=mouthX()+dir*8.f;
   float cy=mouthY()-scale*3.8f-13.f;
   float sx,sy;screen(cx,cy,sx,sy);float pad=fminf(90.f,half+5.f);sx=fmaxf(pad,fminf(240-pad,sx));sy=fmaxf(pad,fminf(240-pad,sy));world(sx,sy,cx,cy);
   text.word=word;text.x=cx;text.y=cy;text.age=0.f;text.life=life;
 }
 void eatingText(){
   static const char* const early[]={"*nom*","*yum*","*munch*"};
   static const char* const middle[]={"*chomp*","*gulp*","*mmm*"};
   static const char* const full[]={"*burp*","*hic*","*oof*"};
   static const char* const alarm[]={"*eep!*","*uh-oh!*"};
   if(meals==MEALS_TO_GROW)say(alarm[random(0,2)],1.4f);
   else if(meals<=2)say(early[random(0,3)]);
   else if(meals<=4)say(middle[random(0,3)]);
   else say(full[random(0,3)]);
 }
 void drawText(){
   if(!text.word||text.age>=text.life)return;
   float fade=fminf(1.f,(text.life-text.age)/.45f);
   int shade=int(215.f*fade);
   float half=textHalf(text.word);
   float cx=text.x+1.5f*sinf(text.age*3.f);
   float cy=text.y-12.f*text.age;
   const int n=int(strlen(text.word))-2;
   const float bodyHalf=((n-1)*TEXT_ADVANCE+5.f*TEXT_SCALE)*.5f;
   const uint16_t color=rgb(shade,shade,shade);
   const float starX=bodyHalf+STAR_GAP+2.5f*STAR_SCALE;
   // Pre-mirror the entire label for the ECUBE optical reflection.
   put(cx+starX,cy-STAR_RAISE,'*',color,STAR_SCALE,0.f,true);
   for(int i=0;i<n;++i)
     put(cx-(i-(n-1)*.5f)*TEXT_ADVANCE,cy,text.word[i+1],color,TEXT_SCALE,0.f,true);
   put(cx-starX,cy-STAR_RAISE,'*',color,STAR_SCALE,0.f,true);
 }
 void compose(){
   liveCount=0;
   // Two rooted plants; no waterline or substrate.
   for(int p=0;p<2;++p){int count=p?4:7;float root=p?205.f:28.f;
     for(int j=0;j<count;++j){float u=float(j)/float(count-1),phase=t*1.7f-j*.55f+p*1.8f;
       // Roots remain attached to the original glass floor. Bend toward buoyant up,
       // but do not grow through the glass when the cube is inverted.
       float ux=sn,uy=-cs;uy=fminf(-.18f,uy);float norm=sqrtf(ux*ux+uy*uy);ux/=norm;uy/=norm;
       float px=root+ux*j*13.f+u*9.f*sinf(phase),py=232+uy*j*13.f;
       // Compress bending near a side wall instead of letting the plant leave the tank.
       if(px<8.f)px=8.f+(8.f-px)*.12f;else if(px>232.f)px=232.f-(px-232.f)*.12f;
       put(px,py,cosf(phase)>0?'(':')',rgb(38,120+int(65*u),76),2.9f,2.2f,false,true);
     }
   }
   for(const auto& f:food)if(f.active)put(f.x,f.y,f.large?'O':'o',rgb(245,190,100),f.size);
   for(const auto& b:floorBubbles)if(b.active)drawBubble(b);
   for(const auto& b:bubbles)if(b.active)drawBubble(b);
   // Head-to-tail order; mirror the glyphs and positions together.
   const char* shape=dir<0?"<o)))><":">o(((<>";
   for(int i=0;i<7;++i){char c=shape[i]; bool eyeChar=i==1;
     if(eyeChar){
       if(shake>0)c='@';
       else if(shrinking||unconscious)c='x';
     }
     float tailDist=fmaxf(0.f,(i-1.f)/5.f);
     float dy=tailDist*4.f*sinf(t*7.f-tailDist*3.f);
     if(i==0)dy=mouthY()-y;
     if(eyeChar){
       dy-=scale*1.35f;
       dy+=1.5f*sinf(t*7.f+.3f);
     }
     if(i!=0)dy+=bodyX(i)*fallTilt();
     float s=scale*BODY_RATIO[i];
     if(shake>0){
       float envelope=fminf(1.f,shake/.25f);
       s*=1.f+.17f*envelope*sinf(t*39.f+i*2.1f);
       if(eyeChar)dy+=1.5f*envelope*sinf(t*47.f+i*2.3f);
     }
     put(x+bodyX(i),y+dy,c,eyeChar?rgb(255,255,245):rgb(245,205,125),s);
   }
   drawText();
 }
 void drawBubble(const Bubble& b){
   put(b.x+(2.f+.7f*b.size)*sinf(b.phase+b.age*3.f),b.y,b.large?'O':'o',rgb(95,190,220),b.size);
 }
 void spawnBubble(){for(auto& b:bubbles)if(!b.active){
   // Bubble glyph is 65–80% of the normal eye glyph at emission.
   const float size=scale*BODY_RATIO[1]*randf(.65f,.80f);
   b={mouthX(),mouthY()-3.5f*size,randf(13,24),0,randf(0,TAU),size,true,random(0,3)==0};return;}}
 void spawnFloorBubble(){for(auto& b:floorBubbles)if(!b.active){
   float wx=randf(30,210),lo,hi;if(!slice(wx,0,lo,hi))return;
   b={wx,hi-2.f,randf(17,28),0,randf(0,TAU),randf(1.15f,1.85f),true,random(0,3)==0};return;}}
 void advanceBubble(Bubble& b,float dt){if(b.active){b.age+=dt;b.y-=b.speed*dt;if(!inside(b.x,b.y,-8.f-3.5f*b.size))b.active=false;}}

 void spawnFood(){for(auto& f:food)if(!f.active){float wx=randf(30,210),lo,hi;if(!slice(wx,12,lo,hi))return;f={wx,lo+2.f,randf(1.0f,1.85f),true,random(0,3)==0};return;}}
 public:
 bool begin() override {Serial.println("Aquarium v0.50 | pitch navigation | food 16-22 s");Serial.printf("IMU status: %s | WHO_AM_I=0x%02X | axes=%d,%d | last a=(%.3f,%.3f,%.3f) g\n",imuStatus,imuID,AQUARIUM_IMU_X_AXIS,AQUARIUM_IMU_Y_AXIS,lastAccel[0],lastAccel[1],lastAccel[2]);updateGravity(0.f,true);compose();snapshot();return true;}
 void update(float dt) override {
   dt=fmaxf(0.f,fminf(dt,.1f));t=fmodf(t+dt,TAU*100.f);
   updateGravity(dt);
   turnTimer=fmaxf(0.f,turnTimer-dt);
   text.age+=dt;
   if(shake>0){shake=fmaxf(0.f,shake-dt);if(shake==0){meals=0;shrinking=true;say("*pop!*",.65f);}}
   const float progress=float(meals)/MEALS_TO_GROW;
   const bool finalGrowth=meals==MEALS_TO_GROW;
   const float desired=finalGrowth?MAX_SCALE:BASE_SCALE+(GROWTH_CURVE_MAX-BASE_SCALE)*powf(progress,GROWTH_POWER);
   const float speedScale=shrinking?SHRINK_SPEED:(finalGrowth?finalGrowSpeed:GROW_SPEED);
   scale=approach(scale,desired,speedScale*dt);
   if(shrinking&&scale<=BASE_SCALE){
     shrinking=false;unconscious=true;fallAge=0.f;fallOriginX=x;
   }
   if(!shrinking&&meals==MEALS_TO_GROW&&scale>=MAX_SCALE&&shake==0){shake=SHAKE_SECONDS;say("*AAAH!*",1.2f);}
   foodTimer-=dt;if(foodTimer<=0){spawnFood();foodTimer=randf(FOOD_INTERVAL_MIN,FOOD_INTERVAL_MAX);}
   for(auto& f:food)if(f.active){f.y+=12.f*dt;if(!inside(f.x,f.y,5.f))f.active=false;}
   // Pick a pellet that can be approached head-first along a diagonal.
   // Never move backwards to correct an overshot mouth position.
   Food* target=nullptr;float best=1e9f;int chosen=dir;
   const bool canEat=!shrinking&&!unconscious&&shake<=0&&meals<MEALS_TO_GROW;
   if(canEat){
     for(auto& f:food)if(f.active)for(int d=-1;d<=1;d+=2){
       if(d!=dir&&turnTimer>0)continue;
       float goal=f.x-d*mouthOffset();
       float forward=(goal-x)*d;
       if(!inside(goal,f.y,12.f)||forward< -5.f)continue;
       if(d!=dir&&forward<4.f)continue;
       float score=fmaxf(0.f,forward)+1.3f*fabsf(f.y-mouthY())+(d!=dir?22.f:0.f);
       if(score<best){best=score;target=&f;chosen=d;}
     }
   }
   if(!unconscious){
   if(target&&chosen!=dir){dir=chosen;turnTimer=.65f;}
   // Reflect at the centre limits, not the body edges: oversize fish may clip.
   float speed=target?34.f:22.f;
   if(!inside(x+dir*speed*dt,y,24.f)){
     dir=-dir;turnTimer=.65f;target=nullptr;speed=22.f;
   }
   x+=dir*speed*dt;
   float goalY=target?target->y-(mouthY()-y):105.f+25.f*sinf(t*.65f);
   y=approach(y,goalY,speed*.68f*dt);clampFish();
   if(canEat){
     // The head is a capsule from the rendered mouth to the rendered eye.
     // Both food and fish are in gravity-aligned world coordinates.
     const float mx=mouthX(), my=mouthY();
     const float ex=x+bodyX(1);
     const float ey=y-scale*1.35f+1.5f*sinf(t*7.f+.3f);
     const float vx=ex-mx, vy=ey-my;
     const float len2=vx*vx+vy*vy;
     for(auto& f:food)if(f.active){
       const float u=fmaxf(0.f,fminf(1.f,((f.x-mx)*vx+(f.y-my)*vy)/fmaxf(len2,.0001f)));
       const float dx=f.x-(mx+u*vx), dy=f.y-(my+u*vy);
       // Taper toward the smaller eye glyph; include pellet radius.
       const float headRadius=3.5f*scale*(BODY_RATIO[0]+u*(BODY_RATIO[1]-BODY_RATIO[0]));
       const float reach=headRadius+3.5f*f.size;
       if(dx*dx+dy*dy<=reach*reach){
         f.active=false;
         // Keep stages 0–5; the sixth pellet targets stage 8 directly.
         meals=(meals==5)?MEALS_TO_GROW:meals+1;
         if(meals==MEALS_TO_GROW)finalGrowSpeed=(MAX_SCALE-scale)/FINAL_GROW_SECONDS;
         eatingText();
         break;
       }
     }
   }
   } else {
     // No active steering: drift like a leaf, with a gentle alternating tilt.
     fallAge+=dt;
     x=fallOriginX+FALL_SWAY*sinf(fallAge*FALL_OMEGA);
     y+=fminf(FALL_SPEED,8.f+FALL_ACCEL*fallAge)*dt;
     // Contact with a real screen edge in the direction of gravity.
     bool hit=false;float correction=0;
     for(int i=0;i<7;++i){
       float gx=x+bodyX(i),gy=y+bodyX(i)*fallTilt(),lo,hi;
       if(i==0)gy=mouthY();else if(i==1)gy-=scale*1.35f;
       float r=3.5f*scale*BODY_RATIO[i];
       if(slice(gx,r,lo,hi)&&gy>=hi){hit=true;correction=fmaxf(correction,gy-hi);}
     }
     float floorLo,floorHi;
     if(slice(x,8.f,floorLo,floorHi)&&y>=floorHi){hit=true;correction=fmaxf(correction,y-floorHi);}
     if(!inside(x,y,0.f)&&!hit){float sx,sy;screen(x,y,sx,sy);sx=fmaxf(1.f,fminf(239.f,sx));sy=fmaxf(1.f,fminf(239.f,sy));world(sx,sy,x,y);fallOriginX=x-FALL_SWAY*sinf(fallAge*FALL_OMEGA);}
     if(hit){y-=correction;unconscious=false;
       say("*phew...*",1.6f);
     }
   } // Pause active swimming and feeding while unconscious.
   breath+=dt;if(breath>=.85f){breath-=.85f;if(random(0,100)<BUBBLE_CHANCE)spawnBubble();}
   floorTimer-=dt;if(floorTimer<=0){spawnFloorBubble();floorTimer=randf(1.6f,3.f);}
   for(auto& b:bubbles)advanceBubble(b,dt);
   for(auto& b:floorBubbles)advanceBubble(b,dt);
   compose();
 }
 void snapshot() override {viewCount=liveCount;memcpy(view,live,viewCount*sizeof(Glyph));}
 void renderStrip(uint16_t* out,int y0) override {
   memset(out,0,LCD_W*STRIP*sizeof(uint16_t));
   for(int i=0;i<viewCount;++i){const Glyph& g=view[i];smoothglyph::drawRotated(out,y0,g.x,g.y,g.w,g.h,g.c,g.color,g.mirrorX,g.angle);
   }
 }
};
}
Animation* makeAquarium(){return new(std::nothrow) Aquarium;}

// Called once in setup(), before the display, worker, or first animation.
void aquariumIMUBegin(){
  imuOK=false; referenced=false; imuID=0;
  Serial.println("Boot IMU: SDA=32 SCL=33 address=0x68");
  if(!Wire.begin(32,33,100000)){imuStatus="Wire.begin failed";Serial.println(imuStatus);return;}
  Wire.setTimeOut(20);
  bool found=false;
  for(int i=0;i<5;++i){if(readIMU(0x75,&imuID,1)){found=true;break;}delay(50);}
  if(!found){imuStatus="WHO_AM_I read failed (check I2C)";Serial.println(imuStatus);return;}
  Serial.printf("Boot IMU WHO_AM_I=0x%02X\n",imuID);
  if(imuID!=0x68){imuStatus="unexpected WHO_AM_I";Serial.println(imuStatus);return;}
  if(!writeIMU(0x6B,1)||!writeIMU(0x1A,3)||!writeIMU(0x1C,0)||!writeIMU(0x1B,0)||!writeIMU(0x19,4)){imuStatus="register configuration failed";Serial.println(imuStatus);return;}
  imuOK=true;delay(100);
  float sumC[2]={0,0},sumS[2]={0,0},sumG[3]={0,0,0};int count=0;
  for(int i=0;i<32;++i){
    if(readMotion()&&accelNorm()>.75f&&accelNorm()<1.30f&&projection(0)>.25f&&projection(1)>.25f){
      for(int k=0;k<2;++k){sumC[k]+=cosf(accelRoll(k));sumS[k]+=sinf(accelRoll(k));}
      for(int j=0;j<3;++j)sumG[j]+=lastGyro[j];
      ++count;
    }delay(15);
  }
  referenced=count>=8&&hypotf(sumC[0],sumS[0])>=.95f*count&&hypotf(sumC[1],sumS[1])>=.95f*count;
  Serial.printf("Boot IMU a=(%.3f,%.3f,%.3f) g | valid=%d/32\n",lastAccel[0],lastAccel[1],lastAccel[2],count);
  if(referenced){
    for(int k=0;k<2;++k){reference[k]=atan2f(sumS[k],sumC[k]);fused[k]=0;motion[k]=0;}
    for(int j=0;j<3;++j)gyroBias[j]=sumG[j]/count;
    imuStatus="ready (accel + gyro)";
    Serial.printf("Boot IMU ready; refs=%.1f,%.1f deg | gyro bias=%.2f,%.2f,%.2f dps\n",reference[0]*57.29578f,reference[1]*57.29578f,gyroBias[0],gyroBias[1],gyroBias[2]);
  }else {imuStatus="sensor initialized, reference invalid";Serial.println(imuStatus);}
}

// Called only by the main loop, before dispatching the worker. No concurrent I2C.
bool aquariumIMUPoll(float& pitchDeg, float& rollDeg){
  static uint32_t previous=0;
  static bool sampled=false;
  if(!imuOK||!referenced)return false;
  uint32_t now=micros();
  float dt=sampled?fminf(.1f,(now-previous)*1e-6f):0.f;
  if(!readMotion()){sampled=false;return false;}
  fuseMotion(dt,!sampled);
  previous=now;sampled=true;
  pitchDeg=wrap(NAV_IMU_SIGN*fused[NAV_IMU_X_AXIS])*57.29578f;
  rollDeg=wrap(AQUARIUM_IMU_SIGN*fused[selectedAxis])*57.29578f;
  return projection(NAV_IMU_X_AXIS)>.12f && projection(selectedAxis)>.12f;
}

bool aquariumIMUReady(){return imuOK&&referenced;}

// Bias-corrected short-term yaw rate, sampled by aquariumIMUPoll on loop owner.
float aquariumIMUYawRate(){return lastGyro[vertical()]-gyroBias[vertical()];}
