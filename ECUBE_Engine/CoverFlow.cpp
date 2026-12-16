#include "CoverFlow.h"
#include "Version.h"
#include "Settings.h"
#include "SmoothGlyph.h"
#include <string.h>
namespace {
const char* const names[]={"Rain","Cyber Aquarium","Christmas","Snow Globe","Santa Sleigh","Puppy","Snowman","Ice Crystal","WiFi Settings"};
// 16 x 14 miniature pixel illustrations. Stored as constant data, no image buffer.
const char* const art[9][14]={
 {"  g    G    g   ","  G g  g  g G   ","g g G  G  G g g ","G G g  g  g G G ","g w G  W  G w g ","G   w  G  w   G ","w g    w    g w ","  G g     g G   ","  w G  g  G w   ","g   g  G  g   g ","G   w  g  w   G ","w      G      w ","   g   w   g    ","   w       w    "},
 {"             b  ","   b       b    ","          b     ","     cccc       ","   cccccc   c   ","  cwcccccc cc   ","  ckccccccccc   ","   ccccccc cc   ","     cccc   c   "," g          g   ","  g        gg   "," gg   g     g   ","  g  gg    gg   ","ssssssssssssssss"},
 {"       y        ","      yyy       ","       y        ","      gGg       ","     gGgGg      ","    gGrGgGg     ","     gGgGg      ","   gGgGyGgGg    ","  gGgGgGgGrGg   ","    gGgGgGg     "," gGgGrGgGgGgGg  ","gGgGgGgGyGgGgGg ","    ryyttbb     ","    rrrttbbb    "},
 {"     bbbbb      ","   bb     bb    ","  b   w     b   "," b       w   b  "," b  w   rr   b  ","b      rrrr   b ","b  g  rrrrrr  b ","b ggg  tyt  w b ","b  g   ttt    b "," bwwwwwwwwwwwb  ","  bwwwwwwwwwb   ","   bbbbbbbbb    ","   ttttttttt    ","  ttttttttttt   "},
 {" w         y    ","          yyy   ","    w      y    ","  rr        t t "," rrrr       ttt ","  ww       tttt ","  kr  rr  ttttt "," rrrrrrry  t t  ","rrrrrrrrrytt t  "," rrrrrrrr       ","  y    y        "," yyyyyyyyy      ","    w        w  "," w              "},
 {"                ","   kk      kk   ","   kkk ww kkk   ","  kkkk ww kkkk  ","  kkkwwwwwwkkk  ","  kkwkwwwwkwkk  ","   kwwwwwwwwk   ","    wwwkkwww    ","     wwwrww     ","    rrrrrrrr    ","    kwwyywwk    ","   kkwwwwwwkk   ","   kww ww wwk   ","                "},
 {"   w         w  ","      kkkk      ","      kkkk      ","     kkkkkk     ","     wwwwww     ","     wkwkww     ","     wwwyww     ","     rrrrrr     ","  t wwwwwwww t  ","   twwwkwwwwt   ","    wwwwwwww    ","   wwwwwwwwww   ","   wwwwkwwwww   ","wwwwwwwwwwwwwwww"},
 {"       w        ","    b  c  b     ","     c c c      "," b    ccc    b  ","  cb   c   bc   ","   ccb c bcc    ","     cwcwc      ","  cccccwcccccc  ","     cwcwc      ","   ccb c bcc    ","  cb   c   bc   "," b    ccc    b  ","     c c c      ","       w        "},
 {"                ","    cccccccc    ","  cc        cc  "," c            c ","c   bbbbbbbb   c", "   bb      bb   ","  b          b  ","      cccc      ","     c    c     ","                ","       ww       ","       ww       ","                ","                "}
};
const char* const shortNames[]={"RAIN","AQUARIUM","TREE","GLOBE","SLEIGH","PUPPY","SNOWMAN","ICE CRYSTAL","WIFI"};
uint16_t ink(char c){switch(c){case 'g':return rgb(45,150,95);case 'G':return rgb(105,240,145);case 'W':case 'w':return rgb(235,246,255);case 'b':return rgb(95,165,235);case 'c':return rgb(75,215,230);case 'k':return rgb(8,18,28);case 's':return rgb(100,130,120);case 'y':return rgb(255,210,85);case 'r':return rgb(235,75,88);case 't':return rgb(158,105,69);default:return 0;}}
const uint16_t colors[]={rgb(68,180,125),rgb(80,180,240),rgb(110,210,130),rgb(160,210,255),rgb(245,120,105),rgb(255,170,145),rgb(170,220,255),rgb(85,190,255),rgb(190,180,250)};
void rect(uint16_t* out,int y,int l,int t,int r,int b,uint16_t c){for(int py=max(t,y);py<min(b,y+STRIP);++py)for(int x=max(0,l);x<min(LCD_W,r);++x)out[(py-y)*LCD_W+LCD_W-1-x]=c;}
void text(uint16_t* out,int y,int center,int top,const char* s,int w,int h,uint16_t c){int n=strlen(s),left=center-(n*(w+1)-1)/2;for(int i=0;i<n;++i)smoothglyph::draw(out,y,LCD_W-left-w-i*(w+1),top,w,h,s[i],c,true);}
void card(uint16_t* out,int y,int id,float d,float zoom=0){
 float a=fabsf(d);if(a>2.5f)return;
 // Even at a half-step, adjacent widths sum to less than twice the spacing.
 int cx=int(120+88*d),w=int(100/(1+.72f*a)),h=int(126/(1+.28f*a));
 if(zoom>0){cx=120;w=int(w+(240-w)*zoom);h=int(h+(240-h)*zoom);}
 int l=cx-w/2,r=l+w,cy=int(103+17*zoom),top=cy-h/2;
 int skew=int(9*fminf(a,1.f))*(d<0?-1:1);uint16_t edge=colors[id];
 for(int x=max(0,l);x<min(240,r);++x){int slope=skew*(2*(x-l)-w)/w;int t=top+slope,b=top+h-slope;for(int py=max(y,t);py<min(y+STRIP,b);++py){bool border=x==l||x==r-1||py==t||py==b-1;out[(py-y)*240+239-x]=border?edge:rgb(10+id*2,17+id*2,26+id*3);}}
 int scale=max(1,min((w-10)/16,(h-30)/14));
 int left=cx-8*scale,artTop=cy-7*scale-7;
 for(int j=0;j<14;++j){if(artTop+(j+1)*scale<=y||artTop+j*scale>=y+STRIP)continue;
  const char* row=art[id][j];for(int i=0;row[i]&&i<16;++i){uint16_t color=ink(row[i]);if(color)rect(out,y,left+i*scale,artTop+j*scale,left+(i+1)*scale,artTop+(j+1)*scale,color);}}
 int labelW=max(3,min(8,(w-8)/int(strlen(shortNames[id]))-1));
 text(out,y,cx,cy+7*scale+1,shortNames[id],labelW,max(6,labelW+2),edge);
}
}
void CoverFlow::choose(int id,int delta){ids[2]=id;for(int i=1;i>=0;--i)ids[i]=settingsNext(ids[i+1],-1);for(int i=3;i<5;++i)ids[i]=settingsNext(ids[i-1],1);offset=delta?float(delta):0;zoom=0;}
void CoverFlow::update(float dt){offset*=expf(-dt*12);if(fabsf(offset)<.005f)offset=0;}
void CoverFlow::renderStrip(uint16_t* out,int y){
 memset(out,0,LCD_W*STRIP*sizeof(uint16_t));
 int order[5]={0,1,2,3,4};
 for(int i=0;i<5;++i)for(int j=i+1;j<5;++j)
  if(fabsf(order[i]-2+offset)<fabsf(order[j]-2+offset)){int t=order[i];order[i]=order[j];order[j]=t;}
 for(int k:order)if(zoom==0||k!=2)card(out,y,ids[k],k-2+offset);
 text(out,y,120,12,"ECUBE / APPS",9,14,rgb(145,165,190));
 text(out,y,120,178,names[ids[2]],min(10,224/int(strlen(names[ids[2]]))-1),16,rgb(235,240,250));
 int dotId=settingsFirstApp(); // follow configured order, starting at first configured position
 for(int i=0;i<SCENE_COUNT+1;++i,dotId=settingsNext(dotId,1))
  rect(out,y,120-(SCENE_COUNT+1)*4+2+i*8,200,120-(SCENE_COUNT+1)*4+6+i*8,204,dotId==ids[2]?rgb(220,230,245):rgb(55,70,90));
 text(out,y,120,218,"v" ECUBE_VERSION,7,10,rgb(130,145,165));
 if(zoom>0){
  const int alpha=int(15*zoom+.5f);
  for(int i=0;i<LCD_W*STRIP;++i)out[i]=smoothglyph::blend(out[i],0,alpha);
  card(out,y,ids[2],0,zoom);
 }
}
