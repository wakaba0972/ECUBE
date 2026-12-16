local label={'M','E','R','R','Y',' ','C','H','R','I','S','T','M','A','S'}
local t,orbit=0,.65;local flakes,glass;local baseGroup,landGroup,houseGroup,treeA,treeB,treeC,snowmanGroup,giftGroup;local tau=2*math.pi
local function ease(x)x=math.max(0,math.min(1,x));return x*x*(3-2*x)end
local function tree(x,z,s,decorated)
 if s<=0 then return end
 for k=0,2 do local r=(.65-k*.14)*s;engine.frustum(x,-1.7+(.2+k*.43)*s,z,r,.02,.85*s,24,'#',25,210,86);engine.frustum(x,-1.68+(.2+k*.43)*s,z,r,r*.82,.07*s,24,'*',170,225,245)end
 engine.frustum(x,-1.7,z,.09*s,.08*s,.34*s,24,'|',145,85,32)
 if decorated then for j=0,35 do local k=j//12;local a=tau*((j*7)%24)/24;local u=.18+.55*(j%12)/11;local r=(.65-k*.14)*(1-u)*s+.025;engine.biased_point(x+r*math.cos(a),-1.7+(.20+k*.43+.85*u)*s,z+r*math.sin(a),5,j%3==0 and '*' or 'o',j%3==2 and 75 or 255,j%3==0 and 215 or j%3==1 and 45 or 170,j%3==2 and 255 or j%3==1 and 70 or 25)end end
 engine.biased_point(x,-1.7+1.98*s,z,10,'*',255,235,80)
end
local function base(b) engine.frustum(0,-2.7,0,2.45*b,2.34*b,.13*b,24,'=',255,188,45);engine.frustum(0,-2.57,0,2.34*b,2.08*b,.6*b,24,'#',179,25,53);engine.frustum(0,-1.97,0,2.10*b,2.06*b,.12*b,24,'=',255,189,48) end
local function landShape(land) engine.frustum(0,-1.85,0,2*land,2*land,.15,24,'.',225,245,255) end
local function cottage(s) local x,z,y=-.55,0,-1.7;local w,h,d=1.55*s,.92*s,1.12*s;engine.box(x,y+h/2,z,w,h,d,'=',174,82,42);local l,r=x-w*.57,x+w*.57;local n,f=-d*.58,d*.58;local top=y+h+.66*s;engine.triangle(l,y+h,n,r,y+h,n,x,top,n,'#',190,220,240);engine.triangle(l,y+h,f,r,y+h,f,x,top,f,'#',190,220,240);for _,xx in ipairs({l,r})do engine.triangle(xx,y+h,n,xx,y+h,f,x,top,n,'#',225,245,255);engine.triangle(xx,y+h,f,x,top,f,x,top,n,'#',225,245,255)end;engine.box(x+.37*s,y+h+.4*s,.22*s,.23*s,.64*s,.24*s,'#',170,66,48);for _,zz in ipairs({n,f})do for k=-1,1,2 do engine.box(x+k*.42*s,y+.47*s,zz,.23*s,.25*s,.025,'+',255,190,40)end end end
local function smoke(s) local x,z,y=-.55,0,-1.7;local h=.92*s;for i=1,5 do local u=(t*.3+i*.2)%1;engine.point(x+.37*s+.17*u*math.sin(t+u*3),y+h+.78*s+.65*u,.22*s,'~',170,190,210)end end
local function snowman(s) engine.sphere(.72,-1.7+.27*s,-1.3,.27*s,.27*s,.27*s,'@',245,250,255,24,8);engine.sphere(.72,-1.7+.65*s,-1.3,.21*s,.21*s,.21*s,'@',245,250,255,24,8);engine.frustum(.72,-1.7+.8*s,-1.3,.26*s,.26*s,.055*s,12,'=',60,80,115);engine.frustum(.72,-1.7+.855*s,-1.3,.16*s,.15*s,.18*s,12,'#',45,55,85);engine.frustum(.72,-1.7+.43*s,-1.3,.24*s,.22*s,.10*s,24,'=',255,32,50);engine.biased_point(.72,-1.7+.64*s,-1.3-.23*s,7,'>',255,120,25);for k=-1,1,2 do engine.biased_point(.72+k*.075*s,-1.7+.71*s,-1.3-.195*s,8,'.',12,22,35)end end
local function presents(gift) engine.box(1.20,-1.70+.16*gift,.65,.39*gift,.32*gift,.40*gift,'#',240,35,65);engine.box(.72,-1.70+.14*gift,.86,.32*gift,.28*gift,.32*gift,'#',20,190,120);engine.box(1.20,-1.70+.33*gift,.65,.09*gift,.025,.42*gift,'+',255,220,60);engine.box(.72,-1.70+.29*gift,.86,.08*gift,.025,.34*gift,'+',255,220,60) end
local function prepareSnow()
 flakes=engine.buffer(96*5)
 glass=engine.stamp_new(241);for i=0,240 do local a=tau*i/240;local x,y=math.cos(a),math.sin(a);if y<.77 then engine.stamp_set(glass,i+1,math.floor(40+30.57*x),math.floor(30+22.93*y),1,1,6000,math.abs(x)<.35 and "_" or math.abs(y)<.35 and "|" or x*y>0 and "/" or '\\',x<-.3 and y<0 and 170 or 75,x<-.3 and y<0 and 224 or 99,x<-.3 and y<0 and 255 or 112)end end
 for i=1,96 do local a=math.random()*tau;local r=2.35*math.sqrt(math.random());local j=(i-1)*5;local x,z=r*math.cos(a),r*math.sin(a);flakes[j+1]=x;flakes[j+2]=z;flakes[j+3]=math.random()*3.7-1.7;flakes[j+4]=.32+math.random()*.42;flakes[j+5]=math.sqrt(math.max(0,2.45^2-x*x-z*z)) end end
