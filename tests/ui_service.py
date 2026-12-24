"""Local TLS server for summary lights and persistent climate panel."""
from pathlib import Path
from datetime import datetime, timedelta, timezone
from urllib.parse import urlparse, parse_qs, unquote
import tempfile, ssl, threading, subprocess, http.server, json, os, shutil
root=Path(__file__).resolve().parents[1]
lang=os.environ.get("HOMENX2_TEST_LANGUAGE","es")
class HA(http.server.BaseHTTPRequestHandler):
    light="off"
    mode="cool"
    temp=22
    commands=[]
    history_ranges=[]
    camera_reads=0
    def reply(self,obj):
        b=json.dumps(obj).encode()
        self.send_response(200);self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b)
    def do_GET(self):
        assert self.headers["Authorization"]=="Bearer fixture"
        if self.path=="/api/": self.reply({"message":"API running."});return
        if self.path.startswith("/api/history/period/"):
            url=urlparse(self.path);query=parse_qs(url.query)
            assert query["filter_entity_id"]==["sensor.energy"]
            start=datetime.fromisoformat(unquote(url.path.rsplit("/",1)[1]).replace("Z","+00:00"))
            end=datetime.fromisoformat(query["end_time"][0].replace("Z","+00:00"))
            HA.history_ranges.append((end-start).total_seconds()/3600)
            self.reply([[{"state":v,"last_changed":(start+(end-start)*f).isoformat()} for v,f in (("0.2",0),("1.0",0.30),("0.5",0.95))]]);return
        if self.path=="/api/camera_proxy/camera.test":
            HA.camera_reads+=1
            b=b"not an image" if HA.camera_reads==2 else (root/"romfs"/"house.png").read_bytes()
            self.send_response(200);self.send_header("Content-Length",str(len(b)));self.end_headers();self.wfile.write(b);return
        assert self.path=="/api/states"
        e_name={"en":"Home energy","ja":"消費電力"}.get(lang,"Consumo de casa")
        c_name={"en":"Front camera","ja":"玄関カメラ"}.get(lang,"Cámara exterior")
        s_name={"en":"Evening","ja":"夕方モード"}.get(lang,"Atardecer")
        self.reply([{"entity_id":"sensor.energy","state":"0.5","attributes":{"unit_of_measurement":"kW","friendly_name":e_name}},{"entity_id":"camera.test","state":"idle","attributes":{"friendly_name":c_name}},{"entity_id":"scene.test","state":"unknown","attributes":{"friendly_name":s_name}},{"entity_id":"light.test","state":HA.light,"attributes":{"friendly_name":"Light"}},
          {"entity_id":"climate.test","state":HA.mode,"attributes":{"friendly_name":"AC","temperature":HA.temp,
           "supported_features":1,"min_temp":16,"max_temp":30,"target_temp_step":0.5,"hvac_modes":["cool","heat","off"]}}])
    def do_POST(self):
        assert self.headers["Authorization"]=="Bearer fixture"
        body=json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        if self.path=="/api/template":
            self.reply([{"id":"room","name":"Room","floor":"","entities":["light.test","climate.test"]}]);return
        HA.commands.append((self.path,body))
        if self.path=="/api/services/light/turn_on": HA.light="on"
        elif self.path=="/api/services/light/turn_off": HA.light="off"
        elif self.path=="/api/services/scene/turn_on": pass
        elif self.path=="/api/services/climate/set_temperature": HA.temp=body["temperature"]
        elif self.path=="/api/services/climate/set_hvac_mode": HA.mode=body["hvac_mode"]
        else: raise AssertionError(self.path)
        self.reply([])
with tempfile.TemporaryDirectory() as d:
    p=Path(d);cert=p/"cert.pem";key=p/"key.pem"
    subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1","-subj","/CN=localhost","-addext","subjectAltName=IP:127.0.0.1","-keyout",key,"-out",cert],check=True,stderr=subprocess.DEVNULL)
    srv=http.server.HTTPServer(("127.0.0.1",0),HA)
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.load_cert_chain(cert,key);srv.socket=ctx.wrap_socket(srv.socket,server_side=True)
    threading.Thread(target=srv.serve_forever,daemon=True).start()
    rom=p/"romfs";rom.mkdir()
    for f in ("Outfit.ttf","ipagp.ttf","design.png","house.png","interior.png"):
        if (root/"romfs"/f).exists(): (rom/f).symlink_to(root/"romfs"/f)
    (rom/"cacert.pem").symlink_to(cert)
    if lang in ("en","ja"): (p/"language.txt").write_text(lang)
    try:
        subprocess.run([os.environ.get("HOMENX2_DESKTOP",str(root/"HomeNX2-linux")),"--ui-service-048",f"https://127.0.0.1:{srv.server_port}"],cwd=p,env=dict(os.environ,SDL_VIDEODRIVER="dummy"),check=True,timeout=25)
        assert HA.commands==[("/api/services/light/turn_on",{"entity_id":"light.test"}),("/api/services/climate/set_temperature",{"entity_id":"climate.test","temperature":22.5}),("/api/services/climate/set_hvac_mode",{"entity_id":"climate.test","hvac_mode":"heat"}),("/api/services/light/turn_off",{"entity_id":["light.test"]}),("/api/services/scene/turn_on",{"entity_id":"scene.test"})]
        assert HA.history_ranges==[24,6,1], HA.history_ranges
        assert HA.camera_reads==3, HA.camera_reads
        if out:=os.environ.get("HOMENX2_SCREENSHOTS"):
            for name in ("051-history.bmp","051-camera.bmp"): shutil.copy(p/name,Path(out)/name)
        print("OK lights, climate controls, confirmed bulk off, 24h/6h/1h history, auto snapshots & invalid frame recovery, scene execution")
    finally: srv.shutdown()
