"""Giao dien giam sat va dieu khien tai cho tren Gateway (T10).

Chay cung gateway.py (tu dong bat o http://localhost:8080). Dashboard va dieu khien
local dung du lieu Gateway; Virtual Assistant can Internet va GEMINI_API_KEY.
"""
import json
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlsplit

PAGE = r"""<!doctype html>
<html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Greenhouse · Gateway</title>
<style>
:root{
 --bg:#f4f6f5;--panel:#ffffff;--panel2:#f8faf9;--line:#e3e8e6;--text:#15201b;--muted:#64726c;
 --brand:#1f8a5b;--brand-2:#e8f5ee;--blue:#2f6fd6;--blue-2:#e9f0fc;--amber:#d9822b;--amber-2:#fdf1e4;
 --red:#d64545;--red-2:#fdecec;--violet:#7b5cd6;--violet-2:#f1edfc;--shadow:0 1px 2px rgba(16,24,20,.06),0 4px 16px rgba(16,24,20,.05);
 --radius:14px;
}
@media (prefers-color-scheme:dark){:root{
 --bg:#0f1513;--panel:#161e1b;--panel2:#1b2521;--line:#26322d;--text:#e6eeea;--muted:#8fa199;
 --brand:#3cc184;--brand-2:#173126;--blue:#6aa0ff;--blue-2:#1a2640;--amber:#f0a253;--amber-2:#35271a;
 --red:#ff7a7a;--red-2:#3a1f1f;--violet:#a68cff;--violet-2:#251f3a;--shadow:0 1px 2px rgba(0,0,0,.4);
}}
*{box-sizing:border-box}
body{margin:0;background:var(--bg);color:var(--text);font:14px/1.45 "Segoe UI",Roboto,system-ui,sans-serif}
svg{display:block}
/* ---------- header ---------- */
header{position:sticky;top:0;z-index:5;background:var(--panel);border-bottom:1px solid var(--line);
 display:flex;align-items:center;gap:16px;padding:12px 24px;flex-wrap:wrap}
.brand{display:flex;align-items:center;gap:12px;margin-right:auto}
.logo{width:38px;height:38px;border-radius:10px;background:var(--brand);display:grid;place-items:center;color:#fff}
.brand h1{font-size:17px;margin:0;font-weight:650;letter-spacing:.2px}
.brand small{display:block;color:var(--muted);font-size:12px}
.pills{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.pill{display:flex;align-items:center;gap:7px;padding:6px 11px;border-radius:999px;background:var(--panel2);
 border:1px solid var(--line);font-size:12.5px;color:var(--muted);white-space:nowrap}
.pill b{color:var(--text);font-weight:600}
.dot{width:8px;height:8px;border-radius:50%;background:#9aa6a1}
.dot.ok{background:var(--brand);box-shadow:0 0 0 3px var(--brand-2)}
.dot.bad{background:var(--red);box-shadow:0 0 0 3px var(--red-2)}
#clock{font-variant-numeric:tabular-nums}
/* ---------- layout ---------- */
main{max-width:1400px;margin:0 auto;padding:20px 24px 28px;display:grid;gap:16px;
 grid-template-columns:repeat(12,1fr)}
.card{background:var(--panel);border:1px solid var(--line);border-radius:var(--radius);box-shadow:var(--shadow);padding:16px 18px;min-width:0}
.span-12{grid-column:span 12}.span-8{grid-column:span 8}.span-4{grid-column:span 4}
.kpis{grid-column:span 12;display:grid;gap:16px;grid-template-columns:repeat(5,1fr)}
.controls{grid-column:span 4}
@media (max-width:1180px){.kpis{grid-template-columns:repeat(3,1fr)}.controls{grid-column:span 12}
 .span-8,.span-4{grid-column:span 12}}
@media (max-width:640px){main{padding:14px;gap:12px}.kpis{grid-template-columns:repeat(2,1fr);gap:12px}header{padding:10px 14px}}
.card-h{display:flex;align-items:center;justify-content:space-between;margin-bottom:12px;gap:8px}
.card-h h2{font-size:14px;margin:0;font-weight:650}
.sub{color:var(--muted);font-size:12px}
/* ---------- KPI ---------- */
.kpi{display:flex;flex-direction:column;gap:6px;padding:14px 16px}
.kpi-top{display:flex;align-items:center;gap:8px;color:var(--muted);font-size:12.5px;font-weight:500}
.ico{width:28px;height:28px;border-radius:8px;display:grid;place-items:center;flex:none}
.ico.t{background:var(--red-2);color:var(--red)}.ico.h{background:var(--blue-2);color:var(--blue)}
.ico.l{background:var(--amber-2);color:var(--amber)}.ico.s{background:var(--brand-2);color:var(--brand)}
.ico.a{background:var(--violet-2);color:var(--violet)}
.kpi-val{font-size:30px;font-weight:650;letter-spacing:-.5px;font-variant-numeric:tabular-nums;line-height:1.1}
.kpi-val span{font-size:14px;font-weight:500;color:var(--muted);margin-left:3px;letter-spacing:0}
.tag{align-self:flex-start;font-size:11.5px;font-weight:600;padding:2px 8px;border-radius:999px;background:var(--panel2);color:var(--muted)}
.tag.ok{background:var(--brand-2);color:var(--brand)}.tag.warn{background:var(--amber-2);color:var(--amber)}
.tag.bad{background:var(--red-2);color:var(--red)}.tag.info{background:var(--blue-2);color:var(--blue)}
.spark{height:34px;margin-top:2px}
.conf{height:6px;border-radius:99px;background:var(--panel2);overflow:hidden;margin-top:6px}
.conf i{display:block;height:100%;width:0;background:var(--violet);border-radius:99px;transition:width .4s}
/* ---------- controls ---------- */
.seg{display:grid;grid-template-columns:1fr 1fr;background:var(--panel2);border:1px solid var(--line);border-radius:10px;padding:3px;margin-bottom:12px}
.seg button{border:0;background:transparent;color:var(--muted);font:inherit;font-weight:600;padding:7px;border-radius:8px;cursor:pointer}
.seg button.act{background:var(--panel);color:var(--text);box-shadow:var(--shadow)}
.seg button.act.auto{color:var(--brand)}
.dev{display:flex;align-items:center;gap:10px;padding:9px 0;border-top:1px solid var(--line)}
.dev:first-of-type{border-top:0}
.dev .name{flex:1}.dev .name b{display:block;font-weight:600}.dev .name small{color:var(--muted);font-size:12px}
.sw{position:relative;width:44px;height:24px;border-radius:99px;border:0;background:#c9d2ce;cursor:pointer;transition:background .2s;flex:none}
.sw::after{content:"";position:absolute;top:3px;left:3px;width:18px;height:18px;border-radius:50%;background:#fff;transition:transform .2s;box-shadow:0 1px 2px rgba(0,0,0,.2)}
.sw.on{background:var(--brand)}.sw.on::after{transform:translateX(20px)}
.sw:disabled{opacity:.5;cursor:not-allowed}
.rule{margin-top:5px;font-size:12px;color:var(--muted);display:grid;gap:2px}
.rule div{display:flex;gap:6px;align-items:baseline}.rule em{font-style:normal;font-weight:600;min-width:28px}
.rule .met{color:var(--text)}.rule .met em.on{color:var(--brand)}.rule .met em.off{color:var(--red)}
.rule .met::after{content:'✓';color:var(--brand);font-weight:700;margin-left:2px}
.state{font-size:12px;font-weight:700;padding:4px 10px;border-radius:999px;flex:none;align-self:flex-start;margin-top:2px}
.state.on{background:var(--brand-2);color:var(--brand)}.state.off{background:var(--panel2);color:var(--muted);border:1px solid var(--line)}
.auto .sw,.auto .name small{display:none}.manual .state,.manual .rule{display:none}
.dev{align-items:flex-start}.dev .ico{margin-top:2px}.sw{margin-top:4px}
.hint{margin-top:10px;font-size:12px;color:var(--muted);background:var(--panel2);border-radius:8px;padding:8px 10px;display:flex;gap:6px}
/* ---------- chart ---------- */
.legend{display:flex;gap:14px;flex-wrap:wrap;font-size:12px;color:var(--muted)}
.legend i{display:inline-block;width:10px;height:3px;border-radius:2px;margin-right:5px;vertical-align:middle}
#chart{width:100%;height:240px}
#chart text{fill:var(--muted);font-size:11px}
/* ---------- today ---------- */
.stats{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.stat{background:var(--panel2);border-radius:10px;padding:10px 12px}
.stat small{color:var(--muted);font-size:12px}.stat b{display:block;font-size:20px;font-variant-numeric:tabular-nums}
.dist{display:flex;height:8px;border-radius:99px;overflow:hidden;background:var(--panel2);margin:14px 0 6px}
.dist i{height:100%}
/* ---------- assistant ---------- */
.chat-h{display:flex;align-items:center;gap:12px;margin-bottom:12px}
.avatar{width:36px;height:36px;border-radius:50%;background:var(--violet-2);color:var(--violet);display:grid;place-items:center;flex:none}
.chips{display:flex;gap:8px;flex-wrap:wrap;margin-bottom:12px}
.chip{border:1px solid var(--line);background:var(--panel2);color:var(--text);border-radius:999px;padding:6px 12px;font:inherit;font-size:12.5px;cursor:pointer}
.chip:hover{border-color:var(--brand);color:var(--brand)}
#chatlog{display:flex;flex-direction:column;gap:10px;min-height:160px;max-height:380px;overflow:auto;padding:4px 2px 12px}
.msg{display:flex;gap:8px;max-width:80%}
.msg.user{align-self:flex-end;flex-direction:row-reverse}
.bubble{padding:10px 13px;border-radius:14px;white-space:pre-wrap;overflow-wrap:anywhere;line-height:1.5}
.msg.assistant .bubble{background:var(--panel2);border:1px solid var(--line);border-top-left-radius:4px}
.msg.user .bubble{background:var(--brand);color:#fff;border-top-right-radius:4px}
.msg.err .bubble{background:var(--red-2);color:var(--red);border-color:transparent}
.typing span{display:inline-block;width:6px;height:6px;margin:0 2px;border-radius:50%;background:var(--muted);animation:b 1s infinite}
.typing span:nth-child(2){animation-delay:.15s}.typing span:nth-child(3){animation-delay:.3s}
@keyframes b{0%,80%,100%{opacity:.3;transform:translateY(0)}40%{opacity:1;transform:translateY(-3px)}}
.composer{display:flex;gap:8px;align-items:flex-end;border:1px solid var(--line);border-radius:12px;padding:6px 6px 6px 12px;background:var(--panel2)}
.composer:focus-within{border-color:var(--brand)}
#question{flex:1;border:0;background:transparent;color:var(--text);font:inherit;resize:none;min-height:24px;max-height:140px;padding:6px 0;outline:0}
#sendchat{width:38px;height:38px;border-radius:10px;border:0;background:var(--brand);color:#fff;display:grid;place-items:center;cursor:pointer;flex:none}
#sendchat:disabled{opacity:.5;cursor:wait}
/* ---------- toast / footer ---------- */
#toast{position:fixed;right:20px;bottom:20px;display:flex;flex-direction:column;gap:8px;z-index:20}
.toast{background:var(--text);color:var(--panel);padding:10px 14px;border-radius:10px;box-shadow:var(--shadow);font-size:13px;max-width:340px;animation:in .2s}
.toast.err{background:var(--red);color:#fff}
@keyframes in{from{opacity:0;transform:translateY(6px)}}
footer{max-width:1400px;margin:0 auto;padding:0 24px 24px;color:var(--muted);font-size:12px;display:flex;justify-content:space-between;flex-wrap:wrap;gap:8px}
</style></head><body>

<header>
 <div class="brand">
  <div class="logo"><svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M11 20A7 7 0 0 1 9.8 6.1C15.5 5 17 4.48 19 2c1 2 2 4.18 2 8 0 5.5-4.78 10-10 10Z"/><path d="M2 21c0-3 1.85-5.36 5.08-6C9.5 14.52 12 13 13 12"/></svg></div>
  <div><h1>Smart Greenhouse</h1><small>Gateway cục bộ · giám sát &amp; điều khiển</small></div>
 </div>
 <div class="pills">
  <span class="pill"><span class="dot" id="d_node"></span>Node <b id="p_node">--</b></span>
  <span class="pill"><span class="dot" id="d_mqtt"></span>CoreIOT <b id="p_mqtt">--</b></span>
  <span class="pill">Chế độ <b id="p_mode">--</b></span>
  <span class="pill" id="clock">--:--:--</span>
 </div>
</header>

<main>
 <section class="kpis">
  <div class="card kpi">
   <div class="kpi-top"><div class="ico t"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M14 4v10.54a4 4 0 1 1-4 0V4a2 2 0 0 1 4 0Z"/></svg></div>Nhiệt độ</div>
   <div class="kpi-val" id="v_temp">--<span>°C</span></div><span class="tag" id="t_temp">--</span>
   <svg class="spark" id="s_temp" preserveAspectRatio="none"></svg>
  </div>
  <div class="card kpi">
   <div class="kpi-top"><div class="ico h"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M12 22a7 7 0 0 0 7-7c0-2-1-3.9-3-5.5s-3.5-4-4-6.5c-.5 2.5-2 4.9-4 6.5C6 11.1 5 13 5 15a7 7 0 0 0 7 7z"/></svg></div>Độ ẩm không khí</div>
   <div class="kpi-val" id="v_humi">--<span>%</span></div><span class="tag" id="t_humi">--</span>
   <svg class="spark" id="s_humi" preserveAspectRatio="none"></svg>
  </div>
  <div class="card kpi">
   <div class="kpi-top"><div class="ico l"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4"/></svg></div>Ánh sáng</div>
   <div class="kpi-val" id="v_light">--<span>%</span></div><span class="tag" id="t_light">--</span>
   <svg class="spark" id="s_light" preserveAspectRatio="none"></svg>
  </div>
  <div class="card kpi">
   <div class="kpi-top"><div class="ico s"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M7 20h10"/><path d="M10 20c5.5-2.5.8-6.4 3-10"/><path d="M9.5 9.4c1.1.8 1.8 2.2 2.3 3.7-2 .4-3.5.4-4.8-.3-1.2-.6-2.3-1.9-3-4.2 2.8-.5 4.4 0 5.5.8z"/><path d="M14.1 6a7 7 0 0 0-1.1 4c1.9-.1 3.3-.6 4.3-1.4 1-1 1.6-2.3 1.7-4.6-2.7.1-4 1-4.9 2z"/></svg></div>Độ ẩm đất <small class="sub">· BLE</small></div>
   <div class="kpi-val" id="v_soil">--<span>%</span></div><span class="tag" id="t_soil">--</span>
   <svg class="spark" id="s_soil" preserveAspectRatio="none"></svg>
  </div>
  <div class="card kpi">
   <div class="kpi-top"><div class="ico a"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><rect x="4" y="4" width="16" height="16" rx="2"/><rect x="9" y="9" width="6" height="6"/><path d="M9 1v3M15 1v3M9 20v3M15 20v3M20 9h3M20 14h3M1 9h3M1 14h3"/></svg></div>Dự báo AI (10 phút)</div>
   <div class="kpi-val" id="v_ai" style="font-size:24px">--</div><span class="tag" id="t_ai">--</span>
   <div class="sub" style="margin-top:4px">Độ tin cậy <b id="v_conf">--</b></div>
   <div class="conf"><i id="b_conf"></i></div>
  </div>
 </section>


 <section class="card span-8">
  <div class="card-h"><div><h2>Diễn biến vi khí hậu</h2><span class="sub">Thời gian thực · từ khi mở trang (tối đa 15 phút)</span></div>
   <div class="legend"><span><i style="background:var(--red)"></i>Nhiệt độ (°C)</span><span><i style="background:var(--blue)"></i>Độ ẩm (%)</span><span><i style="background:var(--amber)"></i>Ánh sáng (%)</span><span><i style="background:var(--brand)"></i>Đất (%)</span></div></div>
  <svg id="chart"></svg>
 </section>
 <section class="card controls manual" id="controls">
  <div class="card-h"><h2>Điều khiển</h2><span class="sub" id="ctl_note"></span></div>
  <div class="seg" role="group" aria-label="Chế độ">
   <button id="m_auto" onclick="setMode('auto')">Tự động</button>
   <button id="m_manual" onclick="setMode('manual')">Thủ công</button>
  </div>
  <div class="dev"><div class="ico s"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 22a7 7 0 0 0 7-7c0-2-1-3.9-3-5.5s-3.5-4-4-6.5c-.5 2.5-2 4.9-4 6.5C6 11.1 5 13 5 15a7 7 0 0 0 7 7z"/></svg></div>
   <div class="name"><b>Máy bơm</b><small id="n_pump">--</small><div class="rule" id="r_pump"></div></div><span class="state off" id="st_pump">TẮT</span><button class="sw" id="sw_pump" aria-label="Máy bơm" onclick="toggle('pump')"></button></div>
  <div class="dev"><div class="ico h"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 12c-3-5-1-9 2-9 2 0 3 2 1 5M12 12c5-3 9-1 9 2 0 2-2 3-5 1M12 12c3 5 1 9-2 9-2 0-3-2-1-5M12 12c-5 3-9 1-9-2 0-2 2-3 5-1"/></svg></div>
   <div class="name"><b>Quạt</b><small id="n_fan">--</small><div class="rule" id="r_fan"></div></div><span class="state off" id="st_fan">TẮT</span><button class="sw" id="sw_fan" aria-label="Quạt" onclick="toggle('fan')"></button></div>
  <div class="dev"><div class="ico l"><svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M9 18h6M10 22h4M12 2a7 7 0 0 0-4 12.7V17h8v-2.3A7 7 0 0 0 12 2z"/></svg></div>
   <div class="name"><b>Đèn LED</b><small id="n_led">--</small><div class="rule" id="r_led"></div></div><span class="state off" id="st_led">TẮT</span><button class="sw" id="sw_led" aria-label="Đèn LED" onclick="toggle('led')"></button></div>
  <div class="hint" id="hint"></div>
 </section>


 <section class="card span-8">
  <div class="chat-h">
   <div class="avatar"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M12 3l1.9 5.1L19 10l-5.1 1.9L12 17l-1.9-5.1L5 10l5.1-1.9z"/><path d="M19 15l.8 2.2L22 18l-2.2.8L19 21l-.8-2.2L16 18l2.2-.8z"/></svg></div>
   <div><h2 style="margin:0;font-size:15px">Trợ lý ảo nhà kính</h2><span class="sub">Gemini · hỏi đáp số liệu, lịch sử, cảnh báo và bật/tắt thiết bị ở chế độ Thủ công</span></div>
  </div>
  <div class="chips">
   <button class="chip">Tình trạng nhà kính hôm nay thế nào?</button>
   <button class="chip">Hôm nay máy bơm bật mấy lần?</button>
   <button class="chip">So sánh nhiệt độ hôm nay và hôm qua</button>
   <button class="chip">Có cảnh báo nào hôm nay không?</button>
  </div>
  <div id="chatlog" aria-live="polite"></div>
  <form class="composer" id="chatform">
   <textarea id="question" rows="1" maxlength="2000" placeholder="Nhập câu hỏi về nhà kính… (Enter để gửi, Shift+Enter xuống dòng)"></textarea>
   <button id="sendchat" type="submit" aria-label="Gửi"><svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M22 2 11 13M22 2l-7 20-4-9-9-4 20-7z"/></svg></button>
  </form>
 </section>
 <section class="card span-4">
  <div class="card-h"><h2>Hôm nay</h2><span class="sub" id="today_date"></span></div>
  <div class="stats">
   <div class="stat"><small>Lần bật bơm</small><b id="h_cycles">--</b></div>
   <div class="stat"><small>Cảnh báo</small><b id="h_alerts">--</b></div>
   <div class="stat"><small>Nhiệt độ min / max</small><b id="h_temp">--</b></div>
   <div class="stat"><small>Độ ẩm đất TB</small><b id="h_soil">--</b></div>
  </div>
  <div class="dist" id="h_dist"></div>
  <div class="legend" id="h_leg"></div>
 </section>
</main>
<footer><span id="updated">Đang kết nối Gateway…</span><span>BTL IoT · Smart Greenhouse · ESP-NOW + BLE → Gateway → CoreIOT</span></footer>
<div id="toast"></div>

<script>
const $=id=>document.getElementById(id);
const COLORS={temp:'--red',humi:'--blue',light:'--amber',soil:'--brand'};
const css=v=>getComputedStyle(document.documentElement).getPropertyValue(v).trim();
const MAXPTS=450;           // 450 x 2 s = 15 phut
let st={}, series=[], busy=false;

function toast(text,err){const t=document.createElement('div');t.className='toast'+(err?' err':'');t.textContent=text;
 $('toast').appendChild(t);setTimeout(()=>t.remove(),3500);}
function fmt(v,d=1){return (v==null||v==='')?'--':(typeof v==='number'?(Number.isInteger(v)?v:v.toFixed(d)):v);}
function setTag(id,text,cls){const e=$(id);e.textContent=text;e.className='tag '+(cls||'');}
function num(v){const n=parseFloat(v);return isNaN(n)?null:n;}

/* ---------- sparkline + chart ---------- */
function path(vals,w,h,lo,hi){
 const pts=vals.map((v,i)=>v==null?null:[i*(w/(Math.max(vals.length-1,1))),h-((v-lo)/((hi-lo)||1))*h]);
 let d='',pen=false;for(const p of pts){if(!p){pen=false;continue}d+=(pen?'L':'M')+p[0].toFixed(1)+' '+p[1].toFixed(1);pen=true}
 return d;}
function spark(id,key){
 const el=$(id),w=el.clientWidth||160,h=34,vals=series.slice(-90).map(p=>p[key]);
 const nums=vals.filter(v=>v!=null);if(nums.length<2){el.innerHTML='';return}
 let lo=Math.min(...nums),hi=Math.max(...nums);if(hi-lo<1){lo-=.5;hi+=.5}
 const c=css(COLORS[key]),d=path(vals,w,h-4,lo,hi);
 el.setAttribute('viewBox',`0 -2 ${w} ${h}`);
 el.innerHTML=`<path d="${d}" fill="none" stroke="${c}" stroke-width="1.6" stroke-linejoin="round"/>`;}
function chart(){
 const el=$('chart'),W=el.clientWidth||800,H=240,L=36,R=36,T=10,B=24,w=W-L-R,h=H-T-B;
 el.setAttribute('viewBox',`0 0 ${W} ${H}`);
 if(series.length<2){el.innerHTML=`<text x="${W/2}" y="${H/2}" text-anchor="middle">Đang thu thập dữ liệu…</text>`;return}
 const temps=series.map(p=>p.temp).filter(v=>v!=null);
 let tlo=Math.floor(Math.min(...temps)-1),thi=Math.ceil(Math.max(...temps)+1);if(!isFinite(tlo)){tlo=15;thi=40}
 const grid=css('--line');let g='';
 for(let i=0;i<=4;i++){const y=T+h*i/4;g+=`<line x1="${L}" x2="${W-R}" y1="${y}" y2="${y}" stroke="${grid}"/>`;
  g+=`<text x="${L-6}" y="${y+4}" text-anchor="end">${(thi-(thi-tlo)*i/4).toFixed(thi-tlo<8?1:0)}°</text>`;
  g+=`<text x="${W-R+6}" y="${y+4}">${100-25*i}%</text>`;}
 const t0=series[0].t,t1=series[series.length-1].t;
 for(let i=0;i<=4;i++){const t=new Date(t0+(t1-t0)*i/4);g+=`<text x="${L+w*i/4}" y="${H-6}" text-anchor="middle">${t.toLocaleTimeString('vi-VN',{hour:'2-digit',minute:'2-digit',second:'2-digit'})}</text>`}
 const line=(key,lo,hi)=>`<path transform="translate(${L},${T})" d="${path(series.map(p=>p[key]),w,h,lo,hi)}" fill="none" stroke="${css(COLORS[key])}" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>`;
 el.innerHTML=g+line('humi',0,100)+line('light',0,100)+line('soil',0,100)+line('temp',tlo,thi);}

/* ---------- status ---------- */
async function refresh(){
 try{
  st=await (await fetch('/api/status',{cache:'no-store'})).json();
  const n=st.GH_NODE_01||{},s=st.SOIL_BLE_01||{};
  const temp=num(n.temp),humi=num(n.humi),light=num(n.light),soil=num(s.soil_moist??n.soil_moist),conf=num(n.ai_conf);
  $('v_temp').innerHTML=fmt(temp)+'<span>°C</span>';$('v_humi').innerHTML=fmt(humi)+'<span>%</span>';
  $('v_light').innerHTML=fmt(light,0)+'<span>%</span>';$('v_soil').innerHTML=fmt(soil,0)+'<span>%</span>';
  if(temp==null)setTag('t_temp','Chưa có dữ liệu');else if(temp>=34)setTag('t_temp','Nóng','bad');else if(temp<=18)setTag('t_temp','Lạnh','info');else setTag('t_temp','Bình thường','ok');
  if(humi==null)setTag('t_humi','Chưa có dữ liệu');else if(humi<50)setTag('t_humi','Khô','warn');else if(humi>85)setTag('t_humi','Ẩm cao','info');else setTag('t_humi','Bình thường','ok');
  if(light==null)setTag('t_light','Chưa có dữ liệu');else if(light<20)setTag('t_light','Tối','info');else setTag('t_light','Đủ sáng','ok');
  if(soil==null)setTag('t_soil','Chưa có dữ liệu');else if(soil<30)setTag('t_soil','Đất khô','bad');else if(soil>=45)setTag('t_soil','Đủ ẩm','ok');else setTag('t_soil','Hơi khô','warn');
  const ai=n.ai_label||'--',AI={warming:['Đang ấm lên','warn'],cooling:['Đang mát dần','info'],stable:['Ổn định','ok'],not_ready:['Đang thu thập','']};
  $('v_ai').textContent=ai;setTag('t_ai',(AI[ai]||[ai])[0],(AI[ai]||[])[1]);
  $('v_conf').textContent=conf==null?'--':Math.round(conf*100)+'%';$('b_conf').style.width=conf==null?'0':(conf*100)+'%';

  const auto=st.mode==='auto';
  for(const k of ['pump','fan','led']){const on=!!n[k],b=$('sw_'+k);b.classList.toggle('on',on);b.disabled=auto;
   b.setAttribute('aria-pressed',on);$('n_'+k).textContent=on?'Đang bật':'Đang tắt';}
  $('m_auto').className=auto?'act auto':'';$('m_manual').className=auto?'':'act';
  $('controls').className='card controls '+(auto?'auto':'manual');
  for(const k of ['pump','fan','led']){const on=!!n[k],e=$('st_'+k);e.textContent=on?'BẬT':'TẮT';e.className='state '+(on?'on':'off');}
  const warm=n.ai_label==='warming'&&(conf==null||conf>=0.7),hotDry=temp!=null&&humi!=null&&temp>=34&&humi<50;
  const R={
   fan:[[`AI dự báo “warming” (tin cậy ≥ 70%) hoặc nhiệt độ ≥ 34°C và độ ẩm < 50%`,warm||hotDry],
        [`Nhiệt độ ≤ 31°C và AI không còn báo “warming”`,temp!=null&&temp<=31&&!warm]],
   pump:[[`Độ ẩm đất < 30%`,soil!=null&&soil<30],[`Độ ẩm đất ≥ 45%`,soil!=null&&soil>=45]],
   led:[[`Ánh sáng < 20%`,light!=null&&light<20],[`Ánh sáng > 30%`,light!=null&&light>30]]};
  for(const k in R){const [on,off]=R[k];
   $('r_'+k).innerHTML=`<div class="${on[1]?'met':''}"><em class="on">Bật</em><span>${on[0]}</span></div>`+
                       `<div class="${off[1]?'met':''}"><em class="off">Tắt</em><span>${off[0]}</span></div>`;}
  $('hint').innerHTML=auto?'⚙️ <span>Chế độ Tự động: RuleChain trên CoreIOT tự bật/tắt theo các điều kiện trên (dấu ✓ là điều kiện đang thỏa). Chuyển sang Thủ công để bật/tắt tay.</span>'
                          :'✋ <span>Chế độ Thủ công: bạn bật/tắt trực tiếp. Lệnh đi qua Sink tới Node và chờ ACK.</span>';
  $('p_mode').textContent=auto?'Tự động':'Thủ công';
  $('d_node').className='dot '+(st.online?'ok':'bad');$('p_node').textContent=st.online?'online':'offline';
  $('d_mqtt').className='dot '+(st.mqtt?'ok':'bad');$('p_mqtt').textContent=st.mqtt?'đã kết nối':'mất kết nối';
  $('updated').textContent='Cập nhật lúc '+new Date().toLocaleTimeString('vi-VN');

  series.push({t:Date.now(),temp,humi,light,soil});if(series.length>MAXPTS)series.shift();
  spark('s_temp','temp');spark('s_humi','humi');spark('s_light','light');spark('s_soil','soil');chart();
 }catch(e){$('d_node').className='dot bad';$('p_node').textContent='?';$('updated').textContent='Gateway không phản hồi';}
}
async function send(target,value){
 if(busy)return;busy=true;
 try{const r=await (await fetch('/api/cmd',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({target,value})})).json();
  if(!r.ok)toast('Không thực hiện được: '+(r.err||r.error),true);}
 catch(e){toast('Không kết nối được Gateway',true)}
 finally{busy=false;setTimeout(refresh,600)}}
function toggle(t){const n=st.GH_NODE_01||{};send(t,!n[t]);}
function setMode(m){if((st.mode||'manual')!==m)send('mode',m);}

/* ---------- history today ---------- */
async function today(){
 const d=new Date(),day=d.getFullYear()+'-'+String(d.getMonth()+1).padStart(2,'0')+'-'+String(d.getDate()).padStart(2,'0');
 $('today_date').textContent=d.toLocaleDateString('vi-VN');
 try{const r=await (await fetch('/api/history/summary?date='+day)).json();if(!r.ok)return;
  const x=r.result,g=x.greenhouse||{},s=x.soil||{};
  $('h_cycles').textContent=x.irrigation_cycles;$('h_alerts').textContent=x.alerts_started;
  $('h_temp').textContent=g.temp_min==null?'--':fmt(g.temp_min)+' / '+fmt(g.temp_max)+'°';
  $('h_soil').textContent=s.soil_avg==null?'--':fmt(s.soil_avg,0)+'%';
  const lab=x.ai_labels||{},tot=Object.values(lab).reduce((a,b)=>a+b,0)||1,
   C={warming:'--amber',stable:'--brand',cooling:'--blue',not_ready:'--muted'},N={warming:'Ấm lên',stable:'Ổn định',cooling:'Mát dần',not_ready:'Chưa sẵn sàng'};
  $('h_dist').innerHTML=Object.entries(lab).map(([k,v])=>`<i style="width:${v/tot*100}%;background:var(${C[k]||'--muted'})"></i>`).join('');
  $('h_leg').innerHTML=Object.entries(lab).map(([k,v])=>`<span><i style="background:var(${C[k]||'--muted'})"></i>${N[k]||k} ${Math.round(v/tot*100)}%</span>`).join('')||'<span>Dự báo AI hôm nay: chưa có dữ liệu</span>';
 }catch(e){}}

/* ---------- chat ---------- */
const BOT='<div class="avatar" style="width:28px;height:28px"><svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 3l1.9 5.1L19 10l-5.1 1.9L12 17l-1.9-5.1L5 10l5.1-1.9z"/></svg></div>';
function addMsg(role,text,extra){const m=document.createElement('div');m.className='msg '+role+(extra?' '+extra:'');
 m.innerHTML=(role==='assistant'?BOT:'')+'<div class="bubble"></div>';
 if(text===null)m.querySelector('.bubble').innerHTML='<span class="typing"><span></span><span></span><span></span></span>';
 else m.querySelector('.bubble').textContent=text;
 $('chatlog').appendChild(m);$('chatlog').scrollTop=$('chatlog').scrollHeight;return m;}
async function ask(message){
 message=message.trim();if(!message)return;
 addMsg('user',message);$('question').value='';grow();$('sendchat').disabled=true;
 const wait=addMsg('assistant',null);
 try{const r=await (await fetch('/api/chat',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({message})})).json();
  wait.remove();r.ok?addMsg('assistant',r.answer):addMsg('assistant','Không thể trả lời: '+(r.error||'lỗi không xác định'),'err');}
 catch(e){wait.remove();addMsg('assistant','Không kết nối được Gateway: '+e.message,'err');}
 finally{$('sendchat').disabled=false;refresh();}}
function grow(){const q=$('question');q.style.height='auto';q.style.height=Math.min(q.scrollHeight,140)+'px';}
$('chatform').addEventListener('submit',e=>{e.preventDefault();ask($('question').value)});
$('question').addEventListener('keydown',e=>{if(e.key==='Enter'&&!e.shiftKey){e.preventDefault();ask($('question').value)}});
$('question').addEventListener('input',grow);
document.querySelectorAll('.chip').forEach(c=>c.addEventListener('click',()=>ask(c.textContent)));
addMsg('assistant','Xin chào! Mình là trợ lý nhà kính. Bạn có thể hỏi về số liệu hiện tại, lịch sử tưới, cảnh báo, hoặc nhờ bật/tắt bơm, quạt, đèn khi đang ở chế độ Thủ công.');

setInterval(()=>{$('clock').textContent=new Date().toLocaleTimeString('vi-VN')},1000);
window.addEventListener('resize',()=>chart());
refresh();setInterval(refresh,2000);today();setInterval(today,30000);
</script></body></html>"""


