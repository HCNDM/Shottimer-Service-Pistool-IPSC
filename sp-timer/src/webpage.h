#pragma once
#include <Arduino.h>

// Single-page phone/tablet app, fully self-contained (works on the hotspot without internet).
static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="nl"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>Shot timer</title>
<style>
:root{--bg:#111;--fg:#eee;--mut:#999;--card:#1c1c1c;--acc:#0a5aa0;--line:#333}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font-family:system-ui,sans-serif}
nav{display:flex;overflow-x:auto;background:#000;position:sticky;top:0;z-index:2}
nav a{padding:14px 14px;color:var(--mut);text-decoration:none;white-space:nowrap;font-size:15px}
nav a.on{color:#fff;border-bottom:3px solid var(--acc)}
main{padding:12px;max-width:900px;margin:auto}
.card{background:var(--card);border-radius:10px;padding:12px;margin-bottom:12px}
h2{margin:4px 0 10px;font-size:18px}.mut{color:var(--mut);font-size:13px}
table{width:100%;border-collapse:collapse;font-size:14px}td,th{padding:6px 4px;border-bottom:1px solid var(--line);text-align:left}
th{color:var(--mut);font-weight:normal}td.r,th.r{text-align:right}
button,.btn{background:var(--acc);color:#fff;border:0;border-radius:8px;padding:10px 14px;font-size:15px;cursor:pointer;text-decoration:none;display:inline-block}
button.red{background:#8c0000}button.sm{padding:4px 8px;font-size:13px}
input,select,textarea{width:100%;background:#000;color:#fff;border:1px solid var(--line);border-radius:6px;padding:8px;font-size:15px}
label{display:block;margin:8px 0 3px;color:var(--mut);font-size:13px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(180px,1fr));gap:8px}
#live{position:fixed;inset:0;top:46px;display:flex;flex-direction:column;align-items:center;justify-content:center;text-align:center;transition:background .2s}
#lvTop{font-size:4vh;opacity:.85}#lvLabel{font-size:8vh;font-weight:bold}
#lvBig{font-size:30vh;font-weight:bold;font-variant-numeric:tabular-nums;line-height:1}
#lvInfo{font-size:4vh;opacity:.85;margin-top:1vh}
canvas{width:100%;height:220px;background:#000;border-radius:8px}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.splits{font-size:12px;color:var(--mut)}
</style></head><body>
<nav id="nav"></nav><main id="app"></main>
<script>
const $=s=>document.querySelector(s);
const T=[['live','Live'],['hist','Historie'],['stats','Statistiek'],['match','Uitslagen'],['disc','Disciplines'],['set','Instellingen'],['upd','Update']];
let timer=null;
function nav(){const h=location.hash.slice(1)||'live';$('#nav').innerHTML=T.map(t=>`<a href="#${t[0]}" class="${t[0]==h?'on':''}">${t[1]}</a>`).join('');
 clearInterval(timer);timer=null;$('#app').innerHTML='';({live,hist,stats,match,disc,set,upd})[h]();}
window.onhashchange=nav;
const f2=ms=>(ms/1000).toFixed(2);
const dt=e=>e?new Date(e*1000).toLocaleString('nl-NL',{day:'2-digit',month:'2-digit',hour:'2-digit',minute:'2-digit'}):'-';
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
async function J(u){return (await fetch(u)).json()}
async function P(u,d){return fetch(u,{method:'POST',body:new URLSearchParams(d||{})})}

/* ---------- Live big screen ---------- */
function live(){
 $('#app').innerHTML='<div id="live"><div id="lvTop"></div><div id="lvLabel"></div><div id="lvBig"></div><div id="lvInfo"></div></div>';
 let s=null,t0=0;
 const draw=()=>{if(!s)return;const d=performance.now()-t0;let big=s.big||'';
  if(s.remain!==undefined&&s.remain>0){let r=Math.max(0,s.remain-d);big=s.tenths?(Math.ceil(r/100)/10).toFixed(1):String(Math.ceil(r/1000));}
  if(s.elapsed!==undefined)big=f2(s.elapsed+d);
  $('#live').style.background=s.bg||'#111';$('#lvTop').textContent=s.top||'';$('#lvLabel').textContent=s.label||'';
  $('#lvBig').textContent=big;$('#lvInfo').textContent=s.info||'';};
 const poll=async()=>{try{s=await J('/api/live');t0=performance.now();}catch(e){}};
 poll();timer=setInterval(()=>{poll();},300);(function loop(){if(location.hash.slice(1)=='live'||!location.hash){draw();requestAnimationFrame(loop);}})();
}

/* ---------- History ---------- */
async function hist(){
 const h=await J('/api/history');
 let html=`<div class="card"><div class="row"><a class="btn" href="/api/history.csv">Download CSV</a>
 <button class="red" onclick="if(confirm('Alle historie wissen?'))P('/api/history/clear').then(nav)">Alles wissen</button>
 <span class="mut">${h.length} strings</span></div></div><div class="card"><table><tr><th>Datum</th><th>Drill</th><th class="r">#</th><th class="r">1e</th><th class="r">Totaal</th><th class="r">HF</th><th></th></tr>`;
 for(const r of h){const n=r.t.length,tot=n?r.t[n-1]:0,sp=r.t.map((v,i)=>f2(i?v-r.t[i-1]:v)).join('  ');
  html+=`<tr><td>${dt(r.epoch)}</td><td>${esc(r.name)}</td><td class="r">${n}</td><td class="r">${n&&!(r.flags&1)?f2(r.t[0]):'-'}</td>
  <td class="r"><b>${f2(tot)}</b></td><td class="r">${r.points&&tot?(r.points/(tot/1000)).toFixed(2):''}</td>
  <td class="r"><button class="sm red" onclick="P('/api/history/delete',{seq:${r.seq}}).then(nav)">x</button></td></tr>
  <tr><td colspan="7" class="splits">splits: ${sp||'-'}</td></tr>`;}
 $('#app').innerHTML=html+'</table></div>';
}

/* ---------- Statistics with charts ---------- */
function chart(cv,sets){const W=cv.width=cv.clientWidth*2,H=cv.height=cv.clientHeight*2,c=cv.getContext('2d');c.clearRect(0,0,W,H);
 const all=sets.flatMap(s=>s.v);if(!all.length)return;let mn=Math.min(...all),mx=Math.max(...all);if(mx==mn){mx+=100;mn-=100;}
 const n=Math.max(...sets.map(s=>s.v.length)),px=i=>50+i*(W-70)/Math.max(1,n-1),py=v=>H-30-(v-mn)*(H-60)/(mx-mn);
 c.strokeStyle='#333';c.fillStyle='#999';c.font='22px sans-serif';
 for(let k=0;k<=4;k++){const v=mn+(mx-mn)*k/4,y=py(v);c.beginPath();c.moveTo(45,y);c.lineTo(W-10,y);c.stroke();c.fillText(f2(v),0,y+7);}
 for(const s of sets){c.strokeStyle=s.c;c.lineWidth=3;c.beginPath();s.v.forEach((v,i)=>i?c.lineTo(px(i),py(v)):c.moveTo(px(i),py(v)));c.stroke();
  c.fillStyle=s.c;s.v.forEach((v,i)=>{c.beginPath();c.arc(px(i),py(v),5,0,7);c.fill();});}}
async function stats(){
 const h=(await J('/api/history')).reverse();const names=[...new Set(h.map(r=>r.name))];
 $('#app').innerHTML=`<div class="card"><label>Drill</label><select id="sd">${names.map(n=>`<option>${esc(n)}</option>`).join('')}</select></div>
 <div class="card"><h2>Totaal (blauw) en 1e schot (groen)</h2><canvas id="cv"></canvas></div><div class="card" id="sum"></div>`;
 const show=()=>{const n=$('#sd').value,rs=h.filter(r=>r.name==n&&r.t.length);const tot=rs.map(r=>r.t[r.t.length-1]),fs=rs.filter(r=>!(r.flags&1)).map(r=>r.t[0]);
  const avg=a=>a.length?a.reduce((x,y)=>x+y,0)/a.length:0,spl=rs.filter(r=>r.t.length>1).map(r=>(r.t[r.t.length-1]-r.t[0])/(r.t.length-1));
  chart($('#cv'),[{v:tot,c:'#39f'},{v:fs,c:'#3c6'}]);
  $('#sum').innerHTML=rs.length?`<div class="grid"><div>Strings<br><b>${rs.length}</b></div><div>Beste<br><b>${f2(Math.min(...tot))}</b></div>
  <div>Gemiddeld<br><b>${f2(avg(tot))}</b></div><div>1e schot gem.<br><b>${fs.length?f2(avg(fs)):'-'}</b></div><div>Split gem.<br><b>${spl.length?f2(avg(spl)):'-'}</b></div></div>`:'Geen data';};
 if(names.length){$('#sd').onchange=show;show();}else $('#sum').textContent='Nog geen historie';
}

/* ---------- Match results ---------- */
async function match(){
 const m=await J('/api/matches');
 let html=`<div class="card"><div class="row"><a class="btn" href="/api/matches.csv">Download CSV</a>
 <button class="red" onclick="if(confirm('Alle uitslagen wissen?'))P('/api/matches/clear').then(nav)">Alles wissen</button></div></div><div class="card"><table>
 <tr><th>Datum</th><th>Discipline</th><th>Series</th><th class="r">Totaal</th><th></th></tr>`;
 for(const r of m)html+=`<tr><td>${dt(r.epoch)}</td><td>${esc(r.name)}</td><td>${r.s.join(' / ')}</td><td class="r"><b>${r.total}</b></td>
 <td class="r"><button class="sm red" onclick="P('/api/matches/delete',{seq:${r.seq}}).then(nav)">x</button></td></tr>`;
 $('#app').innerHTML=html+'</table>'+(m.length?'':'<p class="mut">Nog geen uitslagen. Zet "Score invoeren" aan bij een discipline.</p>')+'</div>';
}

/* ---------- Discipline builder ---------- */
async function disc(){
 const D=await J('/api/disc');
 let html='';
 D.forEach((d,i)=>{html+=discForm(d,i)});
 html+=discForm({name:'Nieuwe discipline',load:60,att:3,rec:3,tone:1,scoring:0,series:[{label:'25 m',info:'5 schoten',windows:1,fire:10}]},-1);
 $('#app').innerHTML=html+`<p class="mut">Series: één regel per serie: <b>afstand | info | vensters | vuurtijd (s)</b><br>
 Bijv. "15 m | Rechter schijf - 2 schoten | 3 | 3". Herstel = pauze tussen vensters.</p>`;
}
function discForm(d,i){const lines=d.series.map(s=>`${s.label} | ${s.info} | ${s.windows} | ${s.fire}`).join('\n');
 return `<div class="card"><h2>${i<0?'+ Nieuwe discipline':esc(d.name)}</h2><form onsubmit="return saveDisc(this,${i})">
 <div class="grid"><div><label>Naam</label><input name="name" value="${esc(d.name)}" maxlength="19"></div>
 <div><label>Laadtijd (s)</label><input name="load" type="number" min="0" max="250" value="${d.load}"></div>
 <div><label>Attentie (s)</label><input name="att" type="number" min="1" max="10" value="${d.att}"></div>
 <div><label>Herstel tussen vensters (s)</label><input name="rec" type="number" min="1" max="30" value="${d.rec}"></div>
 <div><label>Attentietoon</label><select name="tone"><option value="1" ${d.tone?'selected':''}>Aan</option><option value="0" ${d.tone?'':'selected'}>Uit</option></select></div>
 <div><label>Score invoeren</label><select name="scoring"><option value="1" ${d.scoring?'selected':''}>Aan</option><option value="0" ${d.scoring?'':'selected'}>Uit</option></select></div></div>
 <label>Series (max 8)</label><textarea name="series" rows="${Math.max(3,d.series.length+1)}">${esc(lines)}</textarea>
 <div class="row" style="margin-top:8px"><button>${i<0?'Toevoegen':'Opslaan'}</button>
 ${i>0?`<button type="button" class="red" onclick="if(confirm('Verwijderen?'))P('/api/disc/delete',{i:${i}}).then(nav)">Verwijderen</button>`:''}</div></form></div>`;}
async function saveDisc(f,i){const d=Object.fromEntries(new FormData(f));d.i=i;await P('/api/disc',d);nav();return false;}

/* ---------- Settings ---------- */
async function set(){
 const F=await J('/api/settings');const groups=[...new Set(F.map(f=>f.g))];
 let html='<form id="sf">';
 for(const g of groups){html+=`<div class="card"><h2>${g}</h2><div class="grid">`;
  for(const f of F.filter(x=>x.g==g)){html+=`<div><label>${f.l}</label>`;
   if(f.o){html+=`<select name="${f.k}">`+f.o.split('|').map((o,idx)=>{const p=o.split(':'),v=p.length>1?p[0]:idx,l=p.length>1?p[1]:o;
     return `<option value="${v}" ${v==f.v?'selected':''}>${l}</option>`}).join('')+'</select>';}
   else html+=`<input name="${f.k}" type="number" min="${f.min}" max="${f.max}" step="${f.st}" value="${f.v}">`;
   html+='</div>';}
  html+='</div></div>';}
 $('#app').innerHTML=html+`<button>Opslaan</button> <span class="mut" id="msg"></span></form>`;
 $('#sf').onsubmit=async e=>{e.preventDefault();await P('/api/settings',Object.fromEntries(new FormData($('#sf'))));
  $('#msg').textContent='Opgeslagen (wordt toegepast zodra er geen timer loopt)';};
}

/* ---------- Firmware update ---------- */
async function upd(){
 const i=await J('/api/info');
 $('#app').innerHTML=`<div class="card"><h2>Firmware</h2><p>Huidige versie: <b>${i.version}</b><br>Batterij: ${i.batt} (${(i.mv/1000).toFixed(2)} V)<br>Adres: ${i.ip}</p>
 <label>Nieuw firmwarebestand (.pio/build/t-embed/firmware.bin)</label><input type="file" id="fw" accept=".bin">
 <p><button onclick="doUpd()">Uploaden</button></p><p id="st" class="mut"></p></div>
 <div class="card mut">Of vanuit VS Code: kies de omgeving <b>t-embed-ota</b> en klik Upload.</div>`;
}
function doUpd(){const f=$('#fw').files[0];if(!f)return;const x=new XMLHttpRequest(),fd=new FormData();fd.append('fw',f);
 x.upload.onprogress=e=>$('#st').textContent='Uploaden: '+Math.round(e.loaded*100/e.total)+'%';
 x.onload=()=>$('#st').textContent=x.status==200?'Klaar - het apparaat herstart.':'Mislukt: '+x.responseText;
 x.open('POST','/update');x.send(fd);}
nav();
</script></body></html>)HTML";
