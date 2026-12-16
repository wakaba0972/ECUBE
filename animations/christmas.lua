-- 80x60, original v0.74 dimensions and reveal timing. Native parametric renderer.
local t,angle=0,.35; local tau=2*math.pi
local tiers={{.45,1.70,1.65},{1.30,1.62,1.36},{2.12,1.48,1.05},{2.87,1.38,.77},{3.55,1.10,.48}}
local gifts={{-1.33,.82,.82,.65,.72,255,40,65},{.99,.97,.88,.74,.78,40,135,255},{.12,-1.43,.82,.57,.69,195,55,245},{1.51,-.49,.61,.49,.61,255,105,24},{-.43,1.48,.60,.46,.56,25,220,172}}
local ornaments,ground,sweep,giftMesh,giftPalettes,bows
local snowX,snowY,snowZ={},{},{}
local snowParams
local sin,floor,random=math.sin,math.floor,math.random
local split={-.5,-.12,.12,.5}
local lighting={.68,.24,.92,.38,1}
local function buildGift()
 local mesh=engine.indexed_new(80,90);local n=0
 for face=0,4 do
  for a=1,4 do for b=1,4 do local u,v=split[a],split[b];local x,y,z;if face<2 then x,y,z=face==0 and -.5 or .5,v+.5,u elseif face<4 then x,y,z=u,v+.5,face==2 and -.5 or .5 else x,y,z=u,1,v end;engine.indexed_vertex(mesh,face*16+(a-1)*4+b,x,y,z) end end
  for a=1,3 do for b=1,3 do local i=face*16+(a-1)*4+b;local rib=a==2 or (face==4 and b==2);local ch=rib and "+" or face==4 and "x" or "=";local material=face*2+(rib and 2 or 1);if face==1 or face==2 or face==4 then engine.indexed_face(mesh,n+1,i,i+5,i+4,ch,0,0,0,true,material);engine.indexed_face(mesh,n+2,i,i+1,i+5,ch,0,0,0,true,material)else engine.indexed_face(mesh,n+1,i,i+4,i+5,ch,0,0,0,true,material);engine.indexed_face(mesh,n+2,i,i+5,i+1,ch,0,0,0,true,material)end;n=n+2 end end
 end
 return mesh
end
-- All gift boxes share the same 80 vertices / 90 triangles. Only RGB565
-- materials differ; dimensions and growth are instance transforms.
local function rgb565(r,g,b)return ((math.floor(r)&248)<<8)|((math.floor(g)&252)<<3)|(math.floor(b)>>3)end
local function giftPalette(g)
 local p=engine.buffer(10);for i,l in ipairs(lighting)do p[i*2-1]=rgb565(g[6]*l,g[7]*l,g[8]*l);p[i*2]=rgb565(255*(.45+.55*l),210*(.45+.55*l),24*l)end;return p
end
local function sat(v)return math.max(0,math.min(1,v))end
local function ease(v)v=sat(v);return v*v*(3-2*v)end
local function outer(y,a)
 local r=0;for _,k in ipairs(tiers)do local v=(y-k[1])/k[2];if v>=0 and v<=1 then r=math.max(r,k[3]*(1-v)^.86*(.94+.10*math.cos(9*a)+.04*math.sin(5*a)))end end;return r
