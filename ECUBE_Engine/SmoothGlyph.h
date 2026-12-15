#pragma once
#include "Animation.h"
#include <math.h>
#include "SmoothGlyphData.h"
namespace smoothglyph {
inline int coverage(const uint8_t* src,int index){
  uint8_t b=pgm_read_byte(src+(index>>1));return index&1?b&15:b>>4;
}
inline uint16_t blend(uint16_t bg,uint16_t fg,int a){
  if(a==15)return fg;if(!a)return bg;
  int inv=15-a;
  int r=(((fg>>11)*a+(bg>>11)*inv)+7)/15;
  int g=((((fg>>5)&63)*a+((bg>>5)&63)*inv)+7)/15;
  int b=(((fg&31)*a+(bg&31)*inv)+7)/15;
  return uint16_t((r<<11)|(g<<5)|b);
}
// Draw a scalable coverage glyph directly into the current strip. No framebuffer.
inline void draw(uint16_t* out,int stripY,int x,int y,int w,int h,uint8_t c,uint16_t color,bool mirrorX=false){
  if(c<33||c>126||w<=0||h<=0||x>=LCD_W||x+w<=0||y>=stripY+STRIP||y+h<=stripY)return;
  int level=0,sw=5,sh=7;
  // Select the closest prefiltered resolution, favoring the smaller axis for anisotropic glyphs.
  while(level<3 && w>sw && h>sh){++level;sw*=2;sh*=2;}
  const uint8_t* src=level==0?glyphLevel0:level==1?glyphLevel1:level==2?glyphLevel2:glyphLevel3;
  src+=(c-32)*((sw*sh+1)/2);
  int left=x<0?0:x,right=x+w>LCD_W?LCD_W:x+w;
  int top=y<stripY?stripY:y,bottom=y+h>stripY+STRIP?stripY+STRIP:y+h;
  // 8-bit fixed point bilinear coverage interpolation; exact samples at native size.
  int sxStep=(sw*256)/w;
  for(int py=top;py<bottom;++py){
    int fy=((2*(py-y)+1)*sh*128)/h-128;
    if(fy<0)fy=0;if(fy>(sh-1)*256)fy=(sh-1)*256;
    int iy=fy>>8,wy=fy&255,iy1=iy+1<sh?iy+1:iy;
    int fx=((2*(left-x)+1)*sw*128)/w-128;
    for(int px=left;px<right;++px,fx+=sxStep){
      // Use the exact unmirrored destination sample at the reflected column.
      int sample=mirrorX?((2*(w-1-(px-x))+1)*sw*128)/w-128:fx;
      int q=sample<0?0:sample>(sw-1)*256?(sw-1)*256:sample;
      int ix=q>>8,wx=q&255,ix1=ix+1<sw?ix+1:ix;
      int a0=coverage(src,iy*sw+ix)*(256-wx)+coverage(src,iy*sw+ix1)*wx;
      int a1=coverage(src,iy1*sw+ix)*(256-wx)+coverage(src,iy1*sw+ix1)*wx;
      int a=(a0*(256-wy)+a1*wy+32768)>>16;
      if(a){uint16_t& dst=out[(py-stripY)*LCD_W+px];dst=blend(dst,color,a);}
    }
  }
}
// Inverse-map the rotated glyph directly into the strip, keeping 4-bit coverage.
inline void drawRotated(uint16_t* out,int stripY,int x,int y,int w,int h,uint8_t c,uint16_t color,bool mirrorX,float angle){
  if(fabsf(angle)<.002f){draw(out,stripY,x,y,w,h,c,color,mirrorX);return;}
  if(c<33||c>126||w<=0||h<=0)return;
  float co=cosf(angle),si=sinf(angle),cx=x+w*.5f,cy=y+h*.5f;
  float ex=(fabsf(co)*w+fabsf(si)*h)*.5f,ey=(fabsf(si)*w+fabsf(co)*h)*.5f;
  int l=int(fmaxf(0,floorf(cx-ex))),r=int(fminf(LCD_W,ceilf(cx+ex)));
  int top=int(fmaxf(stripY,floorf(cy-ey))),bottom=int(fminf(stripY+STRIP,ceilf(cy+ey)));
  if(l>=r||top>=bottom)return;
  int level=0,sw=5,sh=7;while(level<3&&w>sw&&h>sh){++level;sw*=2;sh*=2;}
  const uint8_t* src=level==0?glyphLevel0:level==1?glyphLevel1:level==2?glyphLevel2:glyphLevel3;
  src+=(c-32)*((sw*sh+1)/2);
  for(int py=top;py<bottom;++py){
    float dx=l+.5f-cx,dy=py+.5f-cy;
    float u=co*dx+si*dy+w*.5f,v=-si*dx+co*dy+h*.5f;
    for(int px=l;px<r;++px,u+=co,v-=si){
      if(u<0||u>=w||v<0||v>=h)continue;
      float fx=(mirrorX?w-u:u)*sw/w-.5f,fy=v*sh/h-.5f;
      int qx=int(fmaxf(0,fminf((sw-1)*256,fx*256))),qy=int(fmaxf(0,fminf((sh-1)*256,fy*256)));
      int ix=qx>>8,iy=qy>>8,wx=qx&255,wy=qy&255,ix1=ix+1<sw?ix+1:ix,iy1=iy+1<sh?iy+1:iy;
      int a0=coverage(src,iy*sw+ix)*(256-wx)+coverage(src,iy*sw+ix1)*wx;
      int a1=coverage(src,iy1*sw+ix)*(256-wx)+coverage(src,iy1*sw+ix1)*wx;
      int a=(a0*(256-wy)+a1*wy+32768)>>16;
      if(a){uint16_t& dst=out[(py-stripY)*LCD_W+px];dst=blend(dst,color,a);}
    }
  }
}
}
