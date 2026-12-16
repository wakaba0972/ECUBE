-- World-space gravity; Lua owns the fish, feed, breathing, and reactions.
local tau=2*math.pi
local ratios={1.25,.85,1,1.08,1,1.15,1.10};local gaps={1,1,-1.25,-1.25,1,1};local offsets={}
local x,y,t,s,dir,meals,shake,finalRate=120,105,0,2,-1,0,0,0
local timer,breath,floorTimer,turn=1.5,0,.8,0
local falling,shrinking,fallAge,origin=false,false,0,120
local angle,cs,sn=0,1,0;local food,bubbles={},{};local msg
local words={{'n','o','m'},{'y','u','m'},{'m','u','n','c','h'},{'c','h','o','m','p'},{'g','u','l','p'},{'m','m','m'},{'b','u','r','p'},{'h','i','c'},{'o','o','f'},{'A','A','A','H','!'},{'p','o','p','!'},{'p','h','e','w','.','.','.'}}
local function clamp(v,a,b)return math.max(a,math.min(v,b))end
local function rand(a,b)return a+(b-a)*math.random()end
local function approach(a,b,d)return a+clamp(b-a,-d,d)end
local function screen(px,py)local dx,dy=px-120,py-120;return 120+cs*dx-sn*dy,120+sn*dx+cs*dy end
local function world(px,py)local dx,dy=px-120,py-120;return 120+cs*dx+sn*dy,120-sn*dx+cs*dy end
local function inside(px,py,m)local a,b=screen(px,py);return a>=m and a<=240-m and b>=m and b<=240-m end
local function slice(px,m)local lo,hi=-1000,1000;local u=px-120;local limit=120-m;for i=1,2 do local a,b=i==1 and -sn or cs,i==1 and cs*u or sn*u;if math.abs(a)<.0001 then if math.abs(b)>limit then return nil end else local q,r=(-limit-b)/a+120,(limit-b)/a+120;lo=math.max(lo,math.min(q,r));hi=math.min(hi,math.max(q,r))end end;if lo<=hi then return lo,hi end end
local function bodyX(i)return -dir*offsets[i]*s end
local function fallTilt()return falling and .23*math.sin(fallAge*4.5)or 0 end
local function mouthY()return y+s*.55+2*math.sin(t*7+.6)+(shake>0 and 1.5*math.min(1,shake/.25)*math.sin(t*47)or 0)+bodyX(1)*fallTilt()end
local function glyph(px,py,g,r,gr,b,scale,v,mirror,fixed)
 if not fixed then px,py=screen(px,py)end;local w,h=math.max(1,math.floor(5*scale+.5)),math.max(1,math.floor(7*(v or scale)+.5));engine.glyph(px-w/2,py-h/2,w,h,g,r,gr,b,mirror or false,angle)
