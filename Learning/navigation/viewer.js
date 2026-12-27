"use strict";
const $ = id => document.getElementById(id);
const fmt = t => String(Math.floor(t/60)).padStart(2,'0')+':'+String(Math.floor(t%60)).padStart(2,'0');
const pct = t => (100*t).toFixed(1)+'%';
const htmlRow = (name,value) => '<div class="row"><span>'+name+'</span><span class="mono">'+value+'</span></div>';
const palette=['#bec9d2','#54c5ff','#ff845f'], mint='#63ebca', gold='#ffce68';
const terrain = new Terrain($('terrain')), canvas=$('overlay'), ctx=canvas.getContext('2d');
const pending = new Map();
window.receiveData = (key,data) => pending.get(key)?.(data);
function load(name) {
    if(pending.has(name))return pending.get(name).result;
    const result=new Promise((resolve,reject)=>{
        const script=document.createElement('script');
        pending.set(name,resolve);
        script.onload=script.onerror=()=>{
            reject(Error('无法载入 '+name+'，请检查导出目录是否完整。'));
            pending.delete(name);script.remove();
        };
        script.src=name;document.head.appendChild(script);
    });
    pending.get(name).result=result;
    return result;
}
let noteTimer;
function note(text,ms=4500) {
    $('message').textContent=text; $('message').hidden=false;
    clearTimeout(noteTimer); noteTimer=setTimeout(()=>$('message').hidden=true,ms);
}
$('message').onclick=()=>$('message').hidden=true;
function error(e){
    console.error(e); $('loading').hidden=true; note(e.message,30000);
}
let grid, mapInfo, run, frame, slot, active, timer=0, index=0, playing=false, follow=false;
let planning=false, paths=[], points=[], picking=false, drag, dots=[], requested=0;
let live=false, liveEpoch=0, liveCursor=0, lastFrame=0;
const allMaps=window.maps;
function option(id,text,value) { $(id).add(new Option(text,value)); }
for(const m of allMaps)option('map',m.title,m.key);
const pos = b=>b.slice(3,6);
const triple = (b,i)=>Number.isFinite(b[i])&&Number.isFinite(b[i+1])&&Number.isFinite(b[i+2])?b.slice(i,i+3):null;
function toggle(id,on) {$(id).classList.toggle('active',on);}
function enable(ids,on) {for(const id of ids)$(id).disabled=!on;}
function setFollow(on) {follow=on; toggle('follow',on);}
function setPlay(on) {
    playing=on; $('play').textContent=on?'Ⅱ':'▶';
    if(on) {prevTime=performance.now(); requestAnimationFrame(advance);}
}
function refreshCamera() {
    if(!grid)return;
    terrain.transform();
    toggle('top',terrain.pitch===Math.PI/2);
    terrain.draw(); draw();
}
function resize() {
    terrain.resize();
    canvas.width=terrain.el.width; canvas.height=terrain.el.height;
    ctx.setTransform(terrain.dpr,0,0,terrain.dpr,0,0);
    refreshCamera();
}
new ResizeObserver(resize).observe($('stage'));
function focus(p,width) {
    terrain.center=p.slice();
    terrain.scale=bound(Math.min(terrain.w/width,terrain.h/(width*.67)),.08,65);
    if(!terrain.visible(p[1])){$('floor').value=p[1]; slice(true);return;}
    refreshCamera();
}
function center() {
    if(!planning&&active)focus(pos(active),65);
    else if(planning&&points.length){
        const a=terrain.point(points[0]),b=terrain.point(points.at(-1));
        focus(a.map((x,i)=>(x+b[i])/2),Math.max(28,terrain.distance(points[0],points.at(-1))*2.1));
    }else{terrain.home(); refreshCamera();}
}
function slice(on) {
    $('slicePanel').hidden=!on; toggle('layers',!on);toggle('slice',on);
    terrain.floor=+$('floor').value;
    terrain.band=on?+$('band').value:Infinity;
    $('floorValue').textContent=terrain.floor.toFixed(2)+' m';
    if(frame)detail();
    refreshCamera();
}
function risk(on){
    terrain.risky=on&&!!terrain.risk;
    $('riskPanel').hidden=!terrain.risky;
    toggle('risk',terrain.risky);refreshCamera();
}
$('slice').onclick=()=>{
    if(active&&!planning)$('floor').value=active[4];
    if(planning&&points.length)$('floor').value=terrain.point(points[0])[1];
    slice(true);
};
$('layers').onclick=()=>slice(false);
$('floor').oninput=$('band').onchange=()=>slice(true);
$('risk').onclick=()=>risk(!terrain.risky);
$('home').onclick=()=>{setFollow(false);terrain.home();refreshCamera();};
$('top').onclick=()=>{terrain.pitch=terrain.pitch===Math.PI/2?.91:Math.PI/2;refreshCamera();};
$('center').onclick=center;
$('follow').onclick=()=>{setFollow(!follow);if(follow)center();};
$('plus').onclick=()=>{terrain.zoom(1.35); refreshCamera();};
$('minus').onclick=()=>{terrain.zoom(1/1.35); refreshCamera();};
for(const id of ['trails','goals','rays','flags','heat'])$(id).onchange=draw;
function line(coords,color,width=1.5,dash=[]) {
    ctx.beginPath();ctx.strokeStyle=color;ctx.lineWidth=width;ctx.setLineDash(dash);
    for(const [x,y] of coords)ctx.lineTo(x,y);
    ctx.stroke();ctx.setLineDash([]);
}
function circle(x,y,r,color,stroke=0) {
    ctx.beginPath(); ctx.arc(x,y,r,0,Math.PI*2);
    if(stroke){ctx.strokeStyle=color;ctx.lineWidth=stroke;ctx.stroke();}
    else{ctx.fillStyle=color;ctx.fill();}
}
function tag(x,y,label,color) {
    ctx.font='bold 12px Consolas, monospace';ctx.textAlign='center';ctx.textBaseline='middle';
    const w=ctx.measureText(label).width+12;
    ctx.beginPath(); ctx.roundRect(x-w/2,y-10,w,20,4);
    ctx.fillStyle='#08131df0';ctx.fill();ctx.lineWidth=1;ctx.strokeStyle=color;ctx.stroke();
    ctx.fillStyle=color;ctx.fillText(label,x,y+1);
}
const project=p=>terrain.project(p);
// Observed ConquestLarge0 positions verified against the capture point
// prefabs (see Learning/research). Runtime flag slots are not letters.
const flagCenters=new Map([
    ['MP_Prison',[
        ['A',-477.427,999.680,-270.992],['B',-587.520,999.681,-276.599],
        ['D',-745.357,1001.627,-331.529],['E',-849.914,1000.960,-352.011]
    ]],
    ['XP0_Metro',[
        ['A',-197.793,64.693,-528.641],['B',-196.304,64.621,-400.929],
        ['C',-184.620,59.258,-283.316]
    ]],
    ['XP3_MarketPl',[
        ['B',-183.852,64.001,-59.582],['C',-168.023,64.179,-184.457],
        ['D',-36.967,70.992,-183.808],['E',-111.009,73.396,-113.292]
    ]]
]);
function flagLabel(key,id,p){
    let best=5, label='F'+id;
    for(const [letter,x,y,z] of flagCenters.get(key)||[]){
        const distance=Math.hypot(p[0]-x,p[1]-y,p[2]-z);
        if(distance<best){best=distance;label=letter;}
    }
    return label;
}
function draw(){
    ctx.clearRect(0,0,terrain.w,terrain.h);
    dots=[];
    if(!grid)return;
    ctx.lineCap='round'; ctx.lineJoin='round';
    if(planning){
        paths.forEach((path,i)=>{
            if(!path.length)return;
            const seq=path.map(j=>project(terrain.point(j)));
            line(seq,'#071521dd',i?5:9); line(seq,i?mint:'#e0e9f1',i?3:6);
        });
        points.forEach((j,i)=>{
            const [x,y]=project(terrain.point(j));
            circle(x,y,6,i?gold:mint);tag(x,y-20,i?'终':'起',i?gold:mint);
        });
    }else if(frame){
        if($('heat').checked)for(const m of run.marks){
            if(!terrain.visible(m.pos[1]))continue;
            const [x,y]=project(m.pos),r=bound(terrain.scale*4,9,68);
            const col=m.kind==='loop'?'#ffbd46':'#d294ff';
            const g=ctx.createRadialGradient(x,y,1,x,y,r);
            g.addColorStop(0,col+'9c');g.addColorStop(1,col+'00');
            circle(x,y,r,g);circle(x,y,r*.55,col+'a8',1.3);
        }
        if($('flags').checked)for(const [id,team,...p] of frame[2]){
            if(!terrain.visible(p[1]))continue;
            const [x,y]=project(p),col=palette[team]||palette[0];
            line([[x,y],[x,y-16]],col,2);tag(x,y-25,flagLabel(mapInfo.key,id,p),col);
        }
        const bots=frame[1].filter(b=>terrain.visible(b[4]));
        if($('trails').checked)for(const b of bots){
            const seq=[project(pos(b))], selected=b===active;
            let prev=b;
            for(let i=index-1;i>=0&&frame[0]-run.frames[i][0]<(selected?10:3);i--){
                const f=run.frames[i],v=f[1].find(a=>a[0]===b[0]);
                if(!v||v[1]!==b[1]||v[2]!==b[2]||run.frames[i+1][0]-f[0]>.43||
                   !terrain.visible(v[4])||Math.hypot(v[3]-prev[3],v[4]-prev[4],v[5]-prev[5])>4)break;
                seq.push(project(pos(v)));prev=v;
            }
            line(seq,selected?mint:palette[b[2]]+'8c',selected?3:1.5);
        }
        if(active&&terrain.visible(active[4])&&$('goals').checked){
            const b=active, origin=project(pos(b)), goal=triple(b,8);
            if(goal){
                const end=project(goal);
                line([origin,end],gold,2,[5,6]);circle(end[0],end[1],6,gold,2);
                tag(end[0],end[1]-20,'目标',gold);
            }
            const w=[11,18,21,24,27].map(i=>triple(b,i)).filter(Boolean).map(project);
            line([origin,...w],'#f4fcff',2);
            for(const [x,y] of w)circle(x,y,3,'#f4fcff');
        }
        let hitPixel;
        if($('rays').checked)for(const b of bots){
            if(b[14]!==1&&b[14]!==0)continue;
            const origin=[b[3],b[4]+1.15,b[5]], start=project(origin);
            let end=triple(b,15);
            if(!b[14]&&Number.isFinite(b[30])&&Number.isFinite(b[31])){
                const dx=b[30]-b[3],dz=b[31]-b[5],s=Math.min(1,4/Math.max(.01,Math.hypot(dx,dz)));
                end=[b[3]+s*dx,origin[1],b[5]+s*dz];
            }
            if(!end)continue;
            const [x,y]=project(end), col=b[14]?'#ff554f':'#92f1ac';
            line([start,[x,y]],col,b===active?3:1.6);
            if(b[14]){
                if(b===active)hitPixel=[x,y];
                line([[x-4,y-4],[x+4,y+4]],col,2.5);
                line([[x+4,y-4],[x-4,y+4]],col,2.5);
            }
        }
        for(const b of bots.sort((a,b)=>(a===active)-(b===active))){
            const [x,y]=project(pos(b)), selected=b===active, col=palette[b[2]];
            dots.push([x,y,b[0]]);
            const r=selected?10:bound(4+terrain.scale*.35,5.1,8.5);
            ctx.save(); ctx.translate(x,y);
            if(selected){
                circle(0,0,r+5,'#08172199');circle(0,0,r+4,mint,2);
                const below=hitPixel&&Math.abs(hitPixel[0]-x)<26&&Math.abs(hitPixel[1]-y+30)<17;
                tag(0,below?30:-30,'#'+b[0],mint);
            }
            const angle=b[6]-terrain.yaw;
            ctx.rotate(Math.atan2(terrain.p*Math.cos(angle),Math.sin(angle)));
            ctx.beginPath();ctx.moveTo(r*1.45,0);ctx.lineTo(-r*.85,-r*.89);ctx.lineTo(-r*.48,0);ctx.lineTo(-r*.85,r*.89);
            ctx.closePath();ctx.fillStyle=col;ctx.fill();ctx.strokeStyle=selected?'white':'#061423';ctx.lineWidth=1.5;ctx.stroke();ctx.restore();
        }
        if(hitPixel){
            const [x,y]=hitPixel;
            circle(x,y,6.5,'#400f19d0');
            line([[x-3.5,y-3.5],[x+3.5,y+3.5]],'#ff7872',2.6);
            line([[x+3.5,y-3.5],[x-3.5,y+3.5]],'#ff7872',2.6);
        }
    }
    const length=[.5,1,2,5,10,20,50,100,200,500,1000].filter(v=>v*terrain.scale<=100).at(-1)||.5;
    const x=terrain.w-26, y=32;
    line([[x,y-4],[x,y],[x-length*terrain.scale,y],[x-length*terrain.scale,y-4]],'#c1d8e8',1.4);
    ctx.fillStyle='#c1d8e8';ctx.font='12px Consolas,monospace';ctx.textAlign='right';ctx.textBaseline='bottom';
    ctx.fillText(length+' m',x,y-5);
}