end
function init()
 ornaments=engine.cloud_new(475);ground=engine.cloud_new(240);sweep=engine.buffer(288*3)
 math.randomseed(741,23)
 for i=0,474 do local v=i<390 and i/389 or math.random();local y=(i<390 and .62 or .65)+(i<390 and 3.68 or 3.45)*v;local j=i<390 and math.floor(4.2*v*48)%48 or math.random(0,47);local a=tau*j/48;local r=outer(y,a)+(i<390 and .085 or .13);local x,z=r*math.cos(a),r*math.sin(a)
  if i<390 then engine.cloud_set(ornaments,i+1,x,y,z,v,i%5==0 and '*' or '+',255,218,12,i*.21)
  else local c=(i-390)%4;local rr,gg,bb;if c==0 then rr,gg,bb=255,35,65 elseif c==1 then rr,gg,bb=45,178,255 elseif c==2 then rr,gg,bb=255,230,75 else rr,gg,bb=240,65,245 end;engine.cloud_set(ornaments,i+1,x,y,z,v,i%3==0 and '@' or 'o',rr,gg,bb)end end
 for i=0,239 do local r=2.5*math.sqrt(math.random());local a=tau*math.random();engine.cloud_set(ground,i+1,r*math.cos(a),-.04,r*math.sin(a),math.random(),i%11==0 and '*' or i%3==0 and '+' or '.',i%5==0 and 245 or 150,i%5==0 and 250 or 190,i%5==0 and 255 or 225)end
 for i=0,287 do local v=i/287;local a=tau*3.6*v;local y=.48+4.16*v;local r=math.max(2.32-1.74*v,outer(y,a)+.62);local n=i*3;sweep[n+1]=r*math.cos(a);sweep[n+2]=y;sweep[n+3]=r*math.sin(a) end
 snowParams=engine.buffer(128);for i=1,64 do snowX[i]=(random()-.5)*6.8;snowY[i]=random()*6;snowZ[i]=(random()-.5)*5.4;snowParams[i]=.35+random()*.55;snowParams[i+64]=random()*tau end
 giftMesh=buildGift();giftPalettes={};for i,g in ipairs(gifts)do giftPalettes[i]=giftPalette(g)end
 bows=engine.cloud_new(40);for k=0,19 do local a=tau*k/20;for sign=-1,1,2 do engine.cloud_set(bows,k*2+(sign<0 and 1 or 2),sign*(.10+.10*math.cos(a)),.065*math.sin(a),0,0,'*',255,221,74)end end
end
local function gift(g,palette,s)
 if s<=0 then return end
 engine.indexed_draw(giftMesh,g[1],0,g[2],g[3]*s,g[4]*s,g[5]*s,palette)
 engine.model(g[1],g[4]*s+.075,g[2],0,0,0,s);engine.cloud_draw(bows,1,1,1,1,10);engine.reset_model()
end
function update(dt)
 t=t+dt;angle=(angle+dt*.23)%tau;engine.camera(angle,.16+.045*math.sin(angle*.65),9.6,365,2.3);engine.light(.35,.84,-.41,.85)
 local land=ease(t/2);engine.disc(0,-.095,0,2.55*land,.025,48,3,205,230,255)
 if land>0 then engine.cloud_draw(ground,land,land,1,land,3)end
 local top=4.65*ease(t/7);if top>0 then engine.frustum(0,0,0,.17,.15,math.min(top,.65),12,'|',180,100,35)end
 for _,k in ipairs(tiers)do if top>k[1] then engine.lathe(0,k[1],0,k[3],k[2],sat((top-k[1])/k[2]),48,12,.86,.10,9,.04,5,30,255,48)end end
 local reveal=ease((t-7)/3);if reveal>0 then engine.cloud_draw(ornaments,reveal,1,1,1,2,(t*2.5)%tau,.2,.8,3)end
 local star=ease((reveal-.70)/.30);if star>0 then local l=math.floor(255*star);engine.biased_point(0,4.89,0,16,'@',l,math.floor(l*.9),math.floor(l*.35));for k=0,9 do local a=tau*k/10;local r=k%2==0 and .25 or .12;engine.biased_point(r*math.cos(a),4.89+r*math.sin(a),0,16,'*',l,math.floor(l*.9),math.floor(l*.35))end end
 local g=sat((t-8)/3);for i,v in ipairs(gifts)do gift(v,giftPalettes[i],ease(g*1.65-(i-1)*.15))end
 if t>=11 then local phase=(t-11)%8;if phase<4.2 then engine.path_tail(sweep,288,phase/4.2*365,78,.06,"+*#@",.23,.55,.84,255,175,12,0,45,48,1,1,2,.5)end end
 -- Hot, small particle state stays in ordinary Lua arrays: avoid repeated
 -- C userdata index/set callbacks. Packed buffers remain useful for native batches.
 local revealSnow=ease((t-1)/3)*64;local wind=t*1.35;local point=engine.point
 for j=1,64 do local y=snowY[j]-snowParams[j]*dt;if y<0 then snowX[j]=(random()-.5)*6.8;y=5.8+random();snowZ[j]=(random()-.5)*5.4;snowParams[j]=.35+random()*.55;snowParams[j+64]=random()*tau end;snowY[j]=y;local i=j-1;if i<revealSnow then local l=.48+.52*((i*37)%64)/63;point(snowX[j]+.18*sin(wind+snowParams[j+64]),y,snowZ[j],i%7==0 and '*' or i%3==0 and '+' or '.',floor(228*l),floor(240*l),floor(255*l))end end
end
