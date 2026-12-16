-- Scene and choreography in Lua; native ellipsoids, triangles, depth and glyph raster.
local t=0;local stars,flakes,moon,house,tree,sleighMesh,armMesh,deerMesh,leadMesh,harnessMesh;local tau=2*math.pi
local xs={-4.75,-4.30,-3.60,-2.65,-1.75,-1.44};local ys={.45,.02,-.13,-.10,.12,.58}
local ends={1,6}
local function box(x,y,z,w,h,d,r,g,b)engine.box(x,y,z,w,h,d,'x',r,g,b)end
local function ball(x,y,z,w,h,d,r,g,b,ch,tilt)engine.sphere(x,y,z,w,h,d,ch or '#',r,g,b,12,6,tilt or 0)end
local function line(x,y,z,a,b,c,r,g,bb,ch)engine.line(x,y,z,a,b,c,ch or '-',r,g,bb)end
local function quad(ax,ay,az,bx,by,bz,cx,cy,cz,dx,dy,dz,ch,r,g,b)engine.triangle(ax,ay,az,bx,by,bz,cx,cy,cz,ch,r,g,b);engine.triangle(ax,ay,az,cx,cy,cz,dx,dy,dz,ch,r,g,b)end
local function prepareBackground()
 stars=engine.screen_field_new(92);flakes=engine.screen_field_new(88);math.randomseed(734,92)
 for i=0,91 do local x,y,a=math.random(0,79),math.random(0,36),math.random()*tau;engine.screen_field_set(stars,i+1,x,y,0,0,a,12,i%13==0 and '*' or '.',160,205,255,.55)end
 for i=0,87 do local x,y,v,a=math.random()*80,math.random()*60,2+math.random()*5,math.random()*tau;local q=i%4==0 and 3700 or 1900;engine.screen_field_set(flakes,i+1,x,y,-v,1.8+v*.4,a,q,i%9==0 and '*' or i%3==0 and '+' or '.',222,240,255,q>3000 and .95 or .6)end
 moon=engine.stamp_new(240);local n=0
 for y=4,17 do for x=58,77 do local r=((x-68)/8.5)^2+((y-10.5)/6.4)^2;if r<1 then local l=.84+.16*((x+80*y)*13%17)/16;n=n+1;engine.stamp_set(moon,n,x,y,1,1,20,r>.82 and ':' or '@',math.floor(255*l),math.floor(237*l),math.floor(174*l))end end end
 house=engine.stamp_new(9);n=0
 for k=0,4 do n=n+1;engine.stamp_set(house,n,-k,-9+k,2*k+1,1,80,k==4 and '_' or '#',177,207,232)end
 engine.stamp_set(house,6,-4,-4,9,5,81,'#',89,65,69);engine.stamp_set(house,7,-2,-2,1,1,82,'@',255,190,55);engine.stamp_set(house,8,2,-2,1,1,82,'@',255,190,55);engine.stamp_set(house,9,0,0,1,1,82,'|',125,89,60)
 tree=engine.stamp_new(17);n=0
 for k=0,7 do local w=k//2;n=n+1;engine.stamp_set(tree,n,-w,-9+k,w*2+1,1,83,'^',35,118,112);n=n+1;engine.stamp_set(tree,n,-w,-9+k,1,1,83,'^',180,221,246)end
 engine.stamp_set(tree,17,0,-1,1,1,84,'|',108,79,59)

end
local function background()
 engine.screen_field_draw(stars,t,0,0,.45,1.9)
 engine.stamp_draw(moon,0,0)
 engine.heightfield((t*.52)%100000,35,38,12,2,.19,0,0,0,30,3,'.',35,61,102,'*',111,153,187,false,'*',0,0,0)
 engine.heightfield((t*1.35)%100000,40,27,7,2,.19,1,0,0,40,3,'.',25,53,88,'*',92,149,198,false,'*',0,0,0)
 engine.heightfield((t*3.1)%100000,48,1,0,2,.14,0,1.4,.31,60,1,'.',74,117,160,'_',74,117,160,true,'*',194,231,255)
 for i=0,6 do local x=math.floor((i*19-t*2.1)%133)-12;local y=46+i%3;engine.stamp_draw(i%3==1 and tree or house,x,y)end