// Phase columns follow live.PHASES, with the first value at offset 32.
// Route waypoints can be cached while a local avoidance plan takes control.
const decisions=['未知','工程协助','找补给','消息调度','指定通路','载具协同','空间策略',
    '主动转点','小队或据点指令','常规据点','医疗跟随','回防拦截','据点巡查'];
function motionDetails(b){
    $('diagnostics').hidden=!b||b.length<=32;
    if($('diagnostics').hidden)return;
    const pair=(i,j)=>[b[i],b[j]].every(Number.isFinite)?b[i].toFixed(1)+' / '+b[j].toFixed(1):'—';
    const action=b[50]?'提前翻越':b[42]?'翻越':b[43]?'跳跃':b[49]?'低位探测':'—';
    const local=b[39]<0?'无引导':b[46]?'墙边寻路':b[45]?'脱困路径':b[44]?'短距脱困':
        b[39]>0?'近距引导':'常规路径';
    $('phases').innerHTML=htmlRow('目标来源',(decisions[b[47]]||'未知')+(b[48]?' → 追击':''))+
        htmlRow('原目标',pair(32,34))+htmlRow('实际目标',pair(8,10))+
        htmlRow('路径引导',pair(35,36))+htmlRow('局部避障',pair(37,38))+
        htmlRow('最终转向',pair(30,31))+htmlRow('当前路径',local)+htmlRow('动作',action);
    enable(['prevVault','nextVault'],!live);
}
function vaultFrame(step){
    let prev=false;
    const starts=[];
    for(const [t,bots] of run.frames){
        const b=bots.find(v=>v[0]===slot);
        if(b?.[42]&&!prev)starts.push(t);
        prev=b?.[42];
    }
    const t=step>0?starts.find(sec=>sec>timer):starts.reverse().find(sec=>sec<timer);
    if(t===undefined){note('这个方向没有更多翻越记录。');return;}
    setPlay(false);seek(t);focus(pos(active),38);
}
$('prevVault').onclick=()=>vaultFrame(-1);
$('nextVault').onclick=()=>vaultFrame(1);
function detail(){
    active=frame?.[1].find(b=>b[0]===slot);
    motionDetails(active);
    $('compare').disabled=live||!active||!triple(active,8);
    $('compare').textContent=live?'请在回放中对比路线':active&&!triple(active,8)?'当前帧无导航目标':'用当前目标对比路线';
    if(!active){
        $('detail').textContent=frame?'当前帧没有该士兵的步兵记录，可在地图上选择其他士兵。':
            live?'正在等候本地采样…':'这张地图没有回放，可切到路线对比自选起终点。';
        return;
    }
    const b=active, goal=triple(b,8);
    const dist=triple(b,15)?Math.hypot(b[15]-b[3],b[16]-b[4]-1.15,b[17]-b[5]).toFixed(2)+' m':'';
    const ray=b[14]===1?'<span class="red">命中 '+dist+'</span>':b[14]===0?'<span class="green">未命中</span>':'未采样';
    const info=goal?Math.hypot(goal[0]-b[3],goal[1]-b[4],goal[2]-b[5]).toFixed(1)+' m':'—';
    const hidden=terrain.visible(b[4])?'':'<div class="gold">当前士兵在切片之外</div>';
    $('detail').innerHTML=htmlRow('当前步兵',frame[1].length+' 人 · '+b[7].toFixed(0)+' HP')+
        htmlRow('X / Y / Z',pos(b).map(n=>n.toFixed(1)).join(' / '))+
        htmlRow('目标直距',info)+htmlRow('前方射线',run.rays?ray:'此局无记录')+hidden;
}
function choose(value,zoom=false){
    slot=value; $('slot').value=slot; detail();
    if(zoom||follow)center(); else draw();
}
function slots(){
    const list=new Map();
    for(const [,bots] of run.frames)for(const b of bots)list.set(b[0],b[2]);
    $('slot').replaceChildren();
    for(const [key,team] of [...list].sort((a,b)=>a[0]-b[0]))option('slot','队伍 '+team+' · #'+key,key);
    $('slot').value=slot;
}
function seek(t,force=false){
    if(!run?.frames.length)return;
    timer=bound(t,run.frames[0][0],run.frames.at(-1)[0]);
    $('seek').value=timer; $('time').textContent=fmt(timer);
    let a=0,b=run.frames.length;
    while(a+1<b){const mid=(a+b)>>1; if(run.frames[mid][0]<=timer)a=mid;else b=mid;}
    if(!force&&index===a&&frame===run.frames[a])return;
    index=a;frame=run.frames[a]; detail();
    if(follow&&active){
        terrain.center=pos(active);
        if(!terrain.visible(active[4])){$('floor').value=active[4];slice(true);}else refreshCamera();
    }else draw();
}
function marks(){
    const rear=run?.rear;
    $('rearPanel').hidden=!rear;
    $('rearSummary').replaceChildren();
    $('rearClips').replaceChildren();
    if(rear){
        option('rearClips','定位 10 秒低进展片段','');
        for(const [side,r] of Object.entries(rear)){
            $('rearSummary').insertAdjacentHTML('beforeend',
                htmlRow(side+' 侧到达 B',r.visits+' / '+r.slots)+
                htmlRow('后方低进展占比',r.rear?pct(r.low/r.rear):'样本不足'));
            r.examples.forEach((e,j)=>option('rearClips',
                side+' 侧 #'+e.slot+' · '+fmt(e.t)+' · '+e.gain.toFixed(1)+' m',side+j));
        }
        $('rearClips').disabled=$('rearClips').options.length===1;
    }
    $('incident').hidden=true;
    $('events').replaceChildren(); $('ticks').replaceChildren();
    const valid=!!run?.exposure;
    const total=k=>run.marks.filter(m=>m.kind===k).reduce((v,m)=>v+m.duration,0);
    $('loopRate').textContent=valid?pct(total('loop')/run.exposure):'—';
    $('idleRate').textContent=valid?pct(total('idle')/run.exposure):'—';
    $('markHint').textContent=live?'回放导出后可查看完整片段。':!valid?'暂时没有可统计的记录。':
        '末 100 秒 · '+run.marks.length+' 段可疑轨迹，点击定位。折返和停步也可能来自战术选择。';
    if(!valid)return;
    const start=run.frames[0][0], span=run.frames.at(-1)[0]-start;
    for(const m of run.marks){
        const el=document.createElement('button'),tick=document.createElement('i');
        el.className='event';
        el.title='水平路程 '+m.walk+' m，净移动 '+m.net+' m';
        el.innerHTML='<span>'+fmt(m.t)+'</span>'+(m.kind==='loop'?'<span class="gold">折返</span>':'<span style="color:#d294ff">停步</span>')+
            '<span>#'+m.slot+'</span><b>'+m.duration.toFixed(1)+' s</b>';
        tick.style.left=(100*(m.t-start)/span)+'%';tick.style.width=(100*m.duration/span)+'%';
        el.onclick=()=>{
            setPlay(false);setFollow(false);
            for(const btn of $('events').children)btn.classList.toggle('active',btn===el);
            $('incident').hidden=false;
            $('incident').innerHTML='<b class="white">#'+m.slot+' · '+fmt(m.t)+' – '+fmt(m.t+m.duration)+'</b>'+
                htmlRow('水平路程 / 净移',m.walk.toFixed(1)+' / '+m.net.toFixed(1)+' m')+
                htmlRow('射线命中 / 采样',m.samples?m.hits+' / '+m.samples:'无采样')+
                htmlRow('近处队友峰值',m.peak+' 人')+htmlRow('目标跳变',m.changes+' 次');
            // Within this episode prefer a real ray contact to a frame without a measurement.
            const hit=run.frames.find(f=>f[0]>=m.t&&f[0]<=m.t+m.duration&&f[1].some(b=>b[0]===m.slot&&b[14]===1));
            seek(hit?hit[0]:m.t+Math.min(m.duration-.25,9));choose(m.slot);
            focus(active?pos(active):m.pos,42);
            note(hit?'已定位到本段射线命中帧':m.samples?'本段已测射线均未命中':'本段没有射线采样',2100);
        };
        $('events').appendChild(el);$('ticks').appendChild(tick);
    }
}
$('rearClips').onchange=()=>{
    const [side,j]=$('rearClips').value;
    const e=run?.rear?.[side]?.examples[j];
    if(!e)return;
    setPlay(false);setFollow(false);seek(e.t,true);choose(e.slot);
    if(active)focus(pos(active),68);
    $('rearClips').value='';
    note('接下来 10 秒沿进攻方向净推进 '+e.gain.toFixed(1)+' 米',2800);
};
function bindRun(data){
    setPlay(false);setFollow(false);
    run=data;frame=active=slot=undefined;
    const available=!!run?.frames.length;
    $('rayTools').hidden=live||!run?.rays;
    enable(['seek','speed','play'],available&&!live);
    enable(['trails','goals','slot','follow'],available);
    enable(['heat'],!live&&available);
    enable(['flags','rays'],available&&run.rays);
    $('runs').disabled=live||mapInfo.runs.length<2;
    $('vaults').hidden=!run?.vaults?.length;
    $('vaults').replaceChildren();
    if(!$('vaults').hidden){
        option('vaults','提前翻越 · '+run.vaults.length+' 段可定位','');
        run.vaults.forEach((e,i)=>option('vaults',fmt(e.t)+'  #'+e.slot+' · '+
            (e.net===null?'后续轨迹中断':'5 秒净移 '+e.net.toFixed(1)+' m'),i));
    }
    $('slot').replaceChildren();
    $('duration').textContent=available?fmt(run.frames.at(-1)[0]):'00:00';
    $('time').textContent='00:00';$('seek').value=0;marks();
    $('diagnostics').open=false;
    if(!available){detail();draw();return;}
    $('seek').min=run.frames[0][0]; $('seek').max=run.frames.at(-1)[0];
    const target=live?+($('seek').max):Math.min(78,+($('seek').max)*.6);
    seek(target,true);
    const b=frame[1].find(v=>v[14]===1&&triple(v,11))||frame[1].find(v=>triple(v,11))||frame[1][0];
    slot=b[0]; slots();
    const people=frame[1];
    const med=i=>people.map(p=>p[i]).sort((a,b)=>a-b)[people.length>>1];
    const cluster=[med(3),med(4),med(5)];
    const best=people.filter(v=>triple(v,11)).sort((a,b)=>{
        const score=p=>Math.hypot(p[3]-cluster[0],p[5]-cluster[2])-(p[14]===1?35:p[14]===0?14:0);
        return score(a)-score(b);
    })[0]||b;
    choose(best[0]);focus(pos(best),248);
}
$('vaults').onchange=()=>{
    if($('vaults').value==='')return;
    const e=run.vaults[$('vaults').value];
    setPlay(false);setFollow(false);seek(e.t);choose(e.slot);focus(e.pos,42);
    $('diagnostics').open=true;
    $('vaults').value='';
};
function nextContact(step){
    if(!run)return;
    for(let j=index+step;j>=0&&j<run.frames.length;j+=step){
        const f=run.frames[j];
        if(!f[1].some(b=>b[0]===slot&&b[14]===1))continue;
        setPlay(false);$('rays').checked=true;seek(f[0]);focus(pos(active),36);return;
    }
    note('这个方向没有更多命中记录。');
}
$('nextHit').onclick=()=>nextContact(1);
$('beforeHit').onclick=()=>nextContact(-1);
let prevTime;
function advance(now) {
    if(!playing)return;
    seek(timer+Math.min(.25,(now-prevTime)/1000)*parseFloat($('speed').value));
    prevTime=now;
    if(timer>=run.frames.at(-1)[0])setPlay(false);else requestAnimationFrame(advance);
}
$('play').onclick=()=>{
    if(!playing&&timer>=run.frames.at(-1)[0])seek(0);
    setPlay(!playing);
};
$('seek').oninput=()=>{setPlay(false);seek(+$('seek').value);};
$('slot').onchange=()=>choose(+$('slot').value,true);
document.addEventListener('keydown',e=>{
    if(e.key==='Escape'&&picking){pick(false);return;}
    if(e.target.closest('select,input,button')||live||planning||!frame)return;
    if(e.code==='Space'){$('play').click();e.preventDefault();}
    if(e.key==='ArrowRight'||e.key==='ArrowLeft'){
        setPlay(false);seek(run.frames[bound(index+(e.key==='ArrowRight'?1:-1),0,run.frames.length-1)][0]);
    }
});
function pick(on){
    picking=on;
    $('pick').textContent=on?'取消选点':'自选起终点';
    canvas.style.cursor=on?'crosshair':'';
    if(!on)$('message').hidden=true;
    if(on){points=[];paths=[];$('cases').value='';note('点击可走面选取起点，再点击终点。');}
    routeInfo();draw();
}
function routeInfo(){
    $('reverse').disabled=points.length<2;
    if(points.length<2){
        $('routeInfo').textContent=picking?(points.length?'请点击终点。':'请点击起点。'):'点击自选起终点，在当前地图上规划路线。';
        return;
    }
    if(!paths[0]?.length){$('routeInfo').textContent='这两个节点之间没有有向通路，请尝试反向或重新选点。';return;}
    const block=(path,label)=>{
        let d=0,c=0;
        for(let i=1;i<path.length;i++){
            const len=terrain.distance(path[i-1],path[i]);d+=len;c+=len*(terrain.risk?.[path[i]]||0);
        }
        return '<div class="route">'+label+htmlRow('路径长度',d.toFixed(1)+' m')+
            (terrain.risk?htmlRow('沿途平均风险',pct(c/d)):'')+'</div>';
    };
    $('routeInfo').innerHTML=block(paths[0],'<b>最短路径</b>')+
        (paths.length>1?block(paths[1],'<b class="green">模型风险加权</b>'):'')+
        htmlRow('起终点高差',(terrain.point(points[1])[1]-terrain.point(points[0])[1]).toFixed(1)+' m');
}
function planPaths(){
    const w=+$('weight').value;
    $('weightValue').textContent=w.toFixed(1);
    if(points.length<2)return;
    const [a,b]=points; paths=[terrain.plan(a,b,0)];
    if(terrain.risk&&paths[0].length)paths.push(w?terrain.plan(a,b,w):paths[0]);
    routeInfo();draw();
}
function example(){
    pick(false);
    const route=grid.routes[$('cases').value];
    if(!route){paths=[];points=[];routeInfo();draw();return;}
    points=[route.baseline[0],route.baseline.at(-1)];
    if(+$('weight').value===3){paths=[route.baseline,route.learned];routeInfo();}
    else planPaths();
    center();
}
$('pick').onclick=()=>pick(!picking);
$('reverse').onclick=()=>{points.reverse();planPaths();};
$('cases').onchange=example;
$('weight').oninput=planPaths;
let saved;
function changeTab(plan){
    if(!grid||planning===plan)return;
    $('message').hidden=true;
    if(live&&plan) {note('请先退出实时观测，再切换到路线对比。');return;}
    setPlay(false);setFollow(false);
    planning=plan;
    document.body.classList.toggle('planning',plan);
    $('inspect').hidden=plan;$('planner').hidden=!plan;$('follow').hidden=plan;
    toggle('plan',plan);toggle('replay',!plan);
    $('hint').textContent='拖动旋转 · 右键平移 · 滚轮缩放 · '+(plan?'自选起终点':'点击选人');
    $('legend').innerHTML=plan?'<span>━ 最短路径</span>'+(terrain.risk?'<span class="green">━ 风险加权</span>':''):
        '<span class="blue">◆ 队伍 1</span><span class="red">◆ 队伍 2</span><span class="gold">◎ 折返</span>';
    pick(false);
    if(plan){
        const {yaw,pitch,scale}=terrain; saved={center:terrain.center.slice(),yaw,pitch,scale};
        if(!points.length&&grid.routes.length){$('cases').value=0;example();}
        else if(points.length)center();
        else $('home').click();
    }else if(saved){Object.assign(terrain,saved);refreshCamera();}
}
$('compare').onclick=()=>{
    if(!active||!triple(active,8))return;
    const pair=[pos(active),triple(active,8)].map(p=>terrain.nearest(p));
    if(pair.includes(-1)){
        note('起点或目标附近缺少同层可走面，已跳过这次投影。');
        return;
    }
    if(pair[0]===pair[1]){note('士兵和目标已在同一节点。');return;}
    points=pair;paths=[];$('cases').value='';
    changeTab(true);planPaths();
};
$('plan').onclick=()=>changeTab(true);
$('replay').onclick=()=>changeTab(false);


