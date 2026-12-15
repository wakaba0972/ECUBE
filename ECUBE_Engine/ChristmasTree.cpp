#include "Animation.h"
#include "SmoothGlyph.h"
#include <cmath>
#include <cstring>

namespace {
constexpr int Columns=40, Rows=30, CellWidth=6, CellHeight=8;
constexpr int TreeCenter=19, TreeTop=6, TreeBase=22, Ground=28;
constexpr float Turn=6.2831853f;
constexpr uint8_t BranchRadius[]={0,1,2,4,2,3,5,7,4,5,7,10,6,8,10,12,14};
static_assert(sizeof(BranchRadius)==TreeBase-TreeTop+1,"Branch profile mismatch");

struct Cell { uint8_t glyph; uint16_t color; };
struct Snowflake { float x,y,speed,phase; };
struct SnowMark { int16_t x,y; };
struct Ornament { uint8_t row; float phase; bool bell; uint16_t color; };
constexpr Ornament Ornaments[]={
  {9,0.3f,false,0xfd46}, {11,1.2f,true,0xfda5}, {12,4.2f,false,0xf9ab},
  {13,5.4f,false,0xa67f}, {15,0.2f,true,0xfd46}, {15,2.6f,false,0xf9ab},
  {16,3.5f,false,0x675f}, {17,1.4f,false,0xfcac}, {18,4.8f,true,0xfda5},
  {19,0.6f,false,0xfcac}, {20,2.4f,true,0xfd46}, {21,3.7f,false,0xf9ab},
  {21,5.7f,false,0xa67f}, {22,1.6f,true,0xfd46}
};
struct Gift { uint8_t column,row; float start; uint16_t wrap,ribbon; };
constexpr Gift Gifts[]={
  {9,27,6.0f,0xdaaa,0xff0e}, {29,27,6.4f,0x5cbf,0xbfff},
  {14,28,6.9f,0xaf11,0xff4e}, {24,28,7.3f,0xd25e,0xff0e}
};

uint16_t tinted(uint16_t color,int percent){
  const int r=((color>>11)*percent+50)/100;
  const int g=(((color>>5)&63)*percent+50)/100;
  const int b=((color&31)*percent+50)/100;
  return uint16_t((r<<11)|(g<<5)|b);
}

class ChristmasTree final : public Animation {
  static constexpr int SnowCount=46, DistantSnow=32;
  Cell live[Rows][Columns]{}, view[Rows][Columns]{};
  Snowflake snow[SnowCount]{};
  SnowMark viewSnow[SnowCount]{};
  float age=0, rotation=0;

  void put(int x,int y,char glyph,uint16_t color){
    if(x>=0 && x<Columns && y>=0 && y<Rows)live[y][x]={uint8_t(glyph),color};
  }

  float branchGrowth(int row) const {
    // Open the lowest branches first and work upward to the tip.
    const float start=0.55f+(TreeBase-row)*0.28f;
    return fminf(1.f,fmaxf(0.f,(age-start)/0.85f));
  }

  void drawGround(){
    for(int x=1;x<Columns-1;++x){
      if(x%6!=0)put(x,29,x%4==1?'_':'.',rgb(44,79,109));
      if(x%7==2)put(x,28,'.',rgb(66,105,131));
    }
  }

  void drawTree(){
    for(int row=27;row>=23;--row){
      if(age<(27-row)*0.12f)continue;
      put(TreeCenter,row,'|',rgb(165,101,60));
      if(row>=25)put(TreeCenter+1,row,'|',rgb(101,60,41));
    }
    for(int row=TreeBase;row>=TreeTop;--row){
      const float growth=branchGrowth(row);
      if(growth<=0)continue;
      const int fullRadius=BranchRadius[row-TreeTop];
      const int radius=int(fullRadius*growth+0.5f);
      for(int x=-radius;x<=radius;++x){
        const float edge=radius?float(x)/radius:0.f;
        const float angle=asinf(edge)+rotation;
        const float grain=sinf(angle*5.f+row*1.85f);
        const float front=1.f-edge*edge;
        const int light=int(15*front+10*grain+18*growth);
        char glyph=grain>.32f?'*':grain<-.36f?'+':':';
        if(radius && x==-radius)glyph='/';
        if(radius && x==radius)glyph='\\';
        put(TreeCenter+x,row,glyph,rgb(14+light/3,65+light*3,49+light));
        // Wrap intermittent golden lights around the turning branches.
        const float garland=sinf(angle+row*.66f);
        if(age>6.1f && front>0.17f && fabsf(garland)<.16f && (x+row)%2==0){
          put(TreeCenter+x,row,'.',rgb(247,173,67));
        }
      }
    }
  }