def start_local_ui(gw, port: int = 8080) -> None:
    """Bat web server trong mot thread rieng. gw la doi tuong Gateway."""

    class Handler(BaseHTTPRequestHandler):
        def _send(self, code: int, body: bytes, ctype: str) -> None:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def _send_json(self, code: int, payload: dict) -> None:
            self._send(code, json.dumps(payload, ensure_ascii=False, default=str).encode("utf-8"),
                       "application/json; charset=utf-8")

        def do_GET(self):  # noqa: N802
            parsed = urlsplit(self.path)
            if parsed.path == "/":
                self._send(200, PAGE.encode("utf-8"), "text/html; charset=utf-8")
            elif parsed.path == "/api/status":
                self._send_json(200, gw.snapshot())
            elif parsed.path == "/api/history/summary":
                if not gw.history:
                    self._send_json(503, {"ok": False, "error": "History database is unavailable"})
                    return
                params = parse_qs(parsed.query)
                day = (params.get("date") or [None])[0]
                try:
                    self._send_json(200, {"ok": True, "result": gw.history.daily_summary(day)})
                except Exception as exc:  # noqa: BLE001
                    self._send_json(400, {"ok": False, "error": str(exc)})
            elif parsed.path == "/api/history/irrigation":
                if not gw.history:
                    self._send_json(503, {"ok": False, "error": "History database is unavailable"})
                    return
                params = parse_qs(parsed.query)
                start = (params.get("start_date") or [None])[0]
                end = (params.get("end_date") or [None])[0]
                try:
                    self._send_json(200, {"ok": True, "result": gw.history.irrigation_summary(start, end)})
                except Exception as exc:  # noqa: BLE001
                    self._send_json(400, {"ok": False, "error": str(exc)})
            else:
                self._send(404, b"not found", "text/plain; charset=utf-8")

        def do_POST(self):  # noqa: N802
            parsed = urlsplit(self.path)
            if parsed.path not in ("/api/cmd", "/api/chat"):
                self._send(404, b"not found", "text/plain; charset=utf-8")
                return
            try:
                length = int(self.headers.get("Content-Length", 0))
                if length <= 0 or length > 8192:
                    raise ValueError("Invalid request size")
                req = json.loads(self.rfile.read(length) or b"{}")
                if not isinstance(req, dict):
                    raise ValueError("Request body must be a JSON object")
                if parsed.path == "/api/cmd":
                    result = gw.local_command(req.get("target"), req.get("value"))
                    self._send_json(200, result)
                else:
                    message = req.get("message", "")
                    answer = gw.ask_assistant(message)
                    self._send_json(200, {"ok": True, "answer": answer})
            except ValueError as exc:
                self._send_json(400, {"ok": False, "error": str(exc)})
            except Exception as exc:  # noqa: BLE001
                code = 503 if "GEMINI_API_KEY" in str(exc) or "SDK is unavailable" in str(exc) else 502
                self._send_json(code, {"ok": False, "error": str(exc)})

        def log_message(self, *args):  # tat log moi request cho gon terminal
            pass

    server = ThreadingHTTPServer(("0.0.0.0", port), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    print(f"# Giao dien local: http://localhost:{port}")
    return server