canvas.oncontextmenu=e=>e.preventDefault();
canvas.onpointerdown=e=>{
    canvas.setPointerCapture(e.pointerId);
    drag={x:e.offsetX,y:e.offsetY,pan:e.button!==0||e.shiftKey,dist:0};
};
let repaint=false;
function schedule(){
    if(repaint)return;
    repaint=true;
    requestAnimationFrame(()=>{repaint=false;refreshCamera();});
}
canvas.onpointermove=e=>{
    if(!drag||!grid)return;
    const dx=e.offsetX-drag.x,dy=e.offsetY-drag.y;
    drag.x=e.offsetX;drag.y=e.offsetY;drag.dist+=Math.hypot(dx,dy);
    if(drag.dist<3)return;
    if(drag.pan){setFollow(false);terrain.pan(dx,dy);}
    else{terrain.yaw+=dx*.006;terrain.pitch=bound(terrain.pitch-dy*.006,.17,Math.PI/2);}
    terrain.transform();schedule();
};
canvas.onpointercancel=()=>drag=null;
canvas.onpointerup=e=>{
    const click=drag&&!drag.pan&&drag.dist<4;drag=null;
    if(!click||!grid)return;
    const x=e.offsetX,y=e.offsetY;
    if(picking){
        const i=terrain.pick(x,y);
        if(i<0){note('没有选中可走面，请放大地图后再试。');return;}
        if(points[0]===i){note('请选择不同的终点。');return;}
        points.push(i);routeInfo();draw();
        if(points.length===2){pick(false);planPaths();$('message').hidden=true;}
        else note('已选起点，请点击终点。');
    }else if(!planning){
        let best=16, id;
        for(const [u,v,i] of dots){
            const d=Math.hypot(x-u,y-v);
            if(d<best){best=d;id=i;}
        }
        if(id!==undefined)choose(id);
    }
};
canvas.ondblclick=e=>{
    if(!grid||picking)return;
    const i=terrain.pick(e.offsetX,e.offsetY);
    if(i>=0){setFollow(false);terrain.center=terrain.point(i);refreshCamera();}
};
canvas.onwheel=e=>{
    e.preventDefault();
    if(!grid)return;
    const ratio=Math.exp(-bound(e.deltaY,-180,180)*.0018);
    if(follow)terrain.zoom(ratio);else terrain.zoom(ratio,e.offsetX,e.offsetY);
    schedule();
};
async function openMap(key,record=0) {
    const stamp=++requested;
    setPlay(false);
    const info=allMaps.find(m=>m.key===key);
    if(!info)throw Error('查看器没有此地图的网格，请先导出 '+key);
    $('loading').hidden=false;
    const [data,history]=await Promise.all([info===mapInfo?null:load(key+'.js'),
        !live&&info.runs[record]?load(info.runs[record].file):null]);
    if(stamp!==requested)return;
    $('message').hidden=true;
    const returnToPlan=planning;
    if(planning)changeTab(false);
    if(data){grid=data;terrain.load(grid);} else terrain.home();
    mapInfo=info;points=[];paths=[]; saved=null;
    $('map').value=key; $('mapid').textContent=key;
    $('nodes').textContent=grid.n.toLocaleString()+' 节点';
    $('runs').replaceChildren();
    if(live)option('runs','等待采样…',0);
    else if(!info.runs.length)option('runs','无回放',0);
    else info.runs.forEach((r,i)=>option('runs','记录 '+(i+1)+(r.label?' · '+r.label:r.vaults?' · 提前翻越':r.phases?' · 分层采样':r.rays?' · 含射线':' · 轨迹'),i));
    $('runs').value=record;
    $('floor').min=Math.floor(grid.lo[1]);$('floor').max=Math.ceil(grid.hi[1]);$('floor').value=grid.mid;
    $('weight').value=3;$('weightValue').textContent='3.0';
    $('cases').replaceChildren();option('cases','自定义路线','');
    grid.routes.forEach((r,i)=>option('cases','示例 '+(i+1)+' · 高差 '+Math.abs(terrain.point(r.baseline[0])[1]-terrain.point(r.baseline.at(-1))[1]).toFixed(1)+' m',i));
    $('cases').disabled=!grid.routes.length;
    enable(['risk','weight'],!!terrain.risk);
    if(terrain.risk){
        $('riskLo').textContent=pct(grid.riskBounds[0]);$('riskHi').textContent=pct(grid.riskBounds[1]);
    }
    $('riskNote').textContent=grid.trainingMap?'当前地图参与训练。颜色按本图第 5 至 95 百分位拉伸。':
        '跨地图预测仅供试验，不能据此判断路线是否可通行。';
    bindRun(history);
    risk(false);slice(false);pick(false);
    if(returnToPlan)changeTab(true);
    $('loading').hidden=true;
}
$('map').onchange=()=>openMap($('map').value).catch(error);
$('runs').onchange=()=>openMap(mapInfo.key,+$('runs').value).catch(error);
function normalize(f){
    return [f.sec,f.bots.map(b=>{
        const row=[b.slot,b.life,b.team,b.x,b.y,b.z,b.yaw,b.hp,b.tx,b.ty,b.tz,b.wx,b.wy,b.wz,
            b.clear===null?null:1-b.clear,...(b.hit||[null,null,null]),...b.route.flat()];
        row[30]=b.sx;row[31]=b.sz;
        if(b.phases)row.push(...b.phases);
        return row;
    }),f.flags.map(p=>[p.id,p.team,p.x,p.y,p.z])];
}
async function poll(epoch){
    if(!live||epoch!==liveEpoch)return;
    let delay=300;
    try{
        const resp=await fetch('/api/live?tail=1&after='+liveCursor,{cache:'no-store'});
        if(!resp.ok)throw Error('请检查采样服务的路径和格式。');
        const batch=await resp.json();
        if(epoch!==liveEpoch)return;
        if(batch.map&&batch.map!==mapInfo.key)await openMap(batch.map);
        if(epoch!==liveEpoch)return;
        if(batch.reset){bindRun(null);lastFrame=0;}
        if(batch.frames.length){
            const frames=batch.frames.map(normalize);
            if(!run)bindRun({frames,marks:[],exposure:0,rays:true});
            else{
                run.frames=run.frames.concat(frames).slice(-500);
                $('seek').max=run.frames.at(-1)[0];$('seek').min=run.frames[0][0];
                seek(+$('seek').max,true);
                if(frames.at(-1)[1].some(b=>!$('slot').querySelector('option[value="'+b[0]+'"]')))slots();
            }
            lastFrame=performance.now();$('duration').textContent='实时';
        }
        liveCursor=batch.cursor;
        $('runs').options[0].textContent=lastFrame&&performance.now()-lastFrame<2000?'正在接收':'等待新帧…';
        if(batch.more)delay=50;
    }catch(e){
        if(epoch!==liveEpoch)return;
        note('观测中断，稍后重试。'+e.message);delay=2500;
        $('runs').options[0].textContent='重试中…';
    }
    if(live&&epoch===liveEpoch)setTimeout(()=>poll(epoch),delay);
}
$('live').onclick=()=>{
    if(location.protocol==='file:'){
        note('实时观测需要本机服务。请按照 live.md 启动 live.py，再从 http://127.0.0.1:8765/ 打开。',9000);
        return;
    }
    if(!grid)return;
    if(planning)changeTab(false);
    live=!live;liveCursor=lastFrame=0;
    const epoch=++liveEpoch;
    $('map').disabled=live;toggle('live',live);$('live').innerHTML='<i></i>'+(live?'退出观测':'实时观测');
    openMap(mapInfo.key).then(()=>{if(live&&epoch===liveEpoch)poll(epoch);}).catch(error);
};
openMap(allMaps[0].key).then(()=>{if(location.hash==='#live')$('live').click();}).catch(error);