end
local function sleighBody(b)
 for j=1,5 do local a,c=xs[j],xs[j+1];local ya,yb=ys[j]+b,ys[j+1]+b;for sign=-1,1,2 do local z=sign*.79;quad(a,b-.7,z,c,b-.7,z,c,yb,z,a,ya,z,'#',240,32,53);line(a,ya,z,c,yb,z,255,202,53,'=')end;quad(a,b-.7,-.79,a,b-.7,.79,c,b-.7,.79,c,b-.7,-.79,'#',240,32,53)end
 for _,j in ipairs(ends)do local x=xs[j];quad(x,b-.7,-.79,x,b-.7,.79,x,b+ys[j],.79,x,b+ys[j],-.79,'#',240,32,53)end
 for sign=-1,1,2 do local z=sign*.86;line(-4.7,b-1.06,z,-1.8,b-1.06,z,255,202,53,'=');line(-1.8,b-1.06,z,-1.36,b-.84,z,255,202,53,'/');line(-1.36,b-.84,z,-1.25,b-.52,z,255,202,53,'*');for x=-4.1,-2.1,1.9 do line(x,b-1.06,z,x,b-.63,z,255,202,53,'|')end end
 ball(-4.05,b+.35,0,.7,.86,.72,166,83,36,'#',.18);line(-4.1,b+1.06,-.25,-3.8,b+1.12,.25,255,202,53,'*');box(-4.18,b+.72,-.47,.64,.58,.58,38,210,132);box(-3.78,b+.82,.52,.54,.52,.48,210,65,210);line(-4.18,b+1.02,-.76,-4.18,b+1.02,-.18,255,202,53,'+')
 local x=-2.88;ball(x,b+.55,0,.59,.75,.56,240,32,53,'#',-.13);ball(x,b+.28,0,.60,.13,.57,30,32,43,'@');box(x+.29,b+.29,-.52,.26,.20,.11,255,202,53);ball(x,b+1.13,0,.46,.12,.45,249,247,232,'@');ball(x+.12,b+1.50,0,.39,.43,.37,255,184,142);ball(x+.26,b+1.29,0,.37,.31,.38,249,247,232,'@',-.22);ball(x+.43,b+1.48,-.02,.13,.12,.14,255,153,117,'o');for sign=-1,1,2 do engine.biased_point(x+.31,b+1.60,sign*.29,8,'o',40,35,44)end
 ball(x+.08,b+1.82,0,.44,.115,.41,249,247,232,'@');ball(x-.09,b+2,0,.34,.32,.32,240,32,53,'#',.55);ball(x-.34,b+2.16,0,.24,.15,.19,240,32,53);ball(x-.55,b+2.14,0,.15,.15,.15,249,247,232,'@')
end
local function arm()
 local x=-2.88;ball(x+.46,.83,0,.44,.20,.20,240,32,53,'#',-.25);ball(x+.79,.74,0,.12,.17,.17,249,247,232,'@');ball(x+.93,.74,0,.16,.14,.15,54,32,36,'@')
end
local function sleigh(b)
 engine.group_draw(sleighMesh,0,b,0,0,0,0,1)
 for sign=-1,1,2 do engine.group_draw(armMesh,0,b+.08*math.sin(t*4+sign),sign*.43,0,0,0,1)end

