'use strict';
const $=s=>document.querySelector(s), fmt=(v,n=0)=>Number(v||0).toLocaleString('zh-CN',{maximumFractionDigits:n,minimumFractionDigits:n});
const esc=s=>String(s??'').replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const colors={mint:'#a2d8bf',amber:'#e5b478',red:'#e08f90',muted:'#84919f'};
const canvas=$('#scene'), ctx=canvas.getContext('2d');
let W=0,H=0,caseData,meta,index,replay,siteMap={},siteStats={},selected=null,entity=null;
let time=480,playing=false,last=0,hits=[],hover=null,drawerMode='',camera={x:0,y:0,z:1},transition=0;
let vehicleStates=[],bySite={},loadEpoch=0;
const stateLabel={pending:'尚未出发',travelling:'前往站点',queued:'排队中',connecting:'连接中',charging:'充电中',finished:'充满占位',completed:'已离场',unserved:'未完成'};
const outcomeLabel={completed:'完成离场',planning_unassigned:'原规划未分配',abandoned:'等待后离队',deadline:'截止未完成',travel_energy:'行驶电量不足'};
async function json(url,options){const r=await fetch(url,options);if(!r.ok){const e=await r.json();throw Error(e.error||`${r.status}`)}return r.json()}
function size(){W=canvas.clientWidth;H=canvas.clientHeight;const d=Math.min(devicePixelRatio||1,2);canvas.width=W*d;canvas.height=H*d;ctx.setTransform(d,0,0,d,0,0)}
window.addEventListener('resize',size);size();
function line(points,color,width=1){ctx.beginPath();points.forEach((p,i)=>i?ctx.lineTo(...p):ctx.moveTo(...p));ctx.strokeStyle=color;ctx.lineWidth=width;ctx.stroke()}
function polygon(points,color,stroke){ctx.beginPath();points.forEach((p,i)=>i?ctx.lineTo(...p):ctx.moveTo(...p));ctx.closePath();ctx.fillStyle=color;ctx.fill();if(stroke){ctx.strokeStyle=stroke;ctx.lineWidth=.8;ctx.stroke()}}
function text(s,x,y,color='#8c9aa8',size=10,align='left'){ctx.font=`${size}px "Segoe UI","Microsoft YaHei",sans-serif`;ctx.fillStyle=color;ctx.textAlign=align;ctx.fillText(s,x,y)}
function dot(x,y,r,color){ctx.fillStyle=color;ctx.beginPath();ctx.arc(x,y,r,0,Math.PI*2);ctx.fill()}
function mapPoint(lon,lat,cam=camera){const scale=Math.min(W*.75/38,H*.66/44)*cam.z;return [W*.51+(lon-37.6)*62.7*scale+cam.x,H*.56-(lat-55.75)*110.57*scale+cam.y]}
function series(sid,key){return replay.series[sid]?.[key]?.[Math.min(359,Math.max(0,Math.floor(time/5)))]||0}
function vehicle(v,t){
 let st='pending';for(const a of v.timeline){if(a[0]>t)break;st=a[1]}
 let power=0,soc=(v.arrival_battery_kwh??v.origin_battery_kwh)/v.capacity_kwh;
 if(st==='travelling'){const f=Math.max(0,Math.min(1,(t-v.depart)/(v.travel_min||.001)));soc=(v.origin_battery_kwh-(v.origin_battery_kwh-v.arrival_battery_kwh)*f)/v.capacity_kwh}
 else for(const s of v.segments){if(t<s[0])break;if(t<s[1]){power=s[2];soc=s[3]+(s[4]-s[3])*(t-s[0])/(s[1]-s[0]);break}soc=s[4]}
 return {v,st,power,soc};
}
function updateStates(){vehicleStates=replay.vehicles.map(v=>vehicle(v,time));bySite={};for(const s of vehicleStates){if(s.v.site)(bySite[s.v.site]??=[]).push(s)}}
function online(sid){return !replay.events.some(e=>e.site===sid&&e.kind==='fault'&&e.time<=time&&!replay.events.some(r=>r.site===sid&&r.kind==='repair'&&r.time>e.time&&r.time<=time))}
function currentSite(sid){const all=bySite[sid]||[];return {all,queued:all.filter(c=>c.st==='queued'),occupants:all.filter(c=>['connecting','charging','finished'].includes(c.st)),kw:all.reduce((n,c)=>n+c.power,0)}}
function map(){
 const bg=ctx.createRadialGradient(W*.53,H*.54,0,W*.53,H*.54,H*.65);bg.addColorStop(0,'#172027');bg.addColorStop(1,'#0c1117');ctx.fillStyle=bg;ctx.fillRect(0,0,W,H);
 ctx.save();ctx.globalAlpha=selected?.28:1;
 for(const [lon,lat,pop] of caseData.map_cells){const [x,y]=mapPoint(lon,lat);if(x<0||x>W||y<0||y>H)continue;const a=.07+Math.min(.18,Math.log1p(pop)/65);ctx.fillStyle=`rgba(150,172,167,${a})`;const b=Math.max(1.5,Math.min(7,3*camera.z));ctx.fillRect(x-b/2,y-b/2,b,b)}
 for(let lat=55.55;lat<=55.95;lat+=.1){const a=mapPoint(37.3,lat),b=mapPoint(37.9,lat);line([a,b],'#637e7520');if(!selected)text(`${lat.toFixed(2)}° N`,a[0]-12,a[1], '#4c5c66',9,'right')}
 for(let lon=37.3;lon<=37.9;lon+=.1){const a=mapPoint(lon,55.55),b=mapPoint(lon,55.95);line([a,b],'#637e7520');if(!selected)text(`${lon.toFixed(2)}° E`,a[0],a[1]+16,'#4c5c66',9,'center')}
 // Paths interpolate the origin/site endpoints. They are labelled schematic,
 // while travel duration comes from the frozen directed road-time matrix.
 const moving=vehicleStates.filter(c=>c.st==='travelling');
 for(const c of moving.slice(0,150)){const s=siteMap[c.v.site],o=caseData.origins[c.v.origin];const a=mapPoint(o.lon,o.lat),b=mapPoint(s.lon,s.lat),f=(time-c.v.depart)/(c.v.travel_min||.001);if(selected&&c.v.site!==selected)continue;line([a,b],'#a2d8bf14');dot(a[0]+(b[0]-a[0])*f,a[1]+(b[1]-a[1])*f,1.8,c.v.category==='taxi'?colors.amber:colors.mint)}
 for(const s of caseData.sites){const [x,y]=mapPoint(s.lon,s.lat);const c=currentSite(s.id);const color=!online(s.id)?colors.red:c.queued.length?colors.amber:c.kw?colors.mint:'#6e8583';const r=2.6+Math.sqrt(s.units)*.8;
  dot(x,y,r,color);if(c.queued.length){ctx.strokeStyle=color;ctx.lineWidth=.7;ctx.beginPath();ctx.arc(x,y,r+4,0,Math.PI*2);ctx.stroke()}
  if(!selected)hits.push({x,y,r:Math.max(r+3,8),kind:'site',id:s.id});
  if(hover?.id===s.id||selected===s.id){ctx.strokeStyle='#d4e9df';ctx.lineWidth=1;ctx.beginPath();ctx.arc(x,y,r+7,0,Math.PI*2);ctx.stroke();text(s.label,x+12,y+4,'#d6e3df',11)}
 }
 ctx.restore();
 if(!selected){text('研究区 / 2,503 规划网格',W*.51,H-138,'#53636d',10,'center');text('N ↑',W-40,H-130,'#7b8e88',10,'center')}
}
function station(){
 const s=siteMap[selected],curr=currentSite(selected),panelOpen=!$('#drawer').classList.contains('hidden');
 const usable=W-(panelOpen?286:0),cx=usable*.53,cy=H*.54;
 const rows=Math.ceil(s.units/4),cols=Math.min(s.units,4);
 const scale=Math.min((usable-90)/(cols*118+rows*180+100), (H-330)/(cols*48+rows*95+95),1.45);
 const zoom=Math.max(.45,scale),x0=(cols-1)*118/2,y0=(rows-1)*170/2;
 const project=(x,y,z=0)=>[cx+(x-y)*.80*zoom,cy+(x+y)*.34*zoom-z*zoom];
 const box=(x,y,z,w,d,h,top,side,front)=>{
  const a=project(x-w/2,y-d/2,z),b=project(x+w/2,y-d/2,z),c=project(x+w/2,y+d/2,z),e=project(x-w/2,y+d/2,z);
  const at=project(x-w/2,y-d/2,z+h),bt=project(x+w/2,y-d/2,z+h),ct=project(x+w/2,y+d/2,z+h),et=project(x-w/2,y+d/2,z+h);
  polygon([b,c,ct,bt],side);polygon([c,e,et,ct],front);polygon([at,bt,ct,et],top);return project(x,y,z+h);
 };
 const pad=[[-x0-90,-y0-55],[x0+90,-y0-55],[x0+90,y0+160],[-x0-90,y0+160]];
 polygon(pad.map(p=>project(...p)),'#151e25','#415048');
 const roadY=y0+200;
 polygon([project(-x0-140,roadY-30),project(x0+150,roadY-30),project(x0+150,roadY+35),project(-x0-140,roadY+35)],'#1d272e','#35424a');
 for(let x=-x0-110;x<x0+140;x+=55)line([project(x,roadY),project(x+28,roadY)],'#a5af9e60',1.5);
 text('入口 →',...project(-x0-140,roadY+55),'#93a99c',10);text('站内示意布局',...project(x0+70,-y0-85),'#7c9086',10,'right');
 const carModel=(v,x,y,angle=0)=>{
  const color=v.v.category==='taxi'?'#a8895b':'#788f99';
  box(x,y,0,26,49,12,color,'#354450','#4a5c65');
  box(x,y-1,12,22,24,8,'#263b47','#25333e','#314651');
  const p=project(x,y,22);text(v.v.id.slice(-4),p[0],p[1]-3,'#d1dce0',8,'center');
  hits.push({x:p[0],y:p[1],r:15,kind:'car',id:v.v.id});
  if(entity?.kind==='car'&&entity.id===v.v.id){line([project(x-19,y-30),project(x+19,y-30),project(x+19,y+30),project(x-19,y+30),project(x-19,y-30)],colors.mint,1.5)}
 };
 const activePorts=new Map(curr.occupants.map(c=>[c.v.port,c]));
 for(let u=0;u<s.units;u++){
  const x=(u%4)*118-x0,y=Math.floor(u/4)*170-y0;
  for(let p=0;p<2;p++){
   const px=x+(p===0?-30:30),py=y+68,port=`${s.id}:U${u+1}:P${p+1}`,car=activePorts.get(port);
   polygon([[px-22,py-31],[px+22,py-31],[px+22,py+31],[px-22,py+31]].map(v=>project(...v)),car?'#a2d8bf0b':'#21302950','#627b6b80');
   const label=project(px,py+43);text(`${String(u+1).padStart(2,'0')}${p?'B':'A'}`,label[0],label[1],'#829c8d',8,'center');
   if(car){carModel(car,px,py);line([project(x+(p?6:-6),y+5,28),project(px,py-22,10)],car.power?colors.mint:'#637581',2);}
   const plug=project(x+(p?6:-6),y+7,22);dot(plug[0],plug[1],2.5,!online(s.id)?colors.red:car?.power?colors.mint:'#5a6c77');
   hits.push({x:plug[0],y:plug[1],r:7,kind:'port',id:`${u}:${p}`});
  }
  const top=box(x,y,0,19,15,42,'#758b83','#2b393f','#40514e');
  polygon([project(x-6,y+7.6,27),project(x+6,y+7.6,27),project(x+6,y+7.6,36),project(x-6,y+7.6,36)],'#182c32');
  const label=project(x,y,51);text(`U${u+1}`,label[0],label[1],'#b6c9bf',9,'center');
  hits.push({x:top[0],y:top[1]+12*zoom,r:15,kind:'unit',id:u});
 }
 for(let i=0;i<Math.min(curr.queued.length,14);i++)carModel(curr.queued[i],-x0-75+i*42,roadY+3);
 if(curr.queued.length>14){const p=project(x0+120,roadY+10);text(`另 ${curr.queued.length-14} 辆`,p[0],p[1],colors.amber,10)}
 const arriving=curr.all.filter(c=>c.st==='travelling').slice(0,5);
 for(let i=0;i<arriving.length;i++){const c=arriving[i],f=Math.max(0,Math.min(1,(time-c.v.depart)/(c.v.travel_min||.01)));carModel(c,-x0-180+f*70-i*42,roadY+3)}
 const label=project(-x0-85,-y0-85);text(s.label,label[0],label[1],colors.mint,13);text(`${s.units} 台共享整机 / ${s.units*2} 枪口`,label[0],label[1]+20,'#80958c',10);
 if(!online(s.id)){const p=project(0,-y0-100);text('供电暂停 · 车辆保持占位',p[0],p[1]-24,colors.red,12,'center')}
 // Persistent city context while inside the selected station.
 const mx=W-104,my=H-162;ctx.fillStyle='#121a22e8';ctx.fillRect(mx-68,my-46,136,92);ctx.strokeStyle='#35433c';ctx.strokeRect(mx-68,my-46,136,92);
 for(const a of caseData.sites){const x=mx+(a.lon-37.6)*190,y=my-(a.lat-55.75)*190;dot(x,y,a.id===selected?3:1,a.id===selected?colors.mint:'#536860')}
 text('全网仍在运行',mx,my+61,'#708679',9,'center');
}
function metric(label,value,unit=''){return `<div class="metric"><label>${label}</label><strong>${esc(value)}</strong><small>${unit}</small></div>`}
function updateMetrics(){
 let rows;
 if(selected){const c=currentSite(selected),s=siteMap[selected];rows=metric('正在占位',`${c.occupants.length} / ${s.units*2}`)+metric('站内排队',c.queued.length,'辆')+metric('当前直流功率',fmt(c.kw,0),'kW')}
 else{const frame=replay.frames[Math.min(replay.frames.length-1,Math.max(0,Math.floor(time/5)))];rows=metric('站内排队',frame?.[1]||0,'辆')+metric('充电位置占用',frame?.[2]||0,'辆')+metric('累计交付',fmt((frame?.[4]||0)/1000,2),'MWh')}
 $('#metrics').innerHTML=rows;
 const h=Math.floor(time/60),m=Math.floor(time%60);$('#clock').textContent=`${h>=24?'次日 ':''}${String(h%24).padStart(2,'0')}:${String(m).padStart(2,'0')}`;
 $('#timeline').value=time;
}
function openDrawer(title,html,mode='detail'){drawerMode=mode;$('#drawer-title').textContent=title;$('#drawer-content').innerHTML=html;$('#drawer').classList.remove('hidden')}
const kv=(k,v)=>`<div class="kv"><span>${k}</span><b>${esc(v)}</b></div>`;
function siteDetail(){const s=siteMap[selected],r=siteStats[selected],c=currentSite(selected);if(!r)return;
 openDrawer(s.label,`<span class="pill">${online(s.id)?'运行中':'供电暂停'} · ${esc(s.grid_status==='green'?'绿区容量代理':'黄区容量代理')}</span>
 <h3>当前状态</h3>${kv('整机 / 端口',`${s.units} 台 / ${s.units*2} 个`)}${kv('排队 / 占位',`${c.queued.length} / ${c.occupants.length} 辆`)}${kv('整站直流输出',`${fmt(c.kw,1)} kW`)}
 <h3>本批请求的最终结果</h3>${kv('完成 / 到站请求',`${r.completed} / ${r.requests}`)}${kv('未完成',`${r.failed} 辆`)}${kv('接入等待 P95',`${fmt(r.wait_p95_min,2)} min`)}${kv('最大队列',`${r.queue_max} 辆`)}${kv('实际交付',`${fmt(r.dc_kwh,1)} kWh`)}${kv('24h能量利用率',`${fmt(r.energy_utilization_24h*100,2)}%`)}
 <h3>负荷轨迹 · 5分钟平均</h3><canvas class="mini-chart" id="load-chart"></canvas>
 <p>整机总功率150kW，两枪共享；两种接口分别匹配。等待指标仅统计接入车辆，离队另计。</p><a href="/results/${replay.scenario.id}_stations.csv">导出逐站结果 ↗</a>`);
 const chart=$('#load-chart');if(chart){chart.width=240;chart.height=70;const c2=chart.getContext('2d'),v=replay.series[selected].import_kwh,max=Math.max(...v,1);c2.beginPath();v.forEach((y,i)=>i?c2.lineTo(i/v.length*240,64-y/max*55):c2.moveTo(0,64-y/max*55));c2.strokeStyle=colors.mint;c2.lineWidth=1.4;c2.stroke()}
}
function carDetail(id){const c=vehicleStates.find(x=>x.v.id===id);if(!c)return;const v=c.v;
 openDrawer(v.id,`<span class="pill">${v.category==='taxi'?'出租车':'私家车'} · ${stateLabel[c.st]}</span><h3>车辆与任务</h3>${kv('接口',v.connector)}${kv('当前SOC',`${fmt(c.soc*100,1)}%`)}${kv('电池容量',`${v.capacity_kwh} kWh`)}${kv('本次所需直流电量',`${fmt(v.requested_kwh,2)} kWh`)}${kv('当前功率',`${fmt(c.power,1)} kW`)}${kv('接入等待',v.wait_min===null?'尚未接入':`${fmt(v.wait_min,2)} min`)}${kv('最终结局',outcomeLabel[v.outcome]||v.outcome)}${kv('截止时刻',`${Math.floor(v.deadline/60)%24}:${String(Math.floor(v.deadline%60)).padStart(2,'0')}`)}<h3>事件记录</h3>${v.timeline.map(e=>kv(`${Math.floor(e[0]/60)%24}:${String(Math.floor(e[0]%60)).padStart(2,'0')}`,stateLabel[e[1]])).join('')}<p>SOC与到达来自明确的模拟参数；显示轨迹和统计使用同一车辆记录。</p><a href="/results/${replay.scenario.id}_vehicles.csv">导出车辆事件 ↗</a>`);
}
function unitDetail(u){const s=siteMap[selected],cars=currentSite(selected).occupants.filter(c=>c.v.port.includes(`:U${u+1}:`));openDrawer(`${s.label} / U${u+1}`,`<span class="pill">双枪共享整机</span>${kv('总直流上限','150 kW')}${kv('当前合计',`${fmt(cars.reduce((n,c)=>n+c.power,0),1)} kW`)}${kv('供电状态',online(selected)?'正常':'暂停')}<h3>端口与车辆</h3>${[0,1].map(p=>{const c=cars.find(c=>c.v.port.endsWith(`P${p+1}`));return `<button class="station-item" data-port="${u}:${p}"><span>P${p+1} · ${p?'GB/T':'CCS2'}</span><small>${c?esc(c.v.id)+' / '+fmt(c.power,1)+' kW':'空闲'} →</small></button>`}).join('')}<p>单车按受电能力供电，第二辆接入后重新分配功率；充满未离场仍占用端口。</p>`);$('#drawer-content').querySelectorAll('[data-port]').forEach(b=>b.onclick=()=>{entity={kind:'port',id:b.dataset.port};portDetail(entity.id)})}
function portDetail(id){const [u,p]=id.split(':').map(Number),s=siteMap[selected],pid=`${s.id}:U${u+1}:P${p+1}`,car=currentSite(selected).occupants.find(c=>c.v.port===pid);openDrawer(`${s.label} / U${u+1} / P${p+1}`,`<span class="pill">${p?'GB/T':'CCS2'} 端口</span>${kv('当前状态',car?stateLabel[car.st]:'空闲')}${kv('供电状态',online(selected)?'正常':'暂停')}${kv('当前输出',`${fmt(car?.power||0,1)} kW`)}${kv('所属整机上限','150 kW / 两枪共享')}${kv('占用车辆',car?car.v.id:'—')}${car?kv('车辆SOC',`${fmt(car.soc*100,1)}%`):''}<p>接口、占位和整机总功率分别检查。空闲端口也须匹配车辆接口。</p>${car?`<button class="station-item" id="port-car">查看 ${esc(car.v.id)} 的事件 →</button>`:''}`);if(car)$('#port-car').onclick=()=>{entity={kind:'car',id:car.v.id};carDetail(car.v.id)}}
function selectStation(id){selected=id;entity=null;transition=0;$('#back').classList.remove('hidden');$('#view-title').textContent=siteMap[id].label+' · 站内运行';$('#view-subtitle').textContent='车辆、充电枪、整机功率都可查看';$('#hint').textContent='点车辆查看SOC和事件，点整机查看两枪共享功率';siteDetail()}
function city(){selected=null;entity=null;$('#back').classList.add('hidden');$('#drawer').classList.add('hidden');drawerMode='';$('#view-title').textContent='从城市，看到每一次充电。';$('#view-subtitle').textContent='固定规划方案 · 车辆事件驱动 · 局部研究区';$('#hint').textContent='选择任一站点，查看车辆与整机的运行细节'}
function directory(){openDrawer('199 个站点',`<input class="station-search" id="search" placeholder="搜索 MOS 编号" aria-label="搜索站点"><div id="site-list"></div>`,'directory');function render(value=''){const all=caseData.sites.filter(s=>s.label.toLowerCase().includes(value.toLowerCase()));$('#site-list').innerHTML=all.map(s=>`<button class="station-item" data-site="${esc(s.id)}"><span>${s.label}</span><small>${s.units} 台 / ${s.units*2} 枪</small></button>`).join('');$('#site-list').querySelectorAll('button').forEach(b=>b.onclick=()=>selectStation(b.dataset.site))}render();$('#search').oninput=e=>render(e.target.value)}
function comparison(){openDrawer('同一批请求，比较策略',index.results.map(r=>`<div class="compare-row"><strong>${esc(r.label)}</strong><div class="compare-values"><span>完成 ${fmt(r.summary.completed_request_fraction*100,1)}%</span><span>等待 P95 ${fmt(r.summary.wait_p95_min,1)}m</span></div><div class="compare-values"><span>交付 ${fmt(r.summary.delivered_dc_kwh/1000,1)} MWh</span><span>引导 ${r.summary.diverted} 辆</span></div><button class="quiet" data-scenario="${r.id}">查看回放 →</button></div>`).join('')+'<p>高峰原站 / 邻站引导使用相同随机种子与同一批车辆。基准与高峰的需求规模不同。</p>','compare');$('#drawer-content').querySelectorAll('[data-scenario]').forEach(b=>b.onclick=()=>{load(b.dataset.scenario).catch(showError);$('#scenario').value=b.dataset.scenario})}
async function load(id){const epoch=++loadEpoch;playing=false;$('#play').textContent='▶';$('#timeline').disabled=true;$('#play').disabled=true;$('#hint').textContent='正在读取事件轨迹…';let r;try{r=await json(`/results/${id}.json`)}finally{if(epoch===loadEpoch){$('#timeline').disabled=false;$('#play').disabled=false}};if(epoch!==loadEpoch)return;if(!r.checks.passed)throw Error('该结果未通过物理校验');replay=r;siteStats=Object.fromEntries(r.sites.map(x=>[x.id,x]));index.results=index.results.map(x=>x.id===id?{...x,summary:r.summary,checks:r.checks}:x);time=r.scenario.concentrated?1080:480;updateStates();if(selected)siteDetail();$('#hint').classList.remove('loading');$('#hint').textContent=selected?'点车辆查看SOC和事件，点整机查看两枪共享功率':`${r.vehicles.length} 条车辆请求 · 能量与端口校验通过`;if(drawerMode==='compare')comparison()}
function showError(e){if(replay)$('#scenario').value=replay.scenario.id;$('#hint').textContent='加载失败：'+e.message;$('#hint').classList.add('loading');playing=false}
canvas.addEventListener('pointermove',e=>{const rect=canvas.getBoundingClientRect(),x=e.clientX-rect.left,y=e.clientY-rect.top;hover=[...hits].sort((a,b)=>(a.kind==='port'?-1:0)-(b.kind==='port'?-1:0)).find(h=>Math.hypot(h.x-x,h.y-y)<h.r);canvas.style.cursor=hover?'pointer':'default';const tip=$('#tooltip');if(!hover){tip.classList.add('hidden');return}let html;if(hover.kind==='site'){const s=siteMap[hover.id],c=currentSite(s.id);html=`<strong>${s.label}</strong><span>${s.units} 台 · 排队 ${c.queued.length} 辆 · ${fmt(c.kw)} kW</span>`}else if(hover.kind==='car'){const c=vehicleStates.find(c=>c.v.id===hover.id);html=`<strong>${esc(c.v.id)} · ${stateLabel[c.st]}</strong><span>SOC ${fmt(c.soc*100,1)}% · ${fmt(c.power)} kW</span>`}else if(hover.kind==='port'){const [u,p]=hover.id.split(':').map(Number);html=`<strong>U${u+1} / P${p+1}</strong><span>点击查看接口、占位和当前功率</span>`}else{html=`<strong>U${hover.id+1} · 共享整机</strong><span>总功率150kW · 点击查看端口</span>`}tip.innerHTML=html;tip.style.left=Math.min(e.clientX+14,window.innerWidth-250)+'px';tip.style.top=Math.min(e.clientY+14,window.innerHeight-90)+'px';tip.classList.remove('hidden')});
canvas.addEventListener('pointerleave',()=>{$('#tooltip').classList.add('hidden');hover=null});
canvas.addEventListener('click',e=>{const r=canvas.getBoundingClientRect(),x=e.clientX-r.left,y=e.clientY-r.top;const hit=[...hits].sort((a,b)=>(a.kind==='port'?-1:0)-(b.kind==='port'?-1:0)).find(h=>Math.hypot(h.x-x,h.y-y)<h.r);if(!hit)return;if(hit.kind==='site')selectStation(hit.id);else{entity={...hit};if(hit.kind==='car')carDetail(hit.id);else if(hit.kind==='port')portDetail(hit.id);else unitDetail(hit.id)}});
$('#play').onclick=()=>{playing=!playing;$('#play').textContent=playing?'Ⅱ':'▶';$('#play').setAttribute('aria-label',playing?'暂停':'播放')};
function refreshDetail(){if(entity?.kind==='car')carDetail(entity.id);else if(entity?.kind==='unit')unitDetail(entity.id);else if(entity?.kind==='port')portDetail(entity.id);else siteDetail()}
$('#timeline').oninput=e=>{time=+e.target.value;playing=false;$('#play').textContent='▶';if(selected&&drawerMode==='detail'){updateStates();refreshDetail()}};
$('#scenario').onchange=e=>load(e.target.value).catch(showError);$('#back').onclick=city;$('#city').onclick=city;$('#directory').onclick=directory;$('#compare').onclick=comparison;$('#close-drawer').onclick=()=>{$('#drawer').classList.add('hidden');drawerMode=''};
$('#source').onclick=()=>{$('#info').showModal()};$('#close-info').onclick=()=>$('#info').close();
$('#recompute').onclick=async()=>{if(!replay)return;const b=$('#recompute');b.disabled=true;b.textContent='计算中';try{await json('/api/run',{method:'POST',headers:{'Content-Type':'application/json','X-Sim-Key':meta.key},body:JSON.stringify({scenario:replay.scenario.id,seed:replay.seed})});for(;;){await new Promise(r=>setTimeout(r,1000));const job=await json('/api/job');$('#hint').textContent=`正在重算车辆事件 · ${Math.round(job.elapsed_seconds||0)} 秒`;if(job.state==='failed')throw Error(job.error);if(job.state==='completed'){await load(job.scenario);break}}}catch(e){showError(e)}finally{b.disabled=false;b.textContent='复算'}};
let uiTick=0;
function draw(now){requestAnimationFrame(draw);if(!replay){last=now;return}const dt=Math.min(.1,(now-last)/1000);last=now;if(playing){time=Math.min(1800,time+dt*+$('#speed').value);if(time===1800){playing=false;$('#play').textContent='▶'}}updateStates();hits=[];const target=selected?2:1,scale=Math.min(W*.75/38,H*.66/44)*target;const tx=selected?-(siteMap[selected].lon-37.6)*62.7*scale:0,ty=selected?(siteMap[selected].lat-55.75)*110.57*scale:0;camera.z+=(target-camera.z)*.06;camera.x+=(tx-camera.x)*.06;camera.y+=(ty-camera.y)*.06;map();if(selected){transition=Math.min(1,transition+dt*2);ctx.save();ctx.globalAlpha=transition;station();ctx.restore()}if(now-uiTick>150){updateMetrics();uiTick=now}if(now-uiTick<5&&selected&&drawerMode==='detail'&&playing&&Math.floor(time)%5===0)refreshDetail()}
requestAnimationFrame(draw);
Promise.all([json('/api/meta'),json('/data/case.json'),json('/results/index.json')]).then(async([m,c,i])=>{meta=m;caseData=c;index=i;siteMap=Object.fromEntries(c.sites.map(s=>[s.id,s]));$('#assumptions').innerHTML=c.assumptions.map(s=>`<p>${esc(s)}</p>`).join('')+`<p>输入版本 ${esc(c.source_commit.slice(0,7))} · 随机种子20261015。计算跟踪当天请求至次日截止，24h利用率与跨日总交付分别统计。</p>`;await load('baseline')}).catch(showError);
