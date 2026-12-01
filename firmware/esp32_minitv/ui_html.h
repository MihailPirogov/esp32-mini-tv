#pragma once
// web UI page (Russian), served at http://minitv.local/
static const char UI_HTML[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>МЭТР ТВ</title><style>
body{font-family:system-ui,sans-serif;margin:0;background:#f4f5f8;color:#14213d}h1{background:#14213d;color:#fff;margin:0;padding:14px 16px;font-size:20px}
.c{background:#fff;margin:12px;padding:12px 14px;border-radius:12px;box-shadow:0 1px 3px #0002}h2{font-size:16px;margin:4px 0 10px;color:#c1272d}
label{display:flex;justify-content:space-between;align-items:center;margin:8px 0;gap:10px}input[type=range]{flex:1}input[type=text],input[type=password],select{width:100%;padding:8px;font-size:16px;box-sizing:border-box}
button{padding:9px 14px;font-size:15px;border:0;border-radius:8px;background:#14213d;color:#fff;margin:4px 4px 4px 0}button.r{background:#c1272d}
table{width:100%;font-size:14px}td{padding:3px 0}.v{text-align:right;font-weight:600}.n{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid #eee;padding:6px 0}small{color:#666}
</style></head><body><h1>МЭТР ТВ · мини-телевизор</h1>
<div class="c"><h2>Состояние</h2><table id="st"></table></div>
<div class="c"><h2>Эффект старого ТВ</h2>
<label>Эффект включён <input type="checkbox" id="fx"></label>
<label>Снег <input type="range" id="snow" min="0" max="10"><span id="snow_v"></span></label>
<label>Толщина полосы <input type="range" id="band" min="0" max="16"><span id="band_v"></span></label>
<label>Строки развёртки <input type="checkbox" id="scan"></label></div>
<div class="c"><h2>Логотип</h2><label>Показывать <input type="checkbox" id="logo"></label>
<label>X <input type="range" id="lx" min="0" max="244"><span id="lx_v"></span></label>
<label>Y <input type="range" id="ly" min="0" max="204"><span id="ly_v"></span></label></div>
<div class="c"><h2>Температура</h2><label>Показывать <input type="checkbox" id="tp"></label>
<label>X <input type="range" id="tx" min="0" max="272"><span id="tx_v"></span></label>
<label>Y <input type="range" id="ty" min="0" max="232"><span id="ty_v"></span></label>
<label>Размер <input type="range" id="ts" min="2" max="8"><span id="ts_v"></span></label>
<label>Фон <input type="checkbox" id="tb"></label>
<label>Затемнение <input type="range" id="ta" min="0" max="100"><span id="ta_v"></span></label>
<small>С metr12.ru, обновление раз в 10 минут. Значение с одним знаком после запятой. Фон — тёмная полупрозрачная плашка.</small></div>
<div class="c"><h2>Видео</h2><label>Буфер, с <input type="range" id="tgt" min="3" max="9"><span id="tgt_v"></span></label>
<label>Источник <select id="um"><option value="0">Локальная сеть</option><option value="1">Внешний адрес</option><option value="2">Свой URL</option></select></label>
<input type="text" id="url" placeholder="http://.../stream.mjpg"><small>Смена источника переподключает поток без перезагрузки.</small></div>
<div class="c"><h2>Звук</h2><label>Громкость <input type="range" id="vol" min="0" max="100"><span id="vol_v"></span></label><label>Без звука <input type="checkbox" id="mute"></label><label>Шум при обрывах <input type="checkbox" id="hiss"></label><label>Громкость шума <input type="range" id="hv" min="0" max="100"><span id="hv_v"></span></label><label>AV сдвиг, мс <input type="range" id="avo" min="-2000" max="2000" step="20"><span id="avo_v"></span></label><small>+ звук позже, − раньше</small><small id="ast"></small></div>
<div class="c"><h2>Wi-Fi сети</h2><div id="nets"></div>
<input type="text" id="ns" placeholder="Имя сети (SSID)"><input type="password" id="np" placeholder="Пароль"><button onclick="addNet()">Добавить</button><br><small>Максимум 5 сетей. Новая сеть используется при следующем подключении.</small></div>
<div class="c"><button class="r" onclick="if(confirm('Перезагрузить?'))post('/api/reboot',{})">Перезагрузить</button></div>
<script>
const ids=['fx','snow','band','scan','logo','lx','ly','tgt','um','url','vol','mute','hiss','avo','hv','tp','tx','ty','ts','tb','ta'];let t;
function post(u,o){return fetch(u,{method:'POST',body:new URLSearchParams(o)})}
function val(e){return e.type=='checkbox'?(e.checked?1:0):e.value}
function save(){clearTimeout(t);t=setTimeout(()=>{let o={};ids.forEach(i=>o[i]=val(document.getElementById(i)));post('/api/config',o)},250)}
function lbl(){ids.forEach(i=>{let v=document.getElementById(i+'_v');if(v)v.textContent=document.getElementById(i).value})}
async function load(){let c=await (await fetch('/api/config')).json();ids.forEach(i=>{let e=document.getElementById(i);if(e.type=='checkbox')e.checked=!!c[i];else e.value=c[i]});lbl();
 let h='';c.nets.forEach(n=>h+=`<div class="n"><span>${n.replace(/</g,'&lt;')}</span><button class="r" onclick="delNet(this.dataset.s)" data-s="${n.replace(/"/g,'&quot;')}">Удалить</button></div>`);document.getElementById('nets').innerHTML=h||'<small>нет</small>'}
async function st(){try{let s=await (await fetch('/api/status')).json();let u=s.up,d=Math.floor(u/86400),hh=Math.floor(u%86400/3600),m=Math.floor(u%3600/60);
 document.getElementById('st').innerHTML=`<tr><td>IP</td><td class=v>${s.ip} · minitv.local</td></tr><tr><td>Wi-Fi</td><td class=v>${s.ssid} (${s.rssi} dBm)</td></tr><tr><td>Кадров/с</td><td class=v>${s.fps.toFixed(1)}</td></tr><tr><td>Буфер</td><td class=v>${s.buf.toFixed(1)} с · ${s.frames} кадров</td></tr><tr><td>Перебуферизаций</td><td class=v>${s.rebuf} · пропущено ${s.drops}</td></tr><tr><td>Звук</td><td class=v>${s.aplay?'играет':'нет'} · буфер ${s.abuf.toFixed(1)} с · рассинхрон ${s.averr} мс</td></tr><tr><td>Работает</td><td class=v>${d}д ${hh}ч ${m}м</td></tr><tr><td>Свободно PSRAM</td><td class=v>${Math.round(s.psram/1024)} КБ</td></tr>`}catch(e){}}
async function addNet(){await post('/api/wifi/add',{s:ns.value,p:np.value});ns.value='';np.value='';load()}
async function delNet(s){if(confirm('Удалить '+s+'?')){await post('/api/wifi/del',{s});load()}}
ids.forEach(i=>{let e=document.getElementById(i);e.addEventListener('input',()=>{lbl();save()});e.addEventListener('change',save)});
load();st();setInterval(st,2000);
</script></body></html>)HTML";
