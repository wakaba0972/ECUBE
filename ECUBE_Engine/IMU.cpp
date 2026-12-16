#include "Animation.h"
#include "SmoothGlyph.h"
#include "Config.h"
#include <Wire.h>
#include <math.h>
#include <string.h>
namespace {
constexpr float TAU=6.28318530718f;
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
}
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