end
local function deerBody(x,z,y,red)
 ball(x,y+.15,z,.65,.40,.35,193,117,54);ball(x+.43,y+.46,z,.26,.50,.25,193,117,54,'#',-.45);ball(x+.78,y+.83,z,.38,.25,.24,193,117,54,'#',-.14);ball(x+1.03,y+.74,z,.25,.15,.20,255,215,151,'o');ball(x+1.23,y+.75,z,.11,.11,.11,red and 255 or 55,red and 42 or 41,red and 50 or 39,'@')
 for s=-1,1,2 do local zz=z+s*.20;engine.biased_point(x+.84,y+.92,zz+s*.03,6,'o',55,41,39);ball(x+.57,y+1.03,zz,.20,.11,.10,193,117,54,'^',-.6);line(x+.64,y+1,zz,x+.43,y+1.37,zz+s*.09,231,199,137,'/');line(x+.43,y+1.37,zz+s*.09,x+.59,y+1.68,zz+s*.18,231,199,137,'|');line(x+.43,y+1.37,zz+s*.09,x+.15,y+1.55,zz+s*.17,231,199,137,'Y');line(x+.51,y+1.51,zz+s*.13,x+.77,y+1.62,zz+s*.24,231,199,137,'/')end
 ball(x-.73,y+.36,z,.22,.13,.15,255,215,151,'*',.45)
end
local function deer(x,z,p,b)
 local a=t*7+p;local y=b+.17*math.sin(a);engine.group_draw(x>2 and leadMesh or deerMesh,x,y,z,0,0,0,1)
 for i=0,3 do local aa=a+(i%2)*math.pi+(i>=2 and 1.2 or 0);local xx=x+(i>=2 and .41 or -.42);local zz=z+(i%2==1 and .24 or -.24);local k,ky=xx+.33*math.sin(aa),y-.46+.12*math.cos(aa);local fx,fy=k+.29*math.sin(aa+.85),ky-.33+.12*math.sin(aa);line(xx,y-.08,zz,k,ky,zz,193,117,54,'#');line(k,ky,zz,fx,fy,zz,255,215,151,'/');ball(fx,fy,zz,.12,.085,.12,55,41,39,'@')end
 engine.group_draw(harnessMesh,x,y,z,0,0,0,1)
end
local function harness()
 for s=-1,1,2 do local zz=s*.32;line(.3,.45,zz,.05,-.13,zz,247,49,56,'#');engine.biased_point(.18,.10,zz,5,'*',255,220,60)end
end
function init()
 prepareBackground()
 sleighMesh=engine.group_record(80,function()sleighBody(0)end);armMesh=engine.group_record(3,arm)
 deerMesh=engine.group_record(20,function()deerBody(0,0,0,false)end);leadMesh=engine.group_record(20,function()deerBody(0,0,0,true)end)
 harnessMesh=engine.group_record(4,harness)
end
function update(dt)
 t=t+dt;background();engine.camera(.18+.38*math.sin(t*.28),.11,12,234,0,41,26);engine.light(-.32,.74,-.59,.58);local b=.25*math.sin(t*1.7)+.09*math.sin(t*3.7)
 sleigh(b);deer(.05,.58,.4,b);deer(.48,-.88,1.7,b);deer(2.74,0,2.9,b)
 for s=-1,1,2 do local z=s*.5;local y=b+.17*math.sin(t*7+(s>0 and .4 or 1.7));local x=s>0 and .05 or .48;line(-1.95,b+.74+.08*math.sin(t*4+s),z,x-.9,b+.35,z,219,167,83,'.');line(x-.9,b+.35,z,x+.68,.62+y,z,219,167,83);line(x+.85,.48+y,z,3.4,b+.62+.17*math.sin(t*7+2.9),z*.3,204,155,79)end
 for i=0,45 do local u=(t*.65+i/46)%1;local l=.35+.65*(1-u);engine.point(-4.9-2.5*u,b-.55-.8*u+.25*math.sin(u*16+t*3),((i*19)%46/45-.5)*1.6,i%5==0 and '*' or '.',math.floor(255*l),math.floor(203*l),math.floor(52*l))end
 engine.screen_field_draw(flakes,t,1.5,1.4,0,0)
end
