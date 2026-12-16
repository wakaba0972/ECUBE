# Lua animation API v4（相容 API 2、3）

每個腳本為 UTF-8/ASCII Lua 原始碼（非 bytecode），最大 8192 bytes。畫面字元限單個可印出的 ASCII 字元；顏色為 0～255 整數。`init()` 只執行一次，準備資料、物件及發射器；`update(dt)` 每幀呼叫，dt 是秒，限制 0～0.1。每幀清除 live grid 與 overlay，腳本必須重畫當前畫面。`init` 的 draw 呼叫會在第一次 update 前清除。可在 Lua 保存時間、物件 handle 和狀態。只有當前動畫的 VM 存在。

## 2D / 3D immediate drawing

| API | 參數 / 說明 |
|---|---|
| `engine.pixel(x,y,q,ch,r,g,b)` | 80×60 邏輯格，左上原點、x 右 y 下；q 為 0～65535，越大越近 |
| `engine.rect(x,y,w,h,q,ch,r,g,b)` | 填滿字元矩形；w 1～80,h 1～60；會裁切畫面 |
| `engine.glyph(x,y,w,h,ch,r,g,b,mirror,angle)` | LCD 像素座標左上，尺寸 1～240，旋轉弧度；`mirror=true` 在經稜鏡觀看時為正常字形，false 為反轉；overlay 永遠在 3D grid 之上 |
| `engine.camera(yaw,pitch,distance,focal,centerY[,screenX,screenY])` | yaw/pitch 弧度，distance 1～50，focal 20～600；centerY 為注視高度，世界 +Y 向上 |
| `engine.light(dx,dy,dz,ambient)` | 方向光、0～1 ambient；雙面面法線光照，預設 ambient .62 |
| `engine.point(x,y,z,ch,r,g,b)` | 3D 字元點 |
| `engine.line(x0,y0,z0,x1,y1,z1,ch,r,g,b)` | 3D 線段，按投影插值深度 |
| `engine.triangle(ax,ay,az,bx,by,bz,cx,cy,cz,ch,r,g,b)` | 3D 填充三角形與 Z-buffer |
| `engine.box(x,y,z,w,h,d,ch,r,g,b)` | 中心位置、完整寬高深 |
| `engine.sphere(x,y,z,rx,ry,rz,ch,r,g,b[,sides,bands,tilt])` | 中心位置與三軸半徑，ellipsoid；6–32 環向、4–16 緯向，tilt 為 Z 軸旋轉 |
| `engine.frustum(x,y,z,r0,r1,h,sides,ch,r,g,b)` | 底部中心、底/頂半徑、向上高度、3～64 邊；r1=0 是 cone |

世界座標與普通數值通常限 ±100；2D glyph/pixel 位置限 ±512，光照角度/縮放及其他參數有額外範圍。近平面在 0.4 world units，跨近平面的線/三角形會剔除（未做完整幾何裁切）。渲染器會鏡像實體 LCD，經稜鏡後恢復方向。可用空格 `" "` 擋住背景（保留 depth，不顯示 glyph）。

## Retained scene graph (native C++)

- `id=engine.node(kind,parent,a,b,c,ch,r,g,b,sides)`：kind=0 group，1 box，2 sphere，3 frustum；parent=0 或已存在的父 node handle。box 的 a,b,c 為寬高深；sphere 為三軸半徑；frustum 為底半徑、頂半徑、高度。sides=3～64（非 frustum 可填 3）。最多 96 個節點。
- `engine.transform(id,x,y,z,rx,ry,rz,scale)`：設定局部位置、Euler 弧度、uniform scale 0～10；不是增量旋轉。
- `engine.visible(id,bool)`：群組隱藏時子節點一併隱藏。父節點只能在建立時指定，避免循環。
- `engine.draw_scene()`：原生更新 parent × child transform 並 rasterize，需每幀呼叫。handle 僅在該次 VM 生命週期有效。

## Native particles, collision, math

- `id=engine.emitter(count,x,y,z,vx,vy,vz,spreadX,spreadY,spreadZ,life,ch,r,g,b)`：count 1～128、life 0.1～60 秒；初始粒子分布於生命週期不同位置，之後自動 respawn。spread 為發射體完整寬高深。
- `engine.particles(id,dt,fraction)`：更新並繪製，fraction 0～1 控制可見粒子比例，dt 0～0.1。每幀一次即可。
- `engine.emitter_origin(id,x,y,z)`：改變後續 respawn 的發射位置。
- `engine.capsule_hit(ax,ay,bx,by,px,py,r0,r1,r)`：測試點或圓與漸變半徑 capsule 接觸，返回布林值。可用於 Aquarium 食物碰撞。
- `engine.noise(x,y,z)`：原生平滑 3D value noise，0～1，不是精確 Perlin noise。
- `engine.tilt()`：返回最近一次由主核心取得的校正 roll 角度（度），Lua 不會直接讀 I²C。

## 可以直接貼進 Web Lua 編輯器的範例

