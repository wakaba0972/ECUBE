-- Lua owns simulation and layout. Native engine draws scaled glyphs.
local columns={}
local function reset(c,first)
 c.head=first and math.random(0,15) or -math.random(0,20)
 c.speed=math.random(8,22); c.length=math.random(5,14)
 for j=1,15 do c[j]=math.random(33,126) end
end
-- No string library is exposed; glyph lookup uses literals.
local chars={}
-- glyph lookup supplied in init by a native-independent literal table
function init()
 chars={"!",'"',"#","$","%","&","'","(",")","*","+",",","-",".","/","0","1","2","3","4","5","6","7","8","9",":",";","<","=",">","?","@","A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z","[","\\","]","^","_","`","a","b","c","d","e","f","g","h","i","j","k","l","m","n","o","p","q","r","s","t","u","v","w","x","y","z","{","|","}","~"}
 for i=1,20 do columns[i]={};reset(columns[i],true) end
end
function update(dt)
 for i,c in ipairs(columns) do
  local old=math.floor(c.head);c.head=c.head+c.speed*dt
  if math.floor(c.head)~=old then for j=15,2,-1 do c[j]=c[j-1] end;c[1]=math.random(33,126) end
  if c.head-c.length>15 then reset(c,false) end
  for j=1,c.length do local y=(math.floor(c.head)-j+1)*16
   if y>=-14 and y<240 then local v=math.floor(255*(c.length-j+1)/c.length)
    engine.glyph((i-1)*12,y,10,14,chars[c[j]-32],j==1 and 190 or 0,j==1 and 255 or v,j==1 and 220 or v//5,true,0)
   end
  end
 end
end