function init()
 prepareSnow()
 baseGroup=engine.group_record(3,function()base(1)end);landGroup=engine.group_record(1,function()landShape(1)end)
 houseGroup=engine.group_record(16,function()cottage(1)end)
 treeA=engine.group_record(44,function()tree(1.1,-.45,.94,true)end)
 treeB=engine.group_record(8,function()tree(-1.3,.92,.65)end);treeC=engine.group_record(8,function()tree(.35,1.4,.62)end)
 snowmanGroup=engine.group_record(8,function()snowman(1)end);giftGroup=engine.group_record(4,function()presents(1)end)
end
local function retained(g)engine.group_draw(g,0,0,0,0,0,0,1)end
function update(dt)
 t=t+dt;orbit=(orbit+dt*.22)%tau;engine.camera(orbit,.148,12,405,0);engine.light(.35,.84,-.41,.70)
 local b=ease(t/1.7);if b>=1 then retained(baseGroup)elseif b>0 then base(b)end
 local land=ease((t-2)/1.8);if land>=1 then retained(landGroup)elseif land>0 then landShape(land)end
 local s=ease((t-3.5)/3);if s>=1 then retained(houseGroup)elseif s>0 then cottage(s)end;if s>0 then smoke(s)end
 s=ease((t-4.5)/3.3);if s>=1 then retained(treeA)else tree(1.1,-.45,.94*s,true)end
 s=ease((t-5)/2.8);if s>=1 then retained(treeB)else tree(-1.3,.92,.65*s)end
 s=ease((t-5.5)/2.8);if s>=1 then retained(treeC)else tree(.35,1.4,.62*s)end
 s=ease((t-7)/2);if s>=1 then retained(snowmanGroup)elseif s>0 then snowman(s)end
 engine.fall_draw(flakes,96,dt,-1.7,math.floor(96*ease((t-2.5)/5)),7,'.','*',202,229,255)
 local gift=ease((t-8)/2);if gift>=1 then retained(giftGroup)elseif gift>0 then presents(gift)end
 local g=ease((t-1)/2);engine.stamp_draw(glass,0,0,math.floor(240*g)+1)
 for j=0,10 do if g>0 then local a=3.60+j*.075;engine.pixel(math.floor(40+25.4*math.cos(a)),math.floor(30+19*math.sin(a)),6100,j%3==0 and '+' or '.',math.floor(175*g),math.floor(232*g),math.floor(255*g))end end
 if b>.95 then for i,c in ipairs(label)do engine.pixel(31+i,49,6500,c,255,221,120)end end
end