```lua
local root, cube, snow, t
function init()
    t = 0
    root = engine.node(0,0,0,0,0,' ',0,0,0,3)
    cube = engine.node(1,root,2.8,2.8,2.8,'#',100,255,170,3)
    snow = engine.emitter(48,0,3,0,0,-.65,0,6,0,5,9,'*',220,240,255)
end
function update(dt)
    t = t + dt
    engine.camera(.4,.2,8,340,0)
    engine.light(1,2,-1,.65)
    engine.transform(root,0,0,0,t*.4,t*.8,0,1)
    engine.draw_scene()
    engine.particles(snow,dt,1)
end
```

建議 Lua 控制時間、物件參數及互動；將大量幾何/粒子/光柵工作交給 C++。不要在 Lua 逐 LCD pixel 迴圈或每幀建立大量 table。指令和時間限制遇到錯誤會終止 callback，外部腳本回退內建。三角形或 cell tests 超出預算會放棄當幀；保留上次完整 snapshot，有限次復原後回退來源。不是即時作業系統的硬時間保證。內建動畫原始碼可直接當範例。

## HD 幾何與大量資料（API 2）

- `b=engine.buffer(n)`：1–4096 個 float 的 native packed buffer，由 Lua VM allocator 計入 72 KiB 上限；索引 1..n，可 `b[i]=value` 和 `value=b[i]`。不得超界。適合點雲、軌跡和自訂模型。
- `engine.lathe(x,y,z,radius,height,growth,sides,levels,exponent,scallopA,freqA,scallopB,freqB,r,g,b)`：參數化漸尖旋轉曲面；growth 0–1、sides 3–64、levels 1–16、exponent .1–4，兩種環向起伏，原生投影、紋理亮度梯度和 Z-buffer。Lua 決定曲面組合與生長。
- `engine.disc(x,y,z,radius,amplitude,sides,bands,r,g,b)`：原生多環起伏地面，sides 3–64、bands 1–8。
- `engine.biased_point(x,y,z,bias,ch,r,g,b)`：3D 點，深度偏移 0–100，避免與表面 z-fighting。
- `engine.model(x,y,z,rx,ry,rz,scale)`、`engine.reset_model()`：設定/重設 immediate geometry 的 affine transform；每幀清除時重設。
- `engine.mesh(buffer,triangleCount,ch,r,g,b)`：每三角形連續九個 float，最多 455 三角形，一次 native call。
- `engine.polyline(buffer,pointCount,ch,r,g,b)`：每個點連續三個 float，2–512 點。

全部 API 仍共享 native ASCII raster/depth/glyph renderer；沒有 per-animation C++ fallback。幾何有預算限制，不保證 hostile Lua 可安全執行，也不是硬即時 deadline。只同步自己簽署且可信任的 Lua。


## Persistent mesh / point cloud（API 3）

在 `init()` 建立資料。所有 userdata 由 VM 的 72 KiB allocator 計入，切換動畫或回退來源時自動釋放。資料可修改，但不應在每個 update 重建。

- `cloud=engine.cloud_new(n)`：1–512 點。
- `engine.cloud_set(cloud,i,x,y,z,reveal,ch,r,g,b[,phase])`：設定第 i 點（1-based）；reveal 0–1，phase 可選的閃爍相位（弧度）。
- `engine.cloud_draw(cloud,reveal,sx,sy,sz,bias[,timePhase,amplitude,base,channelMask])`：只顯示 reveal 閾值以內的點，套用非負 xyz scale、目前 model 和相機。bias 0–100。對有 phase 的點採 `clamp(base+amplitude*sin(timePhase+phase),0,1)`；無 phase 的點不調亮度。channelMask 位元 1/2/4=R/G/B，預設 7。對靜態點預設 amplitude=0、base=1。閃爍相位以 int16 sine/cosine 快取，只有每批一次 sin/cos；先做投影及深度測試再調色。
- `mesh=engine.indexed_new(vertexCount,faceCount)`：3–128 vertices、1–256 faces。
- `engine.indexed_vertex(mesh,i,x,y,z)`：局部頂點，1-based。
- `engine.indexed_face(mesh,i,a,b,c,ch,r,g,b[,cull])`：第 i 個三角形、三個 vertex index、glyph/材質 RGB；`cull=true` 時剔除背面，使用向外 CCW winding。未設定 glyph 的 face 不繪製。
- `engine.indexed_draw(mesh,x,y,z,sx,sy,sz)`：translation/axis scale 後套用當前 model、投影每個頂點一次，再逐 face 光照與深度光柵化。支援場景重複使用；投影 scratch 按需一次配置，不佔工作 task 的大陣列 stack。

`lathe/disc/sphere/frustum` 內建持久幾何快取，保留腳本原本指定的曲面細分。Renderer 在連續六個慢幀（>32 ms）才逐級降低投影後低於格尺度的環向 tessellation，在連續 90 個快幀（<22 ms）後恢復；邏輯格永遠 80×60。即時 LOD 可能造成細節輕微變化，不是固定降低解析度。執行期限/幾何上限仍存在，Lua instruction/native call 超限等永久錯誤直接嘗試可信備援。