  void drawOrnaments(){
    for(const Ornament& ornament:Ornaments){
      const float growth=branchGrowth(ornament.row);
      if(growth<.85f || age<2.15f+ornament.phase*.49f)continue;
      const float angle=rotation+ornament.phase;
      const float front=cosf(angle);
      if(front<.04f)continue;
      const int radius=BranchRadius[ornament.row-TreeTop];
      const int x=TreeCenter+int(lroundf(radius*.92f*sinf(angle)));
      const int row=ornament.row;
      const uint16_t color=tinted(ornament.color,62+int(30*front+8*sinf(angle*3.f)*front));
      if(ornament.bell){
        const float swing=sinf(rotation*6.f+ornament.phase);
        put(x,row-1,'o',tinted(color,62));
        put(x-1,row,'/',color);
        put(x,row,'A',color);
        put(x+1,row,'\\',color);
        put(x+(swing>.45f)-(swing<-.45f),row+1,'o',rgb(255,225,124));
      }else{
        put(x,row,front>.45f?'@':'o',color);
      }
    }
  }

  void drawGifts(){
    for(const Gift& gift:Gifts){
      if(age<gift.start)continue;
      const float opening=fminf(1.f,(age-gift.start)/.72f);
      const float angle=rotation*2.f+gift.column*.22f;
      const int x=gift.column;
      const int row=gift.row-int(10.f*opening*(1.f-opening));
      const int halfWidth=opening>.55f && fabsf(cosf(angle))>.48f?2:1;
      const uint16_t wrap=tinted(gift.wrap,63+int(37*fabsf(cosf(angle))));
      put(x,row-2,'&',gift.ribbon);
      for(int offset=-halfWidth;offset<=halfWidth;++offset){
        put(x+offset,row-1,offset?'=':'+',offset?wrap:gift.ribbon);
        const char edge=offset<0?'[':']';
        put(x+offset,row,offset==0?'|':abs(offset)==halfWidth?edge:'#',offset?wrap:gift.ribbon);
      }
    }
  }

  void drawStar(){
    if(age<5.85f)return;
    const int shine=78+int(19*sinf(rotation*5.f));
    const uint16_t gold=tinted(rgb(255,231,137),shine);
    put(TreeCenter,4,'*',gold);
    put(TreeCenter,3,'|',tinted(gold,58));
    put(TreeCenter,5,'|',tinted(gold,58));
    put(TreeCenter-1,4,'-',tinted(gold,58));
    put(TreeCenter+1,4,'-',tinted(gold,58));
    if(shine>91){
      put(TreeCenter-2,3,'.',gold);
      put(TreeCenter+2,5,'.',gold);
    }
  }

  void compose(){
    memset(live,0,sizeof(live));
    drawGround();
    drawTree();
    drawOrnaments();
    drawGifts();
    drawStar();
  }

  void drawSnow(uint16_t* out,int y,int first,int last) const {
    for(int i=first;i<last;++i){
      const SnowMark& mark=viewSnow[i];
      const bool near=i>=DistantSnow;
      const bool crystal=near && i%3==0;
      const int w=crystal?6:4, h=crystal?8:5;
      const char glyph=crystal?'*':near?'+':'.';
      const uint16_t color=near?rgb(166,210,237):rgb(82,126,159);
      smoothglyph::draw(out,y,LCD_W-w-mark.x,mark.y,w,h,glyph,color,true);
    }
  }

public:
  bool begin() override {
    age=rotation=0;
    for(int i=0;i<SnowCount;++i){
      const float speed=i<DistantSnow?10.f+i%7:21.f+i%9;
      snow[i]={float((i*79+17)%LCD_W),float((i*61+9)%LCD_H),speed,i*.77f};
    }
    compose();
    return true;
  }

  void update(float dt) override {
    age=fminf(12.f,age+dt);
    rotation+=.62f*dt;
    if(rotation>=Turn)rotation-=Turn;
    for(Snowflake& flake:snow){
      flake.x+=(6.f+9.f*sinf(rotation+flake.phase))*dt;
      flake.y+=flake.speed*dt;
      if(flake.y>=LCD_H)flake.y-=LCD_H+8;
      if(flake.x>=LCD_W)flake.x-=LCD_W+8;
      if(flake.x<-8)flake.x+=LCD_W+8;
    }
    compose();
  }

  void snapshot() override {
    memcpy(view,live,sizeof(view));
    for(int i=0;i<SnowCount;++i)viewSnow[i]={int16_t(snow[i].x),int16_t(snow[i].y)};
  }

  void renderStrip(uint16_t* out,int y) override {
    memset(out,0,LCD_W*STRIP*sizeof(uint16_t));
    drawSnow(out,y,0,DistantSnow);
    for(int row=y/CellHeight;row<Rows && row*CellHeight<y+STRIP;++row){
      for(int column=0;column<Columns;++column){
        const Cell& cell=view[row][column];
        if(cell.glyph){
          const int x=LCD_W-1-5-column*CellWidth;
          smoothglyph::draw(out,y,x,row*CellHeight,5,7,cell.glyph,cell.color,true);
        }
      }
    }
    drawSnow(out,y,DistantSnow,SnowCount);
  }
};
}

Animation* makeChristmasTree(){return new(std::nothrow) ChristmasTree;}