end
local function say(word,life)local cx,cy=screen(x+bodyX(1)+dir*8,mouthY()-s*3.8-13);local pad=math.min(90,(#word-1)*5+20);cx,cy=world(clamp(cx,pad,240-pad),clamp(cy,pad,240-pad));msg={word=word,x=cx,y=cy,age=0,life=life or 1.4}end
local function spawnBubble(floor)
 local n=0;for _,b in ipairs(bubbles)do if b.floor==floor then n=n+1 end end;if n>=(floor and 5 or 6)then return end
 local px,py,sz,v;if floor then px=rand(30,210);local _,hi=slice(px,0);if not hi then return end;py=hi-2;sz=rand(1.15,1.85);v=rand(17,28)else px=x+bodyX(1);sz=s*ratios[2]*rand(.65,.80);py=mouthY()-3.5*sz;v=rand(13,24)end
 bubbles[#bubbles+1]={x=px,y=py,s=sz,v=v,phase=rand(0,tau),age=0,floor=floor,g=math.random(1,3)==1 and 'O' or 'o'}
end
function init()local total,pos=0,0;for i=1,7 do total=total+5*ratios[i]+(gaps[i]or 0)end;for i=1,7 do offsets[i]=pos+2.5*ratios[i]-total/2;pos=pos+5*ratios[i]+(gaps[i]or 0)end end
function update(dt)
 t=(t+dt)%(tau*100);local goal=engine.tilt()*math.pi/180;local oldC,oldS=cs,sn;angle=angle+((goal-angle+math.pi)%tau-math.pi)*(1-math.exp(-dt/.035));cs,sn=math.cos(angle),math.sin(angle)
 local function rebase(px,py)local a,b=px-120,py-120;return world(120+oldC*a-oldS*b,120+oldS*a+oldC*b)end
 x,y=rebase(x,y);for _,f in ipairs(food)do f.x,f.y=rebase(f.x,f.y)end;for _,b in ipairs(bubbles)do b.x,b.y=rebase(b.x,b.y)end;if msg then msg.x,msg.y=rebase(msg.x,msg.y);msg.age=msg.age+dt;if msg.age>=msg.life then msg=nil end end;if falling then origin=x-16*math.sin(fallAge*4.5)end
 turn=math.max(0,turn-dt);if shake>0 then shake=math.max(0,shake-dt);if shake==0 then meals=0;shrinking=true;say(words[11],.65)end end
 local desired=meals==8 and 5.7 or 2+5.5*(meals/8)^2.6;s=approach(s,desired,(shrinking and 12 or meals==8 and finalRate or 4)*dt)
 if shrinking and s<=2 then shrinking=false;falling=true;fallAge=0;origin=x end
 if not shrinking and meals==8 and s>=5.7 and shake==0 then shake=1.2;say(words[10],1.2)end
 timer=timer-dt;if timer<=0 then if #food<3 then local px=rand(30,210);local lo=slice(px,12);if lo then food[#food+1]={x=px,y=lo+2,s=rand(1,1.85),g=math.random(1,3)==1 and 'O' or 'o'}end end;timer=rand(16,22)end
 for i=#food,1,-1 do local f=food[i];f.y=f.y+12*dt;if not inside(f.x,f.y,5)then table.remove(food,i)end end
 local canEat=not shrinking and not falling and shake<=0 and meals<8;local target,best,chosen=nil,1e9,dir
 if canEat then for _,f in ipairs(food)do for d=-1,1,2 do if d==dir or turn<=0 then local gx=f.x+d*offsets[1]*s;local forward=(gx-x)*d;if inside(gx,f.y,12)and forward>=-5 and (d==dir or forward>=4)then local score=math.max(0,forward)+1.3*math.abs(f.y-mouthY())+(d~=dir and 22 or 0);if score<best then target,best,chosen=f,score,d end end end end end end
 if not falling then
  if target and chosen~=dir then dir=chosen;turn=.65 end;local speed=target and 34 or 22;if not inside(x+dir*speed*dt,y,24)then dir=-dir;turn=.65;target=nil;speed=22 end;x=x+dir*speed*dt;y=approach(y,target and target.y-(mouthY()-y)or 105+25*math.sin(t*.65),speed*.68*dt);local px,py=screen(x,y);x,y=world(clamp(px,24,216),clamp(py,24,216))
  if canEat then for i=#food,1,-1 do local f=food[i];if engine.capsule_hit(x+bodyX(1),mouthY(),x+bodyX(2),y-s*1.35+1.5*math.sin(t*7+.3),f.x,f.y,3.5*s*ratios[1],3.5*s*ratios[2],3.5*f.s)then table.remove(food,i);meals=meals==5 and 8 or meals+1;if meals==8 then finalRate=(5.7-s)/.25;say(words[10])else local k=meals<=2 and 1 or meals<=4 and 4 or 7;say(words[k+math.random(0,2)])end;break end end end
 else fallAge=fallAge+dt;x=origin+16*math.sin(fallAge*4.5);y=y+math.min(36,8+48*fallAge)*dt;local hit,correction=false,0;for i=1,7 do local gx,gy=x+bodyX(i),y+bodyX(i)*fallTilt();if i==1 then gy=mouthY()elseif i==2 then gy=gy-s*1.35 end;local _,hi=slice(gx,3.5*s*ratios[i]);if hi and gy>=hi then hit=true;correction=math.max(correction,gy-hi)end end;local _,hi=slice(x,8);if hi and y>=hi then hit=true;correction=math.max(correction,y-hi)end;if not inside(x,y,0)and not hit then local px,py=screen(x,y);x,y=world(clamp(px,1,239),clamp(py,1,239));origin=x-16*math.sin(fallAge*4.5)end;if hit then y=y-correction;falling=false;say(words[12],1.6)end end
 breath=breath+dt;if breath>=.85 then breath=breath-.85;if math.random()<.3 then spawnBubble(false)end end;floorTimer=floorTimer-dt;if floorTimer<=0 then spawnBubble(true);floorTimer=rand(1.6,3)end
 for i=#bubbles,1,-1 do local b=bubbles[i];b.age=b.age+dt;b.y=b.y-b.v*dt;if not inside(b.x,b.y,-8-3.5*b.s)then table.remove(bubbles,i)end end
 for p=1,2 do local count,root=p==1 and 7 or 4,p==1 and 28 or 205;for j=0,count-1 do local u=j/(count-1);local phase=t*1.7-j*.55+(p-1)*1.8;local ux,uy=sn,math.min(-.18,-cs);local norm=math.sqrt(ux*ux+uy*uy);local px=root+ux/norm*j*13+u*9*math.sin(phase);if px<8 then px=8+(8-px)*.12 elseif px>232 then px=232-(px-232)*.12 end;glyph(px,232+uy/norm*j*13,math.cos(phase)>0 and '(' or ')',38,120+math.floor(65*u),76,2.9,2.2,false,true)end end
 for _,f in ipairs(food)do glyph(f.x,f.y,f.g,245,190,100,f.s)end;for _,b in ipairs(bubbles)do glyph(b.x+(2+.7*b.s)*math.sin(b.phase+b.age*3),b.y,b.g,95,190,220,b.s)end
 local shape=dir<0 and {'<','o',')',')',')','>','<'} or {'>','o','(','(','(','<','>'};for i,g in ipairs(shape)do local d=math.max(0,(i-2)/5);local dy=d*4*math.sin(t*7-d*3);if i==1 then dy=mouthY()-y elseif i==2 then dy=dy-s*1.35+1.5*math.sin(t*7+.3);g=shake>0 and '@' or (shrinking or falling)and 'x' or 'o'end;if i~=1 then dy=dy+bodyX(i)*fallTilt()end;local sz=s*ratios[i];if shake>0 then local e=math.min(1,shake/.25);sz=sz*(1+.17*e*math.sin(t*39+(i-1)*2.1));if i==2 then dy=dy+1.5*e*math.sin(t*47+(i-1)*2.3)end end;glyph(x+bodyX(i),y+dy,g,i==2 and 255 or 245,i==2 and 255 or 205,i==2 and 245 or 125,sz,nil,true)end
 if msg then local fade=math.floor(215*math.min(1,(msg.life-msg.age)/.45));local cx,cy=msg.x+1.5*math.sin(msg.age*3),msg.y-12*msg.age;local n=#msg.word;local half=((n-1)*10+8)/2+5;glyph(cx+half,cy-5,'*',fade,fade,fade,.8,nil,true);for i,g in ipairs(msg.word)do glyph(cx+(i-1-(n-1)/2)*10,cy,g,fade,fade,fade,1.6,nil,true)end;glyph(cx-half,cy-5,'*',fade,fade,fade,.8,nil,true)end
end