Serial `Lua profile` 包含 native calls、候選 triangles、rasterized、culled、cellTests、points、LOD、dropped、peakVM、update、surfaces、meshes、clouds。分組時間為部分 native 工作，不是完整 Lua/native CPU 拆分。`FPS` 計算新完成 simulation frames，`displayFPS` 包含重複顯示舊 snapshot。


## API 4：通用 retained groups、實例化與批次資料

所有以下 handle 只在當前 VM 內有效。幾何/批次資料計入 72 KiB Lua allocator；SceneGraph、raster 和原生 emitter 的額外 RAM 不在此上限內。場景切換釋放。不要每幀重建。

### 群組、階層與材質

- `g=engine.group_record(capacity,function() ... end)`：只能在 `init()`，capacity 1–256。callback 中可使用 `box/sphere/frustum/triangle/line/point/biased_point`，記錄局部幾何、顏色、字元與參數，不繪圖。不可巢狀記錄，不支援 camera/model/lathe/disc/glyph 等其他繪圖 API；超過 capacity 報錯。這是 primitive command cache，不是所有曲面都已預展開為三角形。
- `engine.group_draw(g,x,y,z,rx,ry,rz,scale)`：直接畫一個實例，與當前 model 組合後恢復原 model；scale 0–10，0 隱藏。
- `engine.group_instances(g,buffer,count)`：一次繪製 0–128 個實例，buffer 每實例連續七個 float：x,y,z,rx,ry,rz,scale。位置及角度 ±100，scale 0–10。先驗證所有資料才繪圖；scale 0 不畫。資料可跨幀重用，不複製幾何。
- `id=engine.node_group(parent,g)`：init 建立場景節點，parent 0 或先前 node id。多個 node 共用同一 g，Lua 引擎持有資產引用（原始變數離開作用域也有效）。和 `node/transform/visible/draw_scene` 混用；96 個節點總上限。父節點的 transform/visibility 自動傳到子節點，沒變更時重用 world matrix。`draw_scene` 仍需每幀呼叫。
- `engine.node_material(id,ch,r,g,b)`：修改 primitive node（box/sphere/frustum）的 glyph 及顏色，不影響 transform cache；group asset 本身保留記錄的材質。
- `engine.indexed_face(mesh,i,a,b,c,ch,r,g,b,cull[,materialIndex])`：指定 1–256 的 materialIndex 後，RGB 欄位仍須提供合法數值，實際顏色由 palette 取得。`engine.indexed_draw(mesh,x,y,z,sx,sy,sz[,palette])` 中 palette 是 `engine.buffer`，值為 RGB565 整數 0–65535。mesh 可被多次實例化、使用不同 palette。

### 2D / 粒子 / 路徑批次

- `s=engine.stamp_new(n)`，n 1–512；`engine.stamp_set(s,i,x,y,w,h,q,ch,r,g,b)` 記錄矩形或單格，`engine.stamp_draw(s,dx,dy[,n])` 平移並畫前 n 筆（預設全部，未設定略過）。適合 UI、背景、字元圖樣與場景中重複的物件。
- `f=engine.screen_field_new(n)`，n 1–256；`engine.screen_field_set(f,i,x,y,vx,vy,phase,q,ch,r,g,b,base)` 設位置、速度、相位、深度、材質與基礎亮度 0–1。`engine.screen_field_draw(f,t,amplitude,frequency,twinkle,twinkleFrequency)` 以時間推算畫面循環位置與亮度，速度以格/秒、頻率 rad/s、amplitude 格、twinkle 0–1。
- `engine.heightfield(offset,base,period,ridge,amp,freq,phase,amp2,freq2,q,cap,bodyGlyph,r,g,b,capGlyph,r,g,b,speckle,speckGlyph,r,g,b)`：三角 ridge 加兩個 sine 的捲動 2D 高度場，由 Lua 指定所有參數與材質；cap 為表面厚度格數。可用於背景輪廓、地形。
- `engine.fall_draw(buffer,n,dt,floorY,shown,every,glyph,accent,r,g,b)`：n 1–256，每點五個 float：x,z,y,向下速度,垂直上限。更新 y，低於 max(floorY,-上限) 後回到上限；shown 為顯示前幾點，every 為強調 glyph 的間隔。適合雪、雨與其他循環降落粒子。
- `engine.path_tail(buffer,n,head,length,threshold,ramp,a,b,c,r,g,b,dr,dg,db,er,eg,eb,brightness)`：每點三個 float xyz；n 1–1024，head 為沿路徑的位置，length 為尾長（點數），threshold 0–1，ramp 是 4 個 ASCII glyph，a≤b≤c 為 glyph 閾值；顏色由 base RGB + delta RGB × 尾端比例的各色 exponent，再乘 brightness exponent 決定。適合任意路徑的彗尾、光跡與粒子軌跡。

### 新腳本如何自動受益？

所有腳本共用 raster、投影、ring cache、LOD、深度及超時回復；選用 retained/batch API 才能避免大量 Lua→C++ 呼叫。引擎沒有自動把任意 Lua 程式轉成 cached mesh。單純每幀重建 table 或重複繪製仍有成本。`Lua profile` 新增 retained/ops/screen/particles/primitives/gc/other；`other` 是尚未分類的時間，不等同純 Lua 時間。
