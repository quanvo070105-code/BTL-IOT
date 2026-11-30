"""Giao dien giam sat va dieu khien tai cho tren Gateway (T10).

Chay cung gateway.py (tu dong bat o http://localhost:8080). Khong can Internet:
doc trang thai truc tiep tu Gateway va gui lenh xuong Sink qua cong Serial.
Chi dung thu vien chuan cua Python.
"""
import json
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PAGE = """<!doctype html>
<html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart Greenhouse - Local</title>
<style>
 body{font-family:Segoe UI,Roboto,sans-serif;margin:0;background:#f3f5f9;color:#1d2330}
 header{background:#4a7fd9;color:#fff;padding:14px 20px;display:flex;justify-content:space-between;align-items:center}
 header h1{font-size:20px;margin:0}
 .badge{padding:4px 10px;border-radius:12px;font-size:13px;background:#ffffff33}
 .wrap{padding:20px;display:grid;gap:16px;grid-template-columns:repeat(auto-fit,minmax(170px,1fr))}
 .card{background:#fff;border-radius:10px;padding:16px;box-shadow:0 1px 4px #0002}
 .card h3{margin:0 0 8px;font-size:14px;color:#5a6478;font-weight:500}
 .val{font-size:32px;font-weight:600}
 .ctl{display:flex;justify-content:space-between;align-items:center;margin:8px 0}
 button{border:0;border-radius:8px;padding:8px 14px;font-size:14px;cursor:pointer;background:#e2e8f3}
 button.on{background:#4a7fd9;color:#fff}
 #msg{padding:0 20px;color:#b3261e;min-height:20px}
 small{color:#7a8294}
</style></head><body>
<header><h1>Smart Greenhouse - Gateway local</h1><span class="badge" id="link">...</span></header>
<div id="msg"></div>
<div class="wrap">
 <div class="card"><h3>Temperature</h3><div class="val" id="temp">--</div><small>&deg;C</small></div>
 <div class="card"><h3>Humidity</h3><div class="val" id="humi">--</div><small>%RH</small></div>
 <div class="card"><h3>Light</h3><div class="val" id="light">--</div><small>%</small></div>
 <div class="card"><h3>Soil moisture</h3><div class="val" id="soil_moist">--</div><small>%</small></div>
 <div class="card"><h3>AI status</h3><div class="val" id="ai_label" style="font-size:24px">--</div><small id="ai_conf"></small></div>
 <div class="card"><h3>Dieu khien</h3>
  <div class="ctl">Pump <button id="b_pump" onclick="toggle('pump')">--</button></div>
  <div class="ctl">Fan <button id="b_fan" onclick="toggle('fan')">--</button></div>
  <div class="ctl">LED <button id="b_led" onclick="toggle('led')">--</button></div>
  <div class="ctl">Mode <button id="b_mode" onclick="toggle('mode')">--</button></div>
 </div>
</div>
<script>
let st={};
async function refresh(){
  try{
    st=await (await fetch('/api/status')).json();
    const n=st.GH_NODE_01||{}, s=st.SOIL_BLE_01||{};
    for(const k of ['temp','humi','light','ai_label']) document.getElementById(k).textContent=n[k]??'--';
    document.getElementById('ai_conf').textContent=n.ai_conf!=null?('conf '+n.ai_conf):'';
    document.getElementById('soil_moist').textContent=s.soil_moist??'--';
    for(const k of ['pump','fan','led']){const b=document.getElementById('b_'+k);b.textContent=n[k]?'ON':'OFF';b.className=n[k]?'on':'';}
    const m=document.getElementById('b_mode');m.textContent=(st.mode||'manual').toUpperCase();m.className=st.mode==='auto'?'on':'';
    document.getElementById('link').textContent=(st.online?'Node online':'Node OFFLINE')+' | MQTT '+(st.mqtt?'ok':'mat ket noi');
  }catch(e){document.getElementById('link').textContent='Gateway khong phan hoi';}
}
async function toggle(t){
  const n=st.GH_NODE_01||{};
  const value = t==='mode' ? (st.mode==='auto'?'manual':'auto') : !n[t];
  const r=await (await fetch('/api/cmd',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({target:t,value})})).json();
  document.getElementById('msg').textContent=r.ok?'':('Loi: '+r.err);
  setTimeout(refresh,600);
}
refresh(); setInterval(refresh,2000);
</script></body></html>"""


def start_local_ui(gw, port: int = 8080) -> None:
    """Bat web server trong mot thread rieng. gw la doi tuong Gateway."""

    class Handler(BaseHTTPRequestHandler):
        def _send(self, code: int, body: bytes, ctype: str) -> None:
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):  # noqa: N802
            if self.path == "/":
                self._send(200, PAGE.encode("utf-8"), "text/html; charset=utf-8")
            elif self.path == "/api/status":
                self._send(200, json.dumps(gw.snapshot()).encode(), "application/json")
            else:
                self._send(404, b"not found", "text/plain")

        def do_POST(self):  # noqa: N802
            if self.path != "/api/cmd":
                self._send(404, b"not found", "text/plain")
                return
            try:
                length = int(self.headers.get("Content-Length", 0))
                req = json.loads(self.rfile.read(length) or b"{}")
                result = gw.local_command(req.get("target"), req.get("value"))
            except Exception as e:  # noqa: BLE001
                result = {"ok": False, "err": str(e)}
            self._send(200, json.dumps(result).encode(), "application/json")

        def log_message(self, *args):  # tat log moi request cho gon terminal
            pass

    server = ThreadingHTTPServer(("0.0.0.0", port), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    print(f"# Giao dien local: http://localhost:{port}")
