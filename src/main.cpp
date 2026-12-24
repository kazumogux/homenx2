#ifdef __SWITCH__
#include <switch.h>
#define ROOT "romfs:/"
#define CFG "sdmc:/switch/HomeNX2/servidor.json"
#else
#define ROOT "romfs/"
#define CFG "servidor.json"
#endif
#include "api.hpp"
#include "dashboard.hpp"
#include "pair.hpp"
#include "profile.hpp"
#include "shutdown.hpp"
#include <SDL2/SDL.h>
#include "events.hpp"
#include "history.hpp"
#include <sys/stat.h>
#include <cstdio>
#include <cmath>
Pairing pairer;
SDL_Renderer *display;
SDL_Surface *canvas;
SDL_Texture *frame;
const string pref =
    string(CFG).substr(0, string(CFG).find_last_of('/') + 1) + "language.txt";
const char *exitReason = "normal";
void exitLog(const char *line, bool first = false) {
#ifdef __SWITCH__
  const char *path = "sdmc:/switch/HomeNX2/exit.log";
#else
  if (!std::getenv("HOMENX2_TEST_LOG"))
    return;
  const char *path = "exit.log";
#endif
  if (auto f = std::fopen(path, first ? "w" : "a")) {
    std::fprintf(f, "%s\n", line);
    std::fclose(f);
  }
}
void changeLang() {
  language = language == Es ? En : language == En ? Ja : Es;
  std::ofstream f(pref);
  f << (language == En ? "en" : language == Ja ? "ja" : "es");
  f.close();
}
string localError(string v) {
  if (language == Es)
    return v;
  static const struct { const char *es, *en, *ja; } errors[] = {
      {"Respuesta inesperada", "Unexpected response", "予期しない応答です"},
      {"Falta servidor.json. Consulta la guía.",
       "Missing servidor.json. See the guide.",
       "servidor.json が見つかりません。ガイドを確認してください。"},
      {"Revisa la URL y el protocolo", "Check the server URL and protocol",
       "サーバーURLとプロトコルを確認してください"},
      {"Revisa el token", "Check the token", "トークンを確認してください"},
      {"DNS .local (6) - Usa la IP LAN", "DNS .local (6) - Use the LAN IP",
       "DNS .local (6) - LAN IPアドレスを使用してください"},
      {"Error de red", "Network error", "ネットワークエラー"},
      {"Memoria insuficiente", "Out of memory", "メモリ不足です"},
      {"Certificado no válido", "Invalid certificate", "証明書が無効です"},

      {"Token rechazado", "Token rejected", "トークンが拒否されました"},
      {"Solo lectura", "Read only", "読み取り専用です"},
      {"Error al procesar datos", "Data processing error",
       "データの処理に失敗しました"},
      {"No se pudo iniciar la tarea", "Could not start task",
       "タスクを開始できませんでした"}};
  for (auto &e : errors)
    if (v == e.es)
      return language == Ja ? e.ja : e.en;
  return v;
}

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

SDL_Renderer *r;
SDL_Texture *art;
SDL_Texture *houseArt = nullptr, *interiorArt = nullptr;
stbtt_fontinfo font, jpFont;
bool hasJpFont = false;
constexpr int mint = 0x5ff6c5, white = 0xf6f8ff, navy = 0x03122c,
              panel = 0x172842;
void color(int c) {
  SDL_SetRenderDrawColor(r, c >> 16, (c >> 8) & 255, c & 255, 255);
}
void rect(int x, int y, int w, int h, int c, int radius = 0) {
  color(c);
  for (int i = 0; i < h; i++) {
    int d = std::max(0, radius - std::min(i, h - i - 1));
    int dx = radius - int(sqrt(radius * radius - d * d));
    SDL_Rect row{x + dx, y + i, w - 2 * dx, 1};
    SDL_RenderFillRect(r, &row);
  }
}
void img(SDL_Rect from, SDL_Rect to) { SDL_RenderCopy(r, art, &from, &to); }
int nextCodepoint(const unsigned char *&p) {
  int cp = *p++;
  if (cp >= 192) {
    int n = cp < 224 ? 1 : cp < 240 ? 2 : 3;
    cp &= (1 << (6 - n)) - 1;
    while (n-- && *p)
      cp = cp * 64 + (*p++ & 63);
  }
  return cp;
}
stbtt_fontinfo *pickFont(int cp, int &glyph) {
  glyph = stbtt_FindGlyphIndex(&font, cp);
  if (!glyph && hasJpFont) {
    int g = stbtt_FindGlyphIndex(&jpFont, cp);
    if (g) {
      glyph = g;
      return &jpFont;
    }
  }
  return &font;
}
int textWidth(const string &s, int size) {
  float scaleMain = stbtt_ScaleForMappingEmToPixels(&font, size);
  float scaleJp = hasJpFont ? stbtt_ScaleForMappingEmToPixels(&jpFont, size) : scaleMain;
  const auto *p = (const unsigned char *)s.c_str();
  int width = 0;
  while (*p) {
    int cp = nextCodepoint(p), glyph = 0;
    auto *f = pickFont(cp, glyph);
    float scale = f == &jpFont ? scaleJp : scaleMain;
    int adv, b;
    stbtt_GetGlyphHMetrics(f, glyph, &adv, &b);
    width += int(adv * scale + 0.5f);
  }
  return width;
}
void label(int x, int y, string s, int size, int limit, int c = white) {
  float scaleMain = stbtt_ScaleForMappingEmToPixels(&font, size);
  float scaleJp = hasJpFont ? stbtt_ScaleForMappingEmToPixels(&jpFont, size) : scaleMain;
  const auto *p = (const unsigned char *)s.c_str();
  int end = x + limit;
  SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
  while (*p) {
    int cp = nextCodepoint(p), glyph = 0;
    auto *f = pickFont(cp, glyph);
    float scale = f == &jpFont ? scaleJp : scaleMain;
    int adv, b;
    stbtt_GetGlyphHMetrics(f, glyph, &adv, &b);
    if (x + adv * scale > end)
      break;
    int w, h, dx, dy;
    auto bmp =
        stbtt_GetGlyphBitmap(f, scale, scale, glyph, &w, &h, &dx, &dy);
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++)
        if (auto alpha = bmp[j * w + i]) {
          SDL_SetRenderDrawColor(r, c >> 16, (c >> 8) & 255, c & 255, alpha);
          SDL_RenderDrawPoint(r, x + i + dx, y + j + dy);
        }
    stbtt_FreeBitmap(bmp, nullptr);
    x += int(adv * scale + .5);
  }
}
Items sample = {{"light.salon", "Luz del salón", "on", ""},
                {"sensor.temp", "Temperatura", "22", "°C"},
                {"sensor.solar", "Energía solar", "2,8", "kW"},
                {"fan.ventilador", "Ventilador", "off", ""},
                {"switch.enchufe", "Enchufe", "off", ""},
                {"sensor.bateria", "Batería", "76", "%"}};
enum Screen { Home, Pair, Review, Setup, Typing, Find, Demo, Live, Confirm, Detail };
Screen screen = Home;
int field = 0, letter = 0;
bool caps = false;
string addr = "https://", secret;
const string keys = "1234567890qwertyuiopasdfghjkl-zxcvbnm._~:/[]";
string keyname(int i) {
  if (i == 44)
    return tr("May", "Cap", "大");
  if (i == 45)
    return tr("Del", "Del", "削除");
  if (i == 46)
    return "OK";
  if (i == 47)
    return tr("Fin", "End", "完了");
  return string(1, caps ? toupper(keys[i]) : keys[i]);
}
int pos = 0, menu = 0;
int settingsPos=0;
bool bulkConfirm=false, online=true;
int failures=0;
string banner; Uint32 bannerUntil=0;
Entity detailEntity; SDL_Texture *cameraTexture=nullptr; int cameraW=0,cameraH=0;
vector<double> historyValues,historyTimes;
bool historyTimed=false,cameraAuto=false;
int historyHours=24;
std::time_t historyEnd=0;
Uint32 cameraLast=0;
NoticeSnapshot notices;
unsigned noticeRevision=0;
bool noticeOpen=false,noticeDetail=false;
int noticePos=0,noticeLine=0;
Notice selectedNotice;
bool savedServer = false;
bool hasSavedServer() {
  try { Api::load(CFG, ROOT "cacert.pem"); return true; }
  catch (...) { return false; }
}
bool saveServer(const Api &api) {
#ifdef __SWITCH__
  mkdir("sdmc:/switch/HomeNX2", 0700);
#endif
  const string tmp = string(CFG) + ".tmp";
  J data = {{"url", api.url}, {"token", api.token},
            {"permitir_http", api.url.starts_with("http://")}};
  std::ofstream out(tmp, std::ios::trunc);
  if (!out) return false;
#ifndef __SWITCH__
  chmod(tmp.c_str(), 0600);
#endif
  out << data.dump(2) << '\n';
  out.close();
  if (!out || std::rename(tmp.c_str(), CFG) != 0) {
    std::remove(tmp.c_str()); return false;
  }
  return true;
}
Items items;
Dashboard dash;
void showTab(Tab t, string id = "") {
  if(t!=dash.tab) dash.roomFromInterior=false;
  if(t != dash.tab) dash.room.clear();
  dash.tab = t;
  items = dash.select();
  pos = 0;
  for (int i = 0; i < (int)items.size(); i++)
    if (items[i].id == id)
      pos = i;
}
void findStart() {
  dash.draft = "";
  screen = Find;
  letter = 0;
  caps = false;
}

string message;
bool dirty = true, running = true;
struct Job {
  Items result;
  string error;
  Entity action;
  bool initial = false, probe = false, areasOk = false;
  Api api;
  vector<string> lights;
  Entity detail; string image; J history;
  int historyHours=24; std::time_t historyEnd=0;
};
Job job;
SDL_Thread *worker = nullptr;
EventWatcher events;bool eventsEnabled=true;
SDL_atomic_t ready;
Uint32 last = 0;
int work(void *) {
  try {
    if(!job.detail.id.empty()) {
      if(job.detail.domain()=="camera") job.image=job.api.snapshot(job.detail);
      else job.history=job.api.history(job.detail,job.historyHours,job.historyEnd);
      SDL_AtomicSet(&ready,1);return 0;
    }
    if (job.initial)
      job.api = Api::load(CFG, ROOT "cacert.pem");
    if (job.probe)
      job.api.ping();
    if(!job.lights.empty())job.api.lightsOff(job.lights);
    if (!job.action.id.empty()) {
      job.api.change(job.action);
      for (int i = 0; i < 35 && !shuttingDown.load(); ++i)
        SDL_Delay(10);
    }
    if (!shuttingDown.load())
      job.result = job.api.states();
    job.areasOk=false;
    if (!shuttingDown.load()) try { job.api.areas(job.result); job.areasOk=true; } catch (...) {}
  } catch (const std::runtime_error &e) {
    job.error = e.what();
  } catch (const std::bad_alloc &) {
    job.error = "RAM";
  } catch (...) {
    job.error = "Error al procesar datos";
  }
  SDL_AtomicSet(&ready, 1);
  return 0;
}
void start(bool initial = false, Entity action = {}, vector<string> lights = {}, Entity detail = {}) {
  if (worker)
    return;
  job.initial = initial;
  job.probe = screen == Setup || screen == Home;
  job.action = action; job.lights=std::move(lights);job.detail=detail;job.image.clear();job.history=nullptr;
  job.historyHours=historyHours;job.historyEnd=std::time(nullptr);
  job.error.clear();
  message.clear();
  SDL_AtomicSet(&ready, 0);
  worker = SDL_CreateThread(work, "home", nullptr);
  if (!worker)
    message = "No se pudo iniciar la tarea";
  dirty = true;
}
void restoreClimate();
void loadDetail() {
  if(job.detail.domain()=="camera"){
    cameraLast=SDL_GetTicks();
    if(job.image.empty()){message=tr("Sin imagen","No image");return;}
    int w,h,n;auto bytes=reinterpret_cast<const unsigned char*>(job.image.data());
    SDL_Texture *next=nullptr;
    if(stbi_info_from_memory(bytes,int(job.image.size()),&w,&h,&n) && w>0 && h>0 && w<=4096 && h<=4096 && (long long)w*h<=8000000) {
      auto px=stbi_load_from_memory(bytes,int(job.image.size()),&w,&h,&n,4);
      if(px){next=SDL_CreateTexture(r,SDL_PIXELFORMAT_ABGR8888,SDL_TEXTUREACCESS_STATIC,w,h);
        if(next && SDL_UpdateTexture(next,nullptr,px,w*4)){SDL_DestroyTexture(next);next=nullptr;}
        stbi_image_free(px);}
    }
    if(next){if(cameraTexture)SDL_DestroyTexture(cameraTexture);cameraTexture=next;cameraW=w;cameraH=h;}
    else message=tr("Imagen no compatible","Unsupported image","非対応の画像形式です");
  } else {
    auto series=parseHistory(job.history);
    historyValues=std::move(series.values);historyTimes=std::move(series.times);historyTimed=series.timed;
    historyEnd=job.historyEnd;
  }
}
string climatePending;
void poll() {
  if (screen == Pair) {
    try {
      pairer.tick();
      if (pairer.pending && pairer.peer.fd < 0) {
        job.api = std::move(*pairer.pending);
        pairer.stop();
        screen = Review;
        dirty = true;
      }
    } catch (const std::exception &e) {
      message = e.what();
      pairer.stop();
      screen = Setup;
      dirty = true;
    }
  }
  if (worker && SDL_AtomicGet(&ready)) {
    SDL_WaitThread(worker, nullptr);
    worker = nullptr;
    dirty = true;
    last = SDL_GetTicks();
    message = job.error;
    if(!job.detail.id.empty()){
      if(screen==Detail){if(message.empty())loadDetail();cameraLast=SDL_GetTicks();}
      else message.clear();
      job.detail={};job.image.clear();job.history=nullptr;return;
    }
    bool wasOnline=online;
    online=message.empty();
    failures=online?0:std::min(5,failures+1);
    if(online && !wasOnline) {banner=tr("Conexión recuperada","Connection restored","接続が復旧しました");bannerUntil=SDL_GetTicks()+4000;}
    if (message.empty()) {
      if (screen != Live && climatePending.empty() && !job.initial) {
        if (!saveServer(job.api)) message = tr("No se pudo guardar el servidor", "Could not save server", "サーバー設定を保存できませんでした");
        savedServer = hasSavedServer();
      }
      string id = items.empty() ? "" : items[std::clamp(pos,0,int(items.size())-1)].id;
      auto oldAlerts=activeAlerts(dash.all);
      if (screen != Live && climatePending.empty())
        holo.load(pref.substr(0, pref.find_last_of('/') + 1) +
                  "HomeNX2-CasaHolo.json");
      if (screen != Live && climatePending.empty())
        dash.open(job.api.url, pref.substr(0, pref.find_last_of('/') + 1));
      dash.all = std::move(job.result);
      dash.areasOk=job.areasOk;
      holo.match(dash.all);
      if(screen==Live && !dash.all.empty()) {
        auto alerts=activeAlerts(dash.all);
        for(auto &a:alerts)if(std::none_of(oldAlerts.begin(),oldAlerts.end(),[&](auto &e){return e.id==a.id;})){
          banner=tr("Nueva alerta: ","New alert: ","新しいアラート: ")+a.name;bannerUntil=SDL_GetTicks()+5000;break;
        }
      }
      screen = Live;
      if(eventsEnabled)events.start(job.api);
      showTab(dash.tab, id);
      dash.interiorPage=std::clamp(dash.interiorPage,0,std::max(0,int((dash.roomGroups().size()+5)/6)-1));
      if(dash.tile>=9+int(dash.roomGroups().size())) dash.tile=0;
    }
    if(!climatePending.empty()) restoreClimate();
  }
  if(screen==Home || screen==Setup || screen==Review || screen==Demo){if(events.thread)events.close();notices={};noticeOpen=noticeDetail=false;}
  auto revision=events.inbox.revision.load();
  if(revision!=noticeRevision){
    noticeRevision=revision;auto updated=events.inbox.snapshot();
    if(updated.status==NoticeStatus::Ready && notices.status==NoticeStatus::Ready){
      if(std::any_of(updated.rows.begin(),updated.rows.end(),[](auto &n){return std::none_of(notices.rows.begin(),notices.rows.end(),[&](auto &old){return old.id==n.id;});})){
        banner=tr("Nueva notificación de Home Assistant","New Home Assistant notification");bannerUntil=SDL_GetTicks()+5000;
      }
    }
    notices=std::move(updated);noticePos=std::clamp(noticePos,0,std::max(0,int(notices.rows.size())-1));dirty=true;
  }
  if(screen==Detail && detailEntity.domain()=="camera" && cameraAuto && !worker &&
      SDL_GetTicks()-cameraLast>Uint32(message.empty()?3000:10000))
    start(false,{}, {},detailEntity);
  if(screen==Live && !worker && !bulkConfirm){
    Uint32 elapsed=SDL_GetTicks()-last;
    if(elapsed>Uint32(online?dash.refreshSeconds*1000:std::min(60000,5000*(1<<failures))) ||
       (online && elapsed>2000 && events.changed.exchange(false)))start();
  }
  static Uint32 clockTick=0;
  if(screen==Live && SDL_GetTicks()-clockTick>15000){clockTick=SDL_GetTicks();dirty=true;}
  if(!banner.empty() && int32_t(SDL_GetTicks()-bannerUntil)>=0){banner.clear();dirty=true;}
}
int picture(const Entity &e) {
  if (e.id.starts_with("light."))
    return 0;
  if (e.unit == "°C" || e.unit == "°F")
    return 1;
  if (e.unit == "kW" || e.unit == "W")
    return 2;
  if (e.id.starts_with("fan."))
    return 3;
  if (e.id.starts_with("switch."))
    return 4;
  if (e.id.find("batter") != string::npos || e.id.find("bater") != string::npos)
    return 5;
  return -1;
}
#include "summary.hpp"
#include "actions.hpp"
int actionPos=0;
bool adjusting=false;
double adjustValue=0;
void setAdjustment(const Action &a,double v) {
  adjustValue=std::clamp(a.lo+std::round((v-a.lo)/a.step)*a.step,a.lo,a.hi);
}

Entity selectedAction;
bool fromSummary=false;
int summaryPopup=-1, popupPos=0;
bool climatePanel() {return screen==Confirm && selectedAction.domain()=="climate";}
int climateSlider(const vector<Action> &opts) {return !opts.empty() && opts[0].step>0?0:-1;}
void initClimate(const Entity &e,bool resetFocus=true) {
  selectedAction=e; adjusting=false; screen=Confirm;
  auto opts=actions(e);
  if(resetFocus) actionPos=0;
  actionPos=std::clamp(actionPos,0,std::max(0,int(opts.size())-1));
  if(climateSlider(opts)==0) setAdjustment(opts[0],opts[0].params[opts[0].field].get<double>());
}
void restoreClimate() {
  string id=climatePending; climatePending.clear();
  for(auto &e:dash.all) if(e.id==id && !actions(e).empty()) {initClimate(e,false);return;}
}
void applyClimate(const Action &a) {
  if(!online)return;
  auto cmd=selectedAction; cmd.service=a.service; cmd.params=a.params;
  if(a.step>0) cmd.params[a.field]=adjustValue;
  climatePending=selectedAction.id; start(false,cmd);
  if(!worker) restoreClimate();
}
void openSummaryPopup(int kind) {summaryPopup=kind;popupPos=0;dirty=true;}
int roomCount() {return int(dash.roomGroups().size());}
int summaryFocusCount() {return dash.inside?9+roomCount():9;}
void openInteriorRoom(int i) {
  auto groups=dash.roomGroups();
  if(i<0 || i>=int(groups.size())) return;
  showTab(Rooms); dash.room=groups[i].id.substr(5); dash.roomFromInterior=true; showTab(Rooms);
}
string stateText(const Entity &e) {
  if(e.state=="home") return tr("En casa","At home","在宅");
  if(e.state=="not_home") return tr("Fuera","Away","外出");
  if(e.state=="on") return tr("Encendida","On","オン");
  if(e.state=="off") return tr("Apagada","Off","オフ");
  if(e.state=="open") return tr("Abierta","Open","開");
  if(e.state=="closed") return tr("Cerrada","Closed","閉");
  if(e.state=="cool") return tr("Frío","Cool","冷房");
  if(e.state=="heat") return tr("Calor","Heat","暖房");
  if(e.state=="auto" || e.state=="heat_cool") return tr("Automático","Auto","自動");
  if(!available(e)) return tr("No disponible","Unavailable","利用不可");
  return e.state;
}
string deviceType(const Entity &e){
  auto d=e.domain();
  if(d=="light")return tr("Luz","Light","照明");
  if(d=="switch")return tr("Interruptor","Switch","スイッチ");
  if(d=="climate")return tr("Clima","Climate","空調");
  if(d=="cover")return tr("Persiana","Cover","シャッター");
  if(d=="fan")return tr("Ventilador","Fan","扇風機");
  if(d=="media_player")return tr("Multimedia","Media","メディア");
  if(d=="vacuum")return tr("Aspirador","Vacuum","掃除機");
  if(d=="scene")return tr("Escena","Scene","シーン");
  if(d=="camera")return tr("Cámara","Camera","カメラ");
  if(d=="sensor")return tr("Sensor","Sensor","センサー");
  return d;
}
string climateActionLabel(const Action &a) {
  if(a.service=="set_hvac_mode") {
    if(a.name=="cool") return tr("Frío","Cool","冷房");
    if(a.name=="heat") return tr("Calor","Heat","暖房");
    if(a.name=="off") return tr("Apagado","Off","オフ");
    if(a.name=="auto" || a.name=="heat_cool") return tr("Automático","Auto","自動");
    if(a.name=="dry") return tr("Seco","Dry","除湿");
    if(a.name=="fan_only") return tr("Ventilador","Fan only","送風");
  }
  if(a.service=="set_fan_mode") return tr("Vent. · ","Fan · ","風量 · ")+a.name;
  if(a.service=="set_preset_mode") return tr("Perfil · ","Preset · ","プリセット · ")+a.name;
  if(a.service=="set_swing_mode") return tr("Aleta · ","Swing · ","風向 · ")+a.name;
  if(a.service=="set_swing_horizontal_mode") return tr("Aleta H · ","H swing · ","左右風向 · ")+a.name;
  return a.name;
}
bool climateActive(const Action &a) {
  if(a.service=="set_hvac_mode") return selectedAction.state==a.name;
  for(auto field:{"fan_mode","preset_mode","swing_mode","swing_horizontal_mode"})
    if(a.params.contains(field)) return str(selectedAction.attrs,field)==a.name;
  return false;
}
string degrees(double v) {
  char b[32]; snprintf(b,sizeof b,std::abs(v-std::round(v))<0.001?"%.0f°":"%.1f°",v);return b;
}
void drawClimate() {
  auto opts=actions(selectedAction); int slider=climateSlider(opts), first=slider==0?1:0;
  rect(145,82,910,522,mint,24);rect(148,85,904,516,navy,22);
  label(175,133,selectedAction.name,32,860);
  Action currentMode{selectedAction.state,"set_hvac_mode"};
  string current=tr("Climatización","Climate","空調")+" · "+climateActionLabel(currentMode);
  if(selectedAction.attrs.contains("current_temperature") && selectedAction.attrs["current_temperature"].is_number())
    current+="   ·   "+tr("Actual ","Current ","現在 ")+degrees(selectedAction.attrs["current_temperature"].get<double>());
  label(175,163,current,20,840,cyan);
  if(slider==0) {
    auto &a=opts[0]; bool focus=actionPos==0;
    rect(171,180,858,130,focus?mint:0x29465e,16);rect(174,183,852,124,panel,14);
    label(194,213,tr("Temperatura objetivo","Target temperature","設定温度"),22,380,muted);
    label(193,268,degrees(adjustValue),44,170,mint);
    rect(371,242,454,10,0x405972,5);
    int fill=int(454*(adjustValue-a.lo)/(a.hi-a.lo));
    if(fill>0) rect(371,242,fill,10,mint,5);
    rect(364+fill,233,16,28,white,8);
    label(370,285,degrees(a.lo),17,100,muted);label(780,285,degrees(a.hi),17,70,muted);
    rect(850,222,155,61,focus?mint:0x205451,12);
    label(870,261,tr("A Aplicar","A Apply","A 適用"),22,126,focus?navy:mint);
  }
  int top=slider==0?322:190, rows=slider==0?4:7, count=rows*4;
  int page=std::max(0,actionPos-first)/count, n=int(opts.size())-first;
  label(175,top+21,tr("Modos y ajustes","Modes and settings","モードと設定"),21,500,cyan);
  if(n>count) {label(700,top+21,"ZL  <    "+std::to_string(page+1)+" / "+std::to_string((n+count-1)/count)+"    >  ZR",18,320,muted);}
  for(int j=0;j<count && first+page*count+j<(int)opts.size();j++) {
    int i=first+page*count+j, x=172+j%4*215,y=top+31+j/4*49;
    bool focus=i==actionPos, active=climateActive(opts[i]);
    rect(x,y,207,42,focus?mint:active?0x205451:panel,10);
    label(x+10,y+27,climateActionLabel(opts[i]),17,177,focus?navy:active?mint:white);
    if(active) rect(x+190,y+14,9,9,focus?navy:mint,5);
  }
  string hint=worker?tr("Actualizando…","Refreshing…","更新中…"):message.empty()?tr("↑ ↓ Elegir   ← → Ajustar / elegir   A Aplicar   B Volver","↑ ↓ Select   ← → Adjust / select   A Apply   B Back","↑ ↓ 選択   ← → 調整 / 選択   A 適用   B 戻る"):localError(message);
  label(175,585,hint,18,850,message.empty()?muted:amber);
}

bool directAction(const Entity &e) {
  auto a=actions(e);
  if (a.empty() || !online) return false;
  if(e.domain()=="climate") {initClimate(e);return true;}
  if(quickToggle(e)) {
    auto cmd=e; cmd.service=a.front().service; cmd.params=a.front().params;
    start(false,cmd); return true;
  }
  for(int i=0;i<(int)a.size();++i) if(a[i].step>0) {
    selectedAction=e; actionPos=i; adjusting=true; fromSummary=false; screen=Confirm;
    setAdjustment(a[i],a[i].params[a[i].field].get<double>()); return true;
  }
  return false;
}
void openActions(const Entity &e, bool summary=false) {
  if(actions(e).empty() || !online) return;
  if(e.domain()=="climate") {initClimate(e);fromSummary=summary;return;}
  selectedAction=e; actionPos=0; adjusting=false; fromSummary=summary; screen=Confirm;
}
void openDetail(const Entity &e) {
  detailEntity=e;screen=Detail;historyValues.clear();historyTimes.clear();historyTimed=false;historyHours=24;cameraAuto=false;cameraLast=SDL_GetTicks();
  if(cameraTexture){SDL_DestroyTexture(cameraTexture);cameraTexture=nullptr;}
  start(false,{}, {},e);
}
void refreshDetail(){if(!worker)start(false,{}, {},detailEntity);}
void closeDetail(){
  screen=Live;cameraAuto=false;message.clear();
  if(cameraTexture){SDL_DestroyTexture(cameraTexture);cameraTexture=nullptr;}
  historyValues.clear();historyTimes.clear();historyTimed=false;
}
void openNotices(){noticeOpen=true;noticeDetail=false;noticePos=noticeLine=0;events.inbox.requested=true;dirty=true;}
string settingsName(int i){
  string names[]={tr("Escenas","Scenes","シーン"),tr("Cámaras","Cameras","カメラ"),tr("Energía e historial","Energy & history","エネルギーと履歴"),
    tr("Modo nocturno","Night mode","ナイトモード"),tr("Actualización","Refresh interval","更新間隔"),tr("Indicadores automáticos","Automatic metrics","自動インジケーター"),
    tr("Idioma","Language","言語"),tr("Reconectar","Reconnect","再接続"),tr("Cambiar servidor","Change server","サーバー変更")};
  return names[i];
}
void drawSettings(){
  label(35,135,tr("Ajustes de mi casa","My home settings","ホーム設定"),34,900);
  string values[]={"", "", "",dash.dim?tr("Activado","On","オン"):tr("Desactivado","Off","オフ"),std::to_string(dash.refreshSeconds)+tr(" s"," s"," 秒"),tr("Restablecer los seis indicadores","Reset all six metrics","6つの指標をリセット"),language==En?"English":language==Ja?"日本語":"Español", online?(events.connected.load()?tr("Conectado · eventos","Connected · events","接続済み · イベント"):tr("Conectado · REST","Connected · REST","接続済み · REST")):tr("Sin conexión","Offline","オフライン"),tr("Volver a configuración","Return to setup","初期設定に戻る")};
  for(int i=0;i<9;i++){
    int x=30+(i%3)*387,y=169+(i/3)*139;
    bool focus=i==settingsPos;
    rect(x,y,370,120,focus?mint:0x29465e,19);rect(x+3,y+3,364,114,panel,16);
    label(x+20,y+48,settingsName(i),24,332,focus?mint:white);
    label(x+20,y+84,values[i].empty()?tr("Abrir →","Open →","開く →"):values[i],18,332,muted);
  }
}
// Wrap text by actual glyph width, never splitting UTF-8 codepoints.
vector<string> wrappedLines(const string &text,int size,int limit){
  string input=text;std::replace(input.begin(),input.end(),'\t',' ');
  vector<string> rows;
  float scaleMain=stbtt_ScaleForMappingEmToPixels(&font,size);
  float scaleJp=hasJpFont?stbtt_ScaleForMappingEmToPixels(&jpFont,size):scaleMain;
  size_t p=0,start=0,lastSpace=string::npos;
  int width=0;
  while(p<input.size()){
    size_t from=p;unsigned char lead=input[p++];int cp=lead;
    if(lead>=192){int n=lead<224?1:lead<240?2:3;cp=lead&((1<<(6-n))-1);while(n--&&p<input.size())cp=cp*64+(static_cast<unsigned char>(input[p++])&63);}
    if(cp=='\n'){rows.push_back(input.substr(start,from-start));start=p;lastSpace=string::npos;width=0;continue;}
    int glyph=0;auto *f=pickFont(cp,glyph);
    float scale=f==&jpFont?scaleJp:scaleMain;
    int adv,b;stbtt_GetGlyphHMetrics(f,glyph,&adv,&b);int pixels=int(adv*scale+.5f);
    if(width+pixels>limit&&from>start){
      size_t stop=lastSpace!=string::npos&&lastSpace>start?lastSpace:from;
      rows.push_back(input.substr(start,stop-start));
      p=stop;
      while(p<input.size()&&input[p]==' ')++p;
      start=p;lastSpace=string::npos;width=0;continue;
    }
    if(cp==' ')lastSpace=from;
    width+=pixels;
  }
  if(start<input.size()||rows.empty())rows.push_back(input.substr(start));
  return rows;
}
string noticeTitle(const Notice &n){return n.title.empty()?tr("Notificación","Notification","通知"):n.title;}
void drawNotices(){
  rect(160,85,880,505,mint,24);rect(163,88,874,499,navy,22);
  if(noticeDetail){
    label(190,138,noticeTitle(selectedNotice),32,800);
    label(190,168,selectedNotice.created,17,800,muted);
    auto lines=wrappedLines(selectedNotice.message,23,785);
    int pages=std::max(1,int((lines.size()+11)/12));
    noticeLine=std::clamp(noticeLine,0,pages-1);
    for(int i=0;i<12 && noticeLine*12+i<(int)lines.size();i++)label(190,205+i*26,lines[noticeLine*12+i],23,800);
    rect(185,528,75,46,panel,10);label(212,558,"<",22,45,mint);
    label(272,558,std::to_string(noticeLine+1)+" / "+std::to_string(pages),20,88,mint);
    rect(345,528,55,46,panel,10);label(365,558,">",22,30,mint);
    rect(710,528,290,46,panel,10);label(730,558,tr("B Volver a notificaciones","B Back to notifications","B 通知一覧に戻る"),20,260,mint);
    return;
  }
  label(190,138,tr("Notificaciones","Notifications","通知")+" · "+std::to_string(notices.rows.size()),32,800);
  string status=notices.status==NoticeStatus::Ready?tr("Home Assistant · Solo lectura","Home Assistant · Read only","Home Assistant · 読み取り専用"):notices.status==NoticeStatus::Unavailable?tr("No disponible · WebSocket requerido","Unavailable · WebSocket required","利用不可 · WebSocket が必要です"):notices.status==NoticeStatus::Disconnected?tr("Sin conexión · Últimos datos","Disconnected · Last known data","切断中 · 最終取得データ"):tr("Esperando a Home Assistant…","Waiting for Home Assistant…","Home Assistant を待機中…");
  label(190,168,status,18,800,notices.status==NoticeStatus::Ready?muted:amber);
  noticePos=std::clamp(noticePos,0,std::max(0,int(notices.rows.size())-1));
  int page=noticePos/5;
  if(notices.rows.empty() && notices.status==NoticeStatus::Ready)label(190,260,tr("No hay notificaciones","No notifications","通知はありません"),28,800,mint);
  for(int i=0;i<5 && page*5+i<(int)notices.rows.size();i++){
    auto &n=notices.rows[page*5+i];int y=183+i*65;bool focus=noticePos==page*5+i;
    rect(185,y,830,59,focus?mint:panel,12);if(focus)rect(188,y+3,824,53,panel,10);
    label(200,y+24,noticeTitle(n),23,690);
    auto preview=n.message.substr(0,n.message.find('\n'));label(200,y+47,preview,17,760,muted);
    label(975,y+37,">",24,25,mint);
  }
  rect(185,528,75,46,panel,10);label(212,558,"<",22,45,mint);
  label(272,558,std::to_string(page+1)+" / "+std::to_string(std::max(1,int((notices.rows.size()+4)/5))),20,88,mint);
  rect(345,528,55,46,panel,10);label(365,558,">",22,30,mint);
  rect(415,528,230,46,panel,10);label(430,558,tr("X Actualizar","X Refresh","X 更新"),21,210,mint);
  label(675,558,tr("A Leer    B Volver","A Read    B Back","A 開く    B 戻る"),21,330,mint);
}
void drawDetail(){
  rect(145,76,910,526,mint,24);rect(148,79,904,520,navy,22);
  label(175,126,detailEntity.name,32,detailEntity.domain()=="camera"?850:535);
  if(detailEntity.domain()=="camera"){
    label(175,155,cameraAuto?tr("Instantáneas automáticas · cada 3 s","Automatic snapshots · every 3 s","自動スナップショット · 3秒ごと"):tr("Instantánea · actualización manual","Snapshot · manual refresh","スナップショット · 手動更新"),19,840,muted);
    if(cameraTexture){double scale=std::min(830./cameraW,350./cameraH);int w=int(cameraW*scale),h=int(cameraH*scale);SDL_Rect dst{600-w/2,170+(350-h)/2,w,h};SDL_RenderCopy(r,cameraTexture,nullptr,&dst);}
    rect(175,550,210,39,panel,9);label(190,577,tr("A Actualizar","A Refresh","A 更新"),21,185,mint);
    rect(400,550,350,39,cameraAuto?0x205451:panel,9);label(415,577,cameraAuto?tr("X Auto activado","X Auto on","X 自動更新 オン"):tr("X Auto desactivado","X Auto off","X 自動更新 オフ"),21,325,mint);
    rect(765,550,260,39,panel,9);label(790,577,tr("B Volver","B Back","B 戻る"),21,225,mint);
    if(worker||!message.empty()||!cameraTexture)label(175,540,worker?tr("Actualizando…","Refreshing…","更新中…"):message.empty()?tr("Sin imagen","No image","画像がありません"):localError(message),19,840,amber);
  } else {
    label(175,155,tr("Historial","History","履歴")+" · "+std::to_string(historyHours)+tr(" h"," h","時間")+(historyTimed?tr(" · Eje temporal"," · Time axis"," · 時間軸"):tr(" · Orden de muestras"," · Sample order"," · サンプル順")),19,620,muted);
    const int hours[]={1,6,24};
    for(int i=0;i<3;i++){int x=725+i*100;rect(x,120,92,42,historyHours==hours[i]?0x205451:panel,9);label(x+19,148,std::to_string(hours[i])+" h",21,72,historyHours==hours[i]?mint:white);}
    if(!historyValues.empty()){
      double lo=*std::min_element(historyValues.begin(),historyValues.end()),hi=*std::max_element(historyValues.begin(),historyValues.end());
      double range=hi>lo?hi-lo:1;
      rect(203,203,794,296,panel,14);
      label(210,193,J(hi).dump()+" "+detailEntity.unit,18,390,cyan);
      label(210,518,J(lo).dump()+" "+detailEntity.unit,18,390,cyan);
      auto xpos=[&](size_t i){double f=historyTimed?(historyTimes[i]-(double(historyEnd)-historyHours*3600))/(historyHours*3600):double(i)/std::max<size_t>(1,historyValues.size()-1);return 218+int(760*std::clamp(f,0.,1.));};
      color(0x29465e);for(int i=1;i<4;i++){int x=218+190*i;SDL_RenderDrawLine(r,x,213,x,490);}
      color(mint); int px=xpos(0),py=488-int(266*(historyValues.front()-lo)/range);
      for(size_t i=0;i<historyValues.size();++i){int x=xpos(i),y=488-int(266*(historyValues[i]-lo)/range);SDL_RenderDrawLine(r,px,py,x,y);px=x;py=y;}
      if(historyTimed){
        label(210,545,historyHours==1?"-60 min":"-"+std::to_string(historyHours)+" h",18,180,muted);
        label(565,545,historyHours==1?"-30 min":"-"+std::to_string(historyHours/2)+" h",18,150,muted);
        label(930,545,tr("Ahora","Now","現在"),18,80,muted);
      }
    }
    if(worker||!message.empty()||historyValues.empty())label(175,540,worker?tr("Cargando…","Loading…","読み込み中…"):message.empty()?tr("Sin datos disponibles","No data available","データがありません"):localError(message),20,840,amber);
    rect(175,550,270,39,panel,9);label(190,577,tr("A Actualizar","A Refresh","A 更新"),21,245,mint);
    label(480,577,tr("ZL/ZR Periodo","ZL/ZR Period","ZL/ZR 期間切替"),21,260,muted);
    rect(765,550,260,39,panel,9);label(790,577,tr("B Volver","B Back","B 戻る"),21,225,mint);
  }
}
void draw() {
  color(navy);
  SDL_RenderClear(r);
  if (screen == Home) {
    img({0, 0, 1199, 650}, {0, 0, 1200, 675});
    rect(0, 125, 480, 460, navy);
    label(49, 219, tr("Conecta", "Connect", "ホームを"), 77, 420);
    label(49, 302, tr("tu casa", "your home", "接続しよう"), 74, 430);
    int count = savedServer ? 3 : 2;
    int top = savedServer ? 330 : 376, step = savedServer ? 77 : 107;
    for (int i = 0; i < count; ++i) {
      rect(52, top + step * i, 417, savedServer ? 65 : 89, menu == i ? mint : panel, 17);
      string name = savedServer && i == 0 ? (worker ? tr("Conectando…", "Connecting…", "接続中…") : tr("Entrar en mi casa", "Enter my home", "マイホームを開く"))
          : i == count - 1 ? tr("Probar demo", "Try Demo", "デモを試す")
          : savedServer ? tr("Cambiar servidor", "Change server", "サーバーを変更") : tr("Configurar servidor", "Configure Server", "サーバーを設定");
      label(76, top + step * i + (savedServer ? 43 : 56), name, 29, 370, menu == i ? navy : white);
    }
    if (!message.empty()) label(52, 580, localError(message), 18, 420, 0xffbb95);
    rect(50, 597, 379, 57, panel, 18);
    rect(444, 605, 371, 45, navy, 14);
    label(462, 634, "Alberto Antonio Mariscal Casado", 20, 350, 0xc0cee3);
    label(
        75, 634,
        tr("X    Idioma     ‹  Español  ›", "X    Language     ‹  English  ›",
           "X    言語       ‹  日本語  ›"),
        22, 348, mint);
    if (language != Es) {
      rect(820, 591, 380, 84, navy);
      label(875, 639, tr("A   Seleccionar    B   Volver", "A   Select        B   Back", "A   選択          B   戻る"), 24, 320);
    }
  } else if (screen == Pair) {
    label(54, 85, tr("Configurar con el móvil", "Set up by phone", "スマホで設定"), 44, 1070);
    auto &q = *pairer.qr;
    int n = q.getSize(), m = 420 / (n + 8), side = (n + 8) * m;
    rect(55, 146, side, side, 0xffffff);
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++)
        if (q.getModule(x, y))
          rect(55 + (4 + x) * m, 146 + (4 + y) * m, m, m, 0);
    label(509, 183,
          tr("1   Escanea en la misma Wi-Fi.", "1   Scan on the same Wi-Fi.",
             "1   同じWi-FiでQRを読み取る"),
          29, 671);
    label(509, 242,
          tr("2   Verifica la huella del certificado.",
             "2   Check the certificate fingerprint.",
             "2   証明書のフィンガープリントを確認"),
          27, 671);
    label(509, 289,
          tr("Si no puedes verificarla, cancela.",
             "If you cannot verify it, cancel.",
             "確認できない場合はキャンセルしてください。"),
          24, 669, 0xffcb96);
    label(509, 346, "SHA-256", 20, 590, mint);
    for (int j = 0; j < 2; j++)
      label(509, 381 + j * 32, pairer.fingerprint.substr(j * 32, 32), 23, 680);
    label(509, 484,
          tr("3   Introduce URL y token en el móvil.",
             "3   Enter URL and token on your phone.",
             "3   スマホでURLとトークンを入力"),
          26, 670);
    label(509, 546,
          tr("Un solo uso   /   Caduca en 3 minutos",
             "One use   /   Expires in 3 minutes",
             "1回限り   /   3分で有効期限切れ"),
          22, 650, mint);
    label(950, 638, tr("B   Cancelar", "B   Cancel", "B   キャンセル"), 24, 230);
  } else if (screen == Review) {
    label(65, 150, tr("¿Conectar a este servidor?", "Connect to this server?", "このサーバーに接続しますか？"),
          44, 1100);
    for (int i = 0; i < 6; i++)
      if (i * 44 < (int)job.api.url.size())
        label(65, 230 + i * 38, job.api.url.substr(i * 44, 44), 24, 1100, mint);
    if (job.api.url.starts_with("http://"))
      label(65, 477,
            tr("HTTP local: el token se enviará sin cifrar. Usa solo una red "
               "de confianza.",
               "Local HTTP sends your token in plain text. Use only a trusted "
               "network.",
               "ローカルHTTPではトークンが平文で送信されます。信頼できるネットワークのみで使用してください。"),
            24, 1100, 0xffbb95);
    label(65, 540, tr("Solo para esta sesión", "For this session only", "このセッションのみ有効"), 26,
          990);
    label(65, 638, tr("A    Conectar", "A    Connect", "A    接続"), 26, 450, mint);
    label(950, 638, tr("B    Cancelar", "B    Cancel", "B    キャンセル"), 26, 230);
  } else if (screen == Setup) {
    img({0, 0, 1199, 650}, {0, 0, 1200, 675});
    rect(22, 118, 552, 509, navy, 24);
    label(449, 156, "0.5.1", 18, 110, mint);
    label(52, 203, tr("Configurar servidor", "Configure Server", "サーバー設定"), 43, 515);
    string choices[] = {
        addr,
        string(std::min<size_t>(secret.size(), 16), '*') +
            (secret.empty() ? tr("Token de acceso", "Access token", "アクセストークン")
                            : "   (" + std::to_string(secret.size()) + ")"),
        worker ? tr("Conectando…", "Connecting…", "接続中…")
               : tr("Conectar y guardar", "Connect and save", "接続して保存"),
        tr("Cargar servidor.json", "Load servidor.json", "servidor.json を読み込む")};
    for (int i = 0; i < 4; i++) {
      rect(52, 230 + i * 71, 505, 60, field == i ? mint : panel, 14);
      label(73, 269 + i * 71, choices[i], 23, 464, field == i ? navy : white);
    }
    rect(52, 514, 505, 60, field == 4 ? mint : panel, 14);
    label(73, 553, tr("Configurar con QR", "Set up with QR", "QRコードで設定"), 23, 459,
          field == 4 ? navy : white);
    if (language != Es) {
      rect(820, 591, 380, 84, navy);
      label(875, 639, tr("A   Seleccionar    B   Volver", "A   Select        B   Back", "A   選択          B   戻る"), 24, 320);
    }
    label(52, 608,
          message.empty() ? tr("El token se guarda en la tarjeta SD.",
                               "Token is saved on the SD card.",
                               "トークンはSDカードに保存されます。")
                          : localError(message),
          19, 518, message.empty() ? white : 0xffbb95);
  } else if (screen == Typing || screen == Find) {
    if (screen == Find) {
      label(65, 90, tr("Buscar por nombre o ID", "Search name or ID", "名前またはIDで検索"), 36,
            1090);
      label(65, 155, dash.draft + "_", 28, 1080, mint);
    } else {
      label(65, 90,
            field ? tr("Token de acceso", "Access token", "アクセストークン")
                  : tr("URL del servidor", "Server URL", "サーバーURL"),
            42, 1050);
      label(65, 160,
            field ? string(std::min<size_t>(secret.size(), 22), '*') + "   " +
                        std::to_string(secret.size())
                  : addr.substr(addr.size() > 54 ? addr.size() - 54 : 0),
            26, 1080, mint);
    }
    for (int i = 0; i < 48; i++) {
      int x = 60 + i % 12 * 90, y = 212 + i / 12 * 86;
      rect(x, y, 81, 75, letter == i ? mint : panel, 14);
      label(x + 18, y + 47, keyname(i), 23, 60, letter == i ? navy : white);
    }
    label(68, 630,
          tr("A   Escribir      X   Borrar      May   Mayúsculas      OK   "
             "Siguiente      Fin   Volver",
             "A   Type       X   Delete       Shift   Uppercase       OK   "
             "Next       End   Return",
             "A   入力      X   削除      大   大文字切替      OK   次へ      完了   戻る"),
          23, 1090);
  } else {
    if (screen == Demo) {
      img({0, 660, 1199, 156}, {0, 0, 1200, 161});
      if (language != Es) {
        rect(0, 84, 480, 76, navy);
        label(53, 141, tr("Mi casa", "My Home", "マイホーム"), 53, 430);
      }
    } else
      nav();
    if ((screen == Live || screen == Confirm) && dash.tab == Summary)
      summary();
    else if(dash.tab==Settings && screen!=Demo) drawSettings();
    else {
      if (screen != Demo) {
        string roomTitle = dash.room == "Sin asignar / Unassigned" ? tr("Sin asignar / Unassigned", "Sin asignar / Unassigned", "未割り当て") : dash.room;
        label(36, 136,
              dash.assign >= 0 ? tr("Indicador ", "Metric ", "インジケーター ") +
                                     std::to_string(dash.assign + 1)
                               : (dash.tab == Rooms && !dash.room.empty() ? roomTitle : titleFor(dash.tab)),
              34, 412);
        if (dash.tab == Everything)
          label(451, 132,
                dash.query.empty() ? tr("Buscar", "Search", "検索") : dash.query, 22,
                360, mint);
      }
      if(dash.tab==Rooms && !dash.areasOk) label(450,132,tr("Áreas no disponibles","Areas unavailable","エリア情報を取得できません"),18,420,amber);
      int base = pos / 6 * 6;
      if (items.size() > 6)
        label(930, 135,
              "<    " + std::to_string(pos / 6 + 1) + " / " +
                  std::to_string((items.size() + 5) / 6) + "    >",
              25, 220);
      if (items.empty())
        label(40, 300,
              dash.tab == Favorites
                  ? tr("Pulsa Y sobre una tarjeta para guardarla aquí",
                       "Press Y on a card to save it here",
                       "カードで Y を押すとお気に入りに登録できます")
                  : tr("Sin resultados", "No matches", "該当する項目がありません"),
              30, 920);
      SDL_Rect pics[] = {{39, 837, 172, 164},   {435, 835, 147, 166},
                         {801, 838, 164, 162},  {37, 1035, 172, 170},
                         {436, 1037, 155, 167}, {803, 1038, 160, 169}};
      for (int i = 0; i < 6 && base + i < (int)items.size(); i++) {
        auto &e = items[base + i];
        int x = 29 + i % 3 * 387, y = 173 + i / 3 * 205;
        rect(x, y, 370, 189, pos == base + i ? mint : 0x415572, 23);
        int gap = pos == base + i ? 4 : 1;
        rect(x + gap, y + gap, 370 - 2 * gap, 189 - 2 * gap, panel, 22 - gap);
        if (screen != Demo && dash.pinned(e.id))
          rect(x + 330, y + 14, 21, 21, mint, 10);
        bool roomCard = dash.tab == Rooms && dash.room.empty();
        auto opts=actions(e);
        int tint=opts.empty()?cyan:mint;
        rect(x+17,y+17,144,29,0x243b59,9);
        label(x+25,y+38,roomCard?tr("Estancia","Room","部屋"):deviceType(e),16,130,tint);
        string cardName = (roomCard && e.name == "Sin asignar / Unassigned") ? tr("Sin asignar / Unassigned", "Sin asignar / Unassigned", "未割り当て") : e.name;
        label(x+18,y+78,cardName,25,332);
        string value=roomCard?e.state+tr(" dispositivos"," devices"," 台のデバイス"):e.temp.empty()?stateText(e)+(e.unit.empty()?"":" "+e.unit):e.temp+"  "+stateText(e);
        if(e.domain()=="scene")value=e.state=="unavailable"?tr("No disponible","Unavailable","利用不可"):tr("Escena","Scene","シーン");
        if(e.domain()=="camera")value=available(e)?tr("Instantánea","Snapshot","スナップショット"):tr("No disponible","Unavailable","利用不可");
        label(x+18,y+123,value,30,332,e.state=="on"?amber:white);
        if(e.domain()=="light" && e.attrs.contains("brightness") && e.attrs["brightness"].is_number() && e.state=="on") {
          int pct=int(std::clamp(e.attrs["brightness"].get<double>(),0.,255.)*100/255);
          rect(x+236,y+19,83,7,0x405972,3);if(pct)rect(x+236,y+19,std::max(3,pct*83/100),7,amber,3);
        }
        rect(x+17,y+140,336,35,opts.empty()?0x243b59:0x205451,10);
        if(!roomCard && e.domain()!="climate" && !opts.empty() && screen!=Demo && dash.assign<0 && (quickToggle(e) || std::any_of(opts.begin(),opts.end(),[](const Action &a){return a.step>0;}))) {
          rect(x+17,y+140,200,35,0x205451,10);
          rect(x+225,y+140,128,35,0x243b59,10);
          label(x+29,y+164,quickToggle(e)?opts.front().name:tr("Ajustar","Adjust","調整"),19,180,mint);
          label(x+235,y+164,tr("Ajustes","Details","詳細"),19,110,cyan);
        } else label(x+29,y+164,roomCard?tr("A  Abrir habitación","A  Open room","A  部屋を開く"):(domain(e,"camera")?tr("A Ver cámara","A View camera","A カメラを見る"):energy(e)?tr("A Historial","A History","A 履歴を見る"):opts.empty()?tr("No disponible","Unavailable","利用不可"):tr("A  Controlar","A  Control","A  操作する")),19,310,tint);
      }
    }
    if (screen == Demo) {
      label(34, 640, tr("Modo demo", "Demo mode", "デモモード"), 22, 480, mint);
      label(855, 640, tr("A  Seleccionar    B  Volver", "A  Select    B  Back", "A  選択      B  戻る"),
            24, 330);
    } else {
      string hint =
          message.empty()
              ? (dash.failed
                     ? tr("No se pudo guardar en SD", "Could not save to SD", "SDカードに保存できませんでした")
                 : worker ? tr("Actualizando…", "Refreshing…", "更新中…")
                 : dash.tab == Summary
                     ? (dash.inside ? tr("A  Abrir / Controlar    ZL / ZR  Estancias    Y  Exterior","A Open / Control    ZL / ZR Rooms    Y Exterior","A 開く・操作    ZL / ZR 部屋切替    Y 外観") : tr("A Abrir · ZR Asignar · ZL Restaurar · Y Interior","A Open · ZR Assign · ZL Reset · Y Interior","A 開く · ZR 割当 · ZL リセット · Y 室内"))
                 : items.empty() ? ""
                                 : items[pos].name + "   /   " + items[pos].id)
              : localError(message);
      if(dash.tab==Favorites && !items.empty() && message.empty() && !worker)hint=tr("ZL / ZR Reordenar favorito","ZL / ZR Reorder favorite","ZL / ZR お気に入りを並び替え");
      label(35, 615, hint, 18, online?1120:750, message.empty() ? muted : amber);
      label(35, 654, tr("L / R   Vistas", "L / R   Tabs", "L / R   タブ"), 19, 180, cyan);
      label(218,654,dash.tab==Summary?tr("X Actualizar","X Refresh","X 更新"):dash.tab==Settings?tr("X Actualizar","X Refresh","X 更新"):(!items.empty() && quickToggle(items[pos])?tr("X Enc./Apag.","X Toggle","X オン/オフ"):tr("X Actualizar","X Refresh","X 更新")),19,184);
      if(!online)label(810,615,tr("Sin conexión · reintentando","Offline · retrying","オフライン · 再接続中"),17,380,amber);
      label(416, 654, tr("–   Buscar", "–   Search", "–   検索"), 19, 162, mint);
      label(592, 654,
            (dash.tab == Settings || (dash.tab==Rooms && dash.room.empty())) ? "" : dash.tab == Summary ? tr("Y   Vista", "Y   View", "Y   表示切替")
                                : tr("Y   Favorito", "Y   Favorite", "Y   お気に入り"),
            19, 175);
      label(798, 654,
            dash.assign >= 0 ? tr("A   Asignar", "A   Assign", "A   割当")
                             : tr("A   Elegir", "A   Select", "A   選択"),
            19, 164);
      label(1018, 654, tr("B   Volver", "B   Back", "B   戻る"), 19, 162);
    }
    if (screen==Detail)drawDetail();
    else if (climatePanel()) drawClimate();
    else if (screen == Confirm) {
      auto opts=actions(selectedAction);
      rect(220, 100, 760, 495, mint, 26);
      rect(223, 103, 754, 489, navy, 24);
      label(255, 151, selectedAction.name, 32, 680);
      label(255, 185, stateText(selectedAction), 22, 680, cyan);
      if(adjusting && actionPos<(int)opts.size()) {
        auto &a=opts[actionPos];
        label(255,255,a.name,32,680);
        string value=a.field=="volume_level"?std::to_string(int(std::round(adjustValue*100)))+"%":J(adjustValue).dump()+(a.field=="temperature"?"°":a.field=="color_temp_kelvin"?" K":"%");
        label(255,325,value,48,680,mint);
        rect(280,385,640,12,panel,6);
        int fill=int(640*(adjustValue-a.lo)/(a.hi-a.lo));
        if(fill>0) rect(280,385,fill,12,mint,6);
        rect(270+fill,375,20,32,white,8);
        label(280,450,J(a.lo).dump(),20,200);
        label(800,450,J(a.hi).dump(),20,120);
        label(255,568,tr("A Aplicar   B Cancelar   ← → Ajustar","A Apply   B Cancel   ← → Adjust","A 適用   B キャンセル   ← → 調整"),23,680,mint);
      } else {
      int base=actionPos/8*8;
      for(int i=0;i<8 && base+i<(int)opts.size();++i) {
        int x=250+(i%2)*355,y=205+(i/2)*77;
        bool focus=base+i==actionPos;
        rect(x,y,340,65,focus?mint:panel,14);
        label(x+18,y+42,opts[base+i].name,24,305,focus?navy:white);
      }
      label(255, 568, tr("A  Ejecutar     B  Cancelar", "A  Execute     B  Cancel", "A  実行       B  キャンセル"), 23, 680, mint);
      }
    }
  }
  if(summaryPopup>=0) {
    auto list=summaryEntries(dash.all,summaryPopup);
    popupPos=std::min(popupPos,std::max(0,int(list.size())-1));
    int page=popupPos/6;
    rect(160,85,880,505,mint,24); rect(163,88,874,499,navy,22);
    string title=summaryPopup==0?tr("Alertas","Alerts","アラート"):summaryPopup==1?tr("Presencia","Presence","在宅状況"):tr("Luces","Lights","照明");
    label(190,138,title+" · "+std::to_string(list.size()),34,800);
    if(list.empty()) label(190,260,summaryPopup==0?tr("Sin alertas activas","No active alerts","アクティブなアラートはありません"):tr("Sin dispositivos","No devices","デバイスがありません"),28,800,mint);
    for(int i=0;i<6 && page*6+i<(int)list.size();++i) {
      auto &e=list[page*6+i]; int y=155+i*61; bool focus=popupPos==page*6+i;
      rect(185,y,830,55,focus?mint:panel,12);if(focus)rect(188,y+3,824,49,panel,10);
      label(200,y+23,e.name,22,590);
      auto alertKind = [](const string &k) -> string {
        if (language != Ja) return k;
        if (k == "door") return "ドア";
        if (k == "window") return "窓";
        if (k == "garage_door") return "ガレージドア";
        if (k == "opening") return "開閉";
        if (k == "smoke") return "煙";
        if (k == "gas") return "ガス";
        if (k == "moisture") return "水漏れ";
        if (k == "carbon_monoxide") return "一酸化炭素";
        if (k == "battery") return "バッテリー";
        if (k == "problem") return "異常";
        if (k == "safety") return "安全";
        return k;
      };
      string details=(e.area.empty()?string(""):e.area+" · ")+(summaryPopup==0?(e.state=="unavailable"?tr("Sin conexión","Offline","オフライン"):alertKind(e.kind)+" · "+stateText(e)+(e.unit.empty()?"":" "+e.unit)):stateText(e));
      label(200,y+45,details,17,590,summaryPopup==0?amber:muted);
      if(summaryPopup==2 && quickToggle(e)) {
        rect(795,y+7,205,41,e.state=="on"?0x205451:0x29465e,11);
        label(814,y+34,e.state=="on"?tr("Apagar","Turn off","オフにする"):tr("Encender","Turn on","オンにする"),20,174,mint);
      }
    }
    rect(185,528,75,46,panel,10);label(212,558,"<",22,45,mint);
    label(272,558,std::to_string(page+1)+" / "+std::to_string(std::max(1,int((list.size()+5)/6))),20,88,mint);
    rect(345,528,55,46,panel,10);label(365,558,">",22,30,mint);
    if(summaryPopup==2){rect(415,528,275,46,0x29465e,10);label(430,558,tr("X Apagar todas","X All lights off","X すべて消灯"),21,255,mint);label(718,560,tr("A Cambiar   B Cerrar","A Toggle   B Close","A 切替   B 閉じる"),20,280,mint);}
    else if(summaryPopup==0){
      rect(415,528,360,46,0x29465e,10);
      label(430,558,tr("X Notificaciones","X Notifications","X 通知")+(notices.status==NoticeStatus::Ready?" · "+std::to_string(notices.rows.size()):""),21,335,mint);
      label(805,560,tr("B Cerrar","B Close","B 閉じる"),22,195,mint);
    } else label(418,560,tr("B Cerrar","B Close","B 閉じる"),22,585,mint);
  }
  if(noticeOpen)drawNotices();
  if(bulkConfirm){
    rect(255,215,690,240,mint,22);rect(258,218,684,234,navy,20);
    label(285,280,tr("¿Apagar todas las luces encendidas?","Turn off all currently lit lights?","点灯中の照明をすべて消しますか？"),30,630);
    label(285,324,tr("Solo las luces disponibles y encendidas.","Only available lights that are on.","利用可能で点灯中の照明のみ消灯します。"),21,630,muted);
    rect(285,356,316,66,0x205451,12);label(309,396,tr("A Confirmar","A Confirm","A 実行"),24,270,mint);
    rect(617,356,296,66,panel,12);label(641,396,tr("B Cancelar","B Cancel","B キャンセル"),24,250);
  }
  if(!banner.empty() && screen==Live && summaryPopup<0 && !noticeOpen){rect(360,80,480,38,0x29465e,9);label(373,105,banner,18,455,amber);}
  if(dash.dim && (screen==Live || screen==Detail || screen==Confirm)){
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);SDL_SetRenderDrawColor(r,0,0,12,65);SDL_RenderFillRect(r,nullptr);
  }
  SDL_RenderPresent(r);
  SDL_UpdateTexture(frame, nullptr, canvas->pixels, canvas->pitch);
  SDL_RenderClear(display);
  SDL_RenderCopy(display, frame, nullptr, nullptr);
  SDL_RenderPresent(display);
}
enum Key {
  Left,
  Right,
  Up,
  Down,
  Accept,
  Back,
  Refresh,
  Exit,
  PrevTab,
  NextTab,
  Pin,
  Search,
  PrevPage,
  NextPage,
  More
};
void key(Key k) {
  if (k == Exit) {
    exitReason = "plus";
    shuttingDown = true;
    running = false;
    return;
  }
  if(bulkConfirm){dirty=true;if(k==Back)bulkConfirm=false;else if(k==Accept){bulkConfirm=false;vector<string> ids;for(auto &e:dash.all)if(domain(e,"light") && e.state=="on" && available(e))ids.push_back(e.id);if(online && !ids.empty())start(false,{},ids);}return;}
  if(noticeOpen){
    dirty=true;
    if(k==Back){if(noticeDetail)noticeDetail=false;else noticeOpen=false;return;}
    if(noticeDetail){
      if(k==Left||k==Up||k==PrevPage)noticeLine=std::max(0,noticeLine-1);
      else if(k==Right||k==Down||k==NextPage)noticeLine++;
      return;
    }
    if(k==More||k==Refresh){events.inbox.requested=true;return;}
    if(k==Accept && noticePos<(int)notices.rows.size()){selectedNotice=notices.rows[noticePos];noticeLine=0;noticeDetail=true;return;}
    int delta=k==Up?-1:k==Down?1:(k==Left||k==PrevPage)?-5:(k==Right||k==NextPage)?5:0;
    noticePos=std::clamp(noticePos+delta,0,std::max(0,int(notices.rows.size())-1));return;
  }
  if(screen==Detail){
    dirty=true;
    if(k==Back){closeDetail();return;}
    if(detailEntity.domain()=="camera"){
      if(k==More){cameraAuto=!cameraAuto;cameraLast=SDL_GetTicks();return;}
      if(k==Accept&&!worker)refreshDetail();
    } else if(!worker){
      if(k==PrevPage||k==NextPage){int next=k==PrevPage?(historyHours==24?6:1):(historyHours==1?6:24);if(next!=historyHours){historyHours=next;historyValues.clear();historyTimes.clear();historyTimed=false;refreshDetail();}}
      else if(k==Accept||k==More)refreshDetail();
    }
    return;
  }
  if(summaryPopup>=0) {
    if(k==More && summaryPopup==0){openNotices();return;}
    if(k==Back){summaryPopup=-1;dirty=true;return;}
    if(worker) return;
    dirty=true; auto list=summaryEntries(dash.all,summaryPopup);
    if(k==More && summaryPopup==2 && online){bulkConfirm=true;return;}
    if(k==Back || (k==Accept && summaryPopup!=2)) summaryPopup=-1;
    else if(k==Accept && summaryPopup==2 && popupPos<(int)list.size() && quickToggle(list[popupPos])) directAction(list[popupPos]);
    else if(k==Left || k==Right || k==PrevPage || k==NextPage) popupPos=std::clamp((popupPos/6+((k==Right||k==NextPage)?1:-1))*6,0,std::max(0,int(list.size())-1));
    else if(k==Up || k==Down) popupPos=std::clamp(popupPos+(k==Down?1:-1),0,std::max(0,int(list.size())-1));
    return;
  }
  if (worker)
    return;
  dirty = true;
  if (k == Back && screen == Find) {
    screen = Live;
    if (dash.assign >= 0) {
      dash.assign = -1;
      showTab(Summary);
    }
    return;
  }
  if (k == Back && screen == Live && dash.tab == Rooms && !dash.room.empty()) { bool interior=dash.roomFromInterior; dash.room.clear(); dash.roomFromInterior=false; showTab(interior?Summary:Rooms); return; }
  if(k==Back && screen==Live && dash.tab>=Energy){showTab(Settings);return;}
  if (k == Back && screen == Live && dash.tab != Summary) {
    dash.assign = -1;
    dash.query.clear();
    showTab(Summary);
    return;
  }
  if (k == Back) {
    if (screen == Pair || screen == Review) {
      pairer.stop();
      job = Job{};
      screen = Setup;
    } else if (screen == Typing)
      screen = Setup;
    else if (screen == Confirm) {
      if(climatePanel()) screen=Live; else if(adjusting) adjusting=false; else screen = Live;
    }
    else if (screen == Home) {
      exitReason = "back";
      shuttingDown = true;
      running = false;
    } else {
      screen = Home;
      items.clear();
      dash = Dashboard{};
      job = Job{};
      secret.clear();
      field = 0;
      message.clear();
      pos = 0;
    }
    return;
  }
  if (screen == Pair)
    return;
  if (screen == Review) {
    if (k == Accept) {
      addr = job.api.url;
      secret = job.api.token;
      field = 2;
      screen = Setup;
      start();
    }
    return;
  }
  if (screen == Home) {
    if (k == Refresh || k == More || k == Left || k == Right)
      changeLang();
    if (k == Up || k == Down)
      menu = (menu + (k == Down ? 1 : (savedServer ? 2 : 1))) % (savedServer ? 3 : 2);
    if (k == Accept) {
      if (savedServer && menu == 0) {
        start(true);
      } else if (menu == (savedServer ? 2 : 1)) {
        screen = Demo;
        items = sample;
        if (language == En) {
          const char *names[] = {"Living Room", "Room Temp",  "Solar Power",
                                 "Fan",         "Smart Plug", "Battery"};
          for (int i = 0; i < 6; i++)
            items[i].name = names[i];
          items[2].state = "2.8";
        } else if (language == Ja) {
          const char *names[] = {"リビング照明", "室温",           "太陽光発電",
                                 "扇風機",       "スマートプラグ", "バッテリー"};
          for (int i = 0; i < 6; i++)
            items[i].name = names[i];
          items[2].state = "2.8";
        }
      } else {
        message.clear();
        screen = Setup;
      }
    }
  } else if (screen == Setup) {
    if (k == Up || k == Down)
      field = (field + (k == Down ? 1 : 4)) % 5;
    if (k == Accept) {
      if (field < 2) {
        screen = Typing;
        letter = 0;
        caps = false;
      } else if (field == 4) {
        try {
          message.clear();
          pairer.begin(lanAddress());
          screen = Pair;
        } catch (const std::exception &e) {
          pairer.stop();
          message = e.what();
        }
      } else if (field == 3)
        start(true);
      else
        try {
          job.api = Api::from(
              J{{"url", addr}, {"token", secret}, {"permitir_http", true}},
              ROOT "cacert.pem");
          if (addr.starts_with("http://"))
            screen = Review;
          else
            start();
        } catch (const std::exception &e) {
          message = e.what();
        }
    }
  } else if (screen == Typing || screen == Find) {
    auto &v = screen == Find ? dash.draft : field ? secret : addr;
    letter = (letter + 48 +
              (k == Left    ? -1
               : k == Right ? 1
               : k == Down  ? 12
               : k == Up    ? -12
                            : 0)) %
             48;
    if (k == Refresh || (k == Accept && letter == 45)) {
      if (!v.empty())
        v.pop_back();
    } else if (k == Accept) {
      if (letter == 44)
        caps = !caps;
      else if (letter >= 46 && screen == Find) {
        screen = Live;
        if (letter == 46) {
          dash.query = dash.draft;
          showTab(Everything);
        } else if (dash.assign >= 0) {
          dash.assign = -1;
          showTab(Summary);
        }
      } else if (letter >= 46) {
        if (letter == 46)
          field++;
        screen = Setup;
      } else if (v.size() < (screen == Find ? 48 : field ? 4096 : 255))
        v += keyname(letter);
    }
  } else if (climatePanel()) {
    auto opts=actions(selectedAction); if(opts.empty()) {screen=Live;return;}
    int first=climateSlider(opts)==0?1:0;
    if(first && actionPos==0 && (k==Left||k==Right)) setAdjustment(opts[0],adjustValue+(k==Left?-opts[0].step:opts[0].step));
    else if(k==Accept) applyClimate(opts[actionPos]);
    else if(k==Down && first && actionPos==0) actionPos=std::min(1,int(opts.size())-1);
    else if(k==Up && first && actionPos<5) actionPos=0;
    else {
      int delta=k==Left?-1:k==Right?1:k==Up?-4:k==Down?4:k==PrevPage?-(first?16:28):k==NextPage?(first?16:28):0;
      actionPos=std::clamp(actionPos+delta,0,int(opts.size())-1);
    }
  } else if (screen == Confirm) {
    auto opts=actions(selectedAction);
    if(opts.empty()) {screen=Live;return;}
    if(adjusting) {
      auto &a=opts[actionPos];
      if(k==Left || k==Right) setAdjustment(a,adjustValue+(k==Left?-a.step:a.step));
      if(k==Accept && online) {auto e=selectedAction; e.service=a.service; e.params=a.params; e.params[a.field]=adjustValue; adjusting=false; screen=Live; start(false,e);}
      return;
    }
    int delta=k==Left?-1:k==Right?1:k==Up?-2:k==Down?2:0;
    actionPos=std::clamp(actionPos+delta,0,int(opts.size())-1);
    if (k == Accept && online) {
      if(opts[actionPos].step>0) {adjusting=true; setAdjustment(opts[actionPos],opts[actionPos].params[opts[actionPos].field].get<double>());return;}
      auto e=selectedAction; e.service=opts[actionPos].service; e.params=opts[actionPos].params;
      screen = Live;
      start(false, e);
    }
  } else {
    if (screen == Live) {
      if (k == Refresh || (k == More && (dash.tab == Summary || dash.tab==Settings))) {
        start();
        return;
      }
      if (k == Search) {
        findStart();
        return;
      }
      if (k == NextTab || k == PrevTab) {
        dash.query.clear();
        showTab(dash.tab>Settings?(k==NextTab?Summary:Settings):Tab((dash.tab+(k==NextTab?1:3))%4));
        if (dash.tab == Summary)
          dash.assign = -1;
        return;
      }
      if(dash.tab==Settings) {
        settingsPos=std::clamp(settingsPos+(k==Left?-1:k==Right?1:k==Up?-3:k==Down?3:0),0,8);
        if(k==Accept){
          if(settingsPos==0)showTab(Scenes);
          else if(settingsPos==1)showTab(Cameras);
          else if(settingsPos==2)showTab(Energy);
          else if(settingsPos==3){dash.dim=!dash.dim;dash.save();}
          else if(settingsPos==4){dash.refreshSeconds=dash.refreshSeconds==10?20:dash.refreshSeconds==20?60:10;dash.save();}
          else if(settingsPos==5){std::fill(dash.slots.begin(),dash.slots.end(),"");dash.save();banner=tr("Indicadores automáticos activados","Automatic metrics enabled","自動インジケーターを有効にしました");bannerUntil=SDL_GetTicks()+4000;}
          else if(settingsPos==6)changeLang();
          else if(settingsPos==7)start();
          else if(settingsPos==8){screen=Setup;field=0;addr=job.api.url;secret.clear();message.clear();}
        }
        return;
      }
      if (dash.tab == Summary) {
        if(!dash.inside && dash.tile<6 && k==PrevPage){dash.slots[dash.tile].clear();dash.save();banner=tr("Indicador automático","Automatic metric","自動インジケーターに戻しました");bannerUntil=SDL_GetTicks()+3500;return;}
        if(!dash.inside && dash.tile<6 && k==NextPage){dash.assign=dash.tile;findStart();return;}
        if (k == Pin) {dash.inside=!dash.inside; if(dash.tile>=9)dash.tile=0;}
        if(dash.inside && roomCount()>0 && (k==PrevPage || k==NextPage)) {
          dash.interiorPage=std::clamp(dash.interiorPage+(k==NextPage?1:-1),0,std::max(0,(roomCount()+5)/6-1));
          dash.tile=9+dash.interiorPage*6;
        }
        if (k == Left || k == Right || k == Up || k == Down) {
          int count=summaryFocusCount();
          dash.tile=(std::min(dash.tile,count-1)+((k==Right||k==Down)?1:count-1))%count;
          if(dash.tile>=9)dash.interiorPage=(dash.tile-9)/6;
        }
        if (k == Accept) {
          if(dash.tile>=9) {openInteriorRoom(dash.tile-9);return;}
          if(dash.tile>=6) {openSummaryPopup(dash.tile-6);return;}
          Overview overview(dash);
          string id=overview.ids[dash.tile];
          if(holo.active && dash.slots[dash.tile].empty()) id=holo.metrics[dash.tile];
          for(auto &e:dash.all) if(e.id==id){if(domain(e,"camera")||energy(e)){openDetail(e);return;}if(!actions(e).empty()){openActions(e,true);return;}}
          dash.assign = dash.tile;
          findStart();
        }
        return;
      }
      if(k==More){if(!items.empty() && dash.assign<0 && quickToggle(items[pos]) && online)directAction(items[pos]);else start();return;}
      if(dash.tab==Favorites && (k==PrevPage || k==NextPage) && !items.empty()){auto id=items[pos].id;dash.moveFavorite(id,k==PrevPage?-1:1);showTab(Favorites,id);return;}
      if ((k == NextPage || k == PrevPage) && !items.empty()) {
        pos = std::clamp(pos / 6 + (k == NextPage ? 1 : -1), 0,
                         int(items.size() - 1) / 6) *
              6;
        return;
      }
      if (k == Pin && !items.empty() && !(dash.tab == Rooms && dash.room.empty())) {
        string id = items[pos].id;
        dash.toggle(id);
        showTab(dash.tab, id);
        return;
      }
      if (k == Accept && dash.assign >= 0 && !items.empty()) {
        dash.slots[dash.assign] = items[pos].id;
        dash.assign = -1;
        dash.save();
        dash.query.clear();
        showTab(Summary);
        return;
      }
    }
    if (items.empty())
      return;
    int delta = k == Left    ? -1
                : k == Right ? 1
                : k == Up    ? -3
                : k == Down  ? 3
                             : 0;
    pos = std::clamp(pos + delta, 0, int(items.size()) - 1);
    auto &e = items[pos];
    if(k == Accept && screen == Live && dash.tab == Rooms && dash.room.empty()) { dash.room=e.id.substr(5); showTab(Rooms); return; }
    if(k==Accept && screen==Live && (domain(e,"camera") || energy(e))){openDetail(e);return;}
    if (k == Accept && !actions(e).empty()) {
      if (screen == Demo)
        e.state = e.state == "on" ? "off" : "on";
      else openActions(e);
    }
  }
}
void tap(int x, int y) {
  if(noticeOpen){
    if(x<160||x>1040||y<85||y>=590){key(Back);return;}
    if(y>=528&&y<575){
      if(x>=185&&x<260)key(PrevPage);
      else if(x>=345&&x<400)key(NextPage);
      else if(!noticeDetail&&x>=415&&x<645)key(More);
      else if(x>=670)key(Back);
    } else if(!noticeDetail&&x>=185&&x<1015&&y>=183&&y<508){
      int pos=noticePos/5*5+(y-183)/65;
      if(pos<(int)notices.rows.size()){noticePos=pos;key(Accept);}
    }
    return;
  }
  if(screen==Detail){
    if(x<145||x>1055||y<76||y>=602){key(Back);return;}
    if(detailEntity.domain()=="camera"&&y>=550&&y<590){if(x<390)key(Accept);else if(x<755)key(More);else key(Back);}
    else if(detailEntity.domain()!="camera"){
      if(!worker&&y>=120&&y<162&&x>=725&&x<1025){
        int hours=(x-725)/100==0?1:(x-725)/100==1?6:24;
        if(hours!=historyHours){historyHours=hours;historyValues.clear();historyTimes.clear();historyTimed=false;refreshDetail();}
      } else if(y>=550&&y<590){if(x<450)key(Accept);else if(x>=765)key(Back);}
    }return;
  }
  if(summaryPopup==0 && y>=528&&y<575&&x>=415&&x<775){key(More);return;}
  if (worker) return;
  if(bulkConfirm){if(y>=356 && y<=422)key(x<608?Accept:Back);return;}
  if(summaryPopup>=0) {
    if(y>=520 && y<590) {if(x>=185 && x<260)key(Left);else if(x>=345 && x<400)key(Right);else if(x>=415 && x<690 && summaryPopup==2)key(More);else if(x>=415 && x<775 && summaryPopup==0)key(More);else if(x>=418)key(Back);}
    else if(x<160||x>1040||y<85||y>=590) key(Back);
    else if(summaryPopup==2 && y>=155 && y<521 && x>=185 && x<1015) {
      int i=popupPos/6*6+(y-155)/61;
      if(i<(int)summaryEntries(dash.all,2).size()) {popupPos=i;key(Accept);}
    }
    return;
  }
  if (screen == Live) {
    if (y >= 14 && y < 72 && x >= 275 && x < 1169) {
      Tab t = Tab((x - 275) / 223);
      dash.query.clear();
      if (t == Summary)
        dash.assign = -1;
      showTab(t);
      dirty = true;
      return;
    }
    if (y > 621) {
      if (x < 200)
        key(NextTab);
      else if (x < 390)
        key(More);
      else if (x < 575)
        key(Search);
      else if (x < 780)
        key(Pin);
      else if (x < 995)
        key(Accept);
      else
        key(Back);
      return;
    }
    if(dash.tab==Settings){if(x>=30 && x<1190 && y>=169 && y<586){int i=(y-169)/139*3+(x-30)/387;if(i<9){settingsPos=i;key(Accept);}}return;}
    if (dash.tab == Summary) {
      if (x >= 875 && x < 1171 && y >= 88 && y < 586) {
        dash.tile = (y - 88) / 83;
        key(Accept);
      } else if(x>=50 && x<=276 && y>=293 && y<461 && (y-293)%60<48) {
        dash.tile=6+(y-293)/60;key(Accept);
      } else if(dash.inside && x>=296 && x<854 && y>=406 && y<510) {
        int i=dash.interiorPage*6+(y-406)/52*3+(x-296)/186;
        if(i<roomCount()) {dash.tile=9+i;key(Accept);}
      } else if(dash.inside && x>=296 && x<854 && y>=515 && y<555) {
        if(x<400 || x>750) {dash.interiorPage=std::clamp(dash.interiorPage+(x<400?-1:1),0,std::max(0,(roomCount()+5)/6-1));if(roomCount())dash.tile=9+dash.interiorPage*6;dirty=true;}
      } else if((x>=50 && x<=276 && y>=505 && y<555) || (!dash.inside && x>=282 && x<862 && y>=98 && y<537))
        key(Pin);
      return;
    }
    if (dash.tab == Everything && x >= 432 && x < 830 && y >= 85 && y <= 157) {
      key(Search);
      return;
    }
  }
  if (climatePanel()) {
    auto opts=actions(selectedAction); int first=climateSlider(opts)==0?1:0;
    if(first && y>=224 && y<=268 && x>=350 && x<=835) {auto &a=opts[0];actionPos=0;setAdjustment(a,a.lo+(a.hi-a.lo)*std::clamp((x-371)/454.,0.,1.));dirty=true;return;}
    if(first && x>=850 && x<1005 && y>=222 && y<283) {actionPos=0;key(Accept);return;}
    int top=first?322:190, count=(first?4:7)*4, page=std::max(0,actionPos-first)/count;
    if(y>=top && y<top+30 && x>=700 && x<1030) {key(x<850?PrevPage:NextPage);return;}
    if(y>=top+31 && y<top+31+count/4*49 && x>=172 && x<1032 && (y-top-31)%49<42 && (x-172)%215<207) {
      int i=first+page*count+(y-top-31)/49*4+(x-172)/215;
      if(i<(int)opts.size()){actionPos=i;key(Accept);}return;
    }
    if(y>=558 || x<145 || x>1055 || y<82) key(Back);
    return;
  }
  if (screen == Confirm) {
    if(adjusting) {
      auto opts=actions(selectedAction); auto &a=opts[actionPos];
      if(y>=350 && y<=430) {setAdjustment(a,a.lo+(a.hi-a.lo)*std::clamp((x-280)/640.,0.,1.));dirty=true;}
      else if(y>=530 && y<595) key(x<600?Accept:Back);
      return;
    }
    if(y>=205 && y<513 && x>=250 && x<960) {
      int n=actionPos/8*8+(y-205)/77*2+(x-250)/355;
      if(n<(int)actions(selectedAction).size()){actionPos=n;key(Accept);}
    } else if(y>=530 && y<595) key(Back);
    return;
  }
  if ((screen == Pair || screen == Review) && y > 586) {
    if (x > 900)
      key(Back);
    else if (screen == Review && x < 500)
      key(Accept);
    return;
  }
  if (screen == Home && y > 590 && x > 45 && x < 436) {
    key(Refresh);
    return;
  }
  if (y > 595 && x > 1040) {
    key(Back);
    return;
  }
  if (screen == Home && x >= 50 && x < 474) {
    int top = savedServer ? 330 : 376, step = savedServer ? 77 : 107;
    if (y >= top && (y-top)/step < (savedServer ? 3 : 2) && (y-top)%step < (savedServer ? 65 : 89)) {
      menu = (y-top)/step;
      key(Accept);
    }
  } else if (screen == Setup && x > 50 && x < 557 && y >= 230 && y < 574) {
    field = (y - 230) / 71;
    key(Accept);
  } else if ((screen == Typing || screen == Find) && x >= 60 && x < 1140 &&
             y >= 212 && y < 556) {
    letter = (y - 212) / 86 * 12 + (x - 60) / 90;
    key(Accept);
  } else if (screen == Live || screen == Demo) {
    if (y >= 90 && y < 155 && x >= 910 && items.size() > 6) {
      int page = pos / 6 + (x < 1010 ? -1 : 1);
      if (page >= 0 && page * 6 < (int)items.size()) {
        pos = page * 6;
        dirty = true;
      }
      return;
    }
    if (y > 598 && x < 230) {
      key(Refresh);
      return;
    }
    if (x < 29 || y < 173 || y >= 583 || x >= 1190 || (x - 29) % 387 >= 370 ||
        (y - 173) % 205 >= 189)
      return;
    int i = pos / 6 * 6 + (x - 29) / 387 + 3 * ((y - 173) / 205);
    if (i < (int)items.size()) {
      pos = i;
      if(screen==Live && dash.assign<0 && !(dash.tab==Rooms && dash.room.empty()) && (x-29)%387>=225 && (y-173)%205>=140 && !actions(items[pos]).empty()) {openActions(items[pos]);dirty=true;return;}
      if(screen==Live && dash.assign<0 && (x-29)%387<225 && (y-173)%205>=140 && quickToggle(items[pos]))key(More);else key(Accept);
    }
  }
}
int main(int argc, char **argv) {
#ifdef __SWITCH__
  if (R_FAILED(romfsInit()))
    return 1;
  bool sockets = R_SUCCEEDED(socketInitializeDefault());
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  PadState pad;
  padInitializeDefault(&pad);
  hidInitializeTouchScreen();
  bool touched = false;
#endif
  eventsEnabled=argc==1;
  if (curl_global_init(CURL_GLOBAL_DEFAULT) || SDL_Init(SDL_INIT_VIDEO))
    return 2;
  auto win = SDL_CreateWindow("HomeNX2", SDL_WINDOWPOS_CENTERED,
                              SDL_WINDOWPOS_CENTERED,
#ifdef __SWITCH__
                              1280, 720,
#else
                              1280, 720,
#endif
                              0);
  if (!win)
    return 3;
  string lang;
  std::ifstream(pref) >> lang;
  language = lang == "en" ? En : lang == "ja" ? Ja : Es;
  savedServer = hasSavedServer();
#ifndef __SWITCH__
  signal(SIGPIPE, SIG_IGN);
#endif
  // Draw at 1:1, then scale a single completed texture to avoid gaps between
  // scanlines.
  display = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
  canvas = SDL_CreateRGBSurfaceWithFormat(0, 1200, 675, 32,
                                          SDL_PIXELFORMAT_ARGB8888);
  if (!display || !canvas)
    return 4;
  frame = SDL_CreateTexture(display, SDL_PIXELFORMAT_ARGB8888,
                            SDL_TEXTUREACCESS_STREAMING, 1200, 675);
  if (!frame)
    return 4;
  r = SDL_CreateSoftwareRenderer(canvas);
  if (!r)
    return 4;
  SDL_RenderSetLogicalSize(display, 1200, 675);
  int w, h, n;
  auto px = stbi_load(ROOT "design.png", &w, &h, &n, 4);
  if (!px)
    return 5;
  art = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC,
                          w, h);
  if (!art || SDL_UpdateTexture(art, nullptr, px, w * 4))
    return 6;
  stbi_image_free(px);
  int hw, hh, hn;
  if (auto hp = stbi_load(ROOT "house.png", &hw, &hh, &hn, 4)) {
    houseArt = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888,
                                 SDL_TEXTUREACCESS_STATIC, hw, hh);
    if (houseArt && SDL_UpdateTexture(houseArt, nullptr, hp, hw * 4)) {
      SDL_DestroyTexture(houseArt);
      houseArt = nullptr;
    }
    stbi_image_free(hp);
  }
  if(auto hp=stbi_load(ROOT "interior.png",&hw,&hh,&hn,4)) {
    interiorArt=SDL_CreateTexture(r,SDL_PIXELFORMAT_ABGR8888,SDL_TEXTUREACCESS_STATIC,hw,hh);
    if(interiorArt && SDL_UpdateTexture(interiorArt,nullptr,hp,hw*4)) {SDL_DestroyTexture(interiorArt);interiorArt=nullptr;}
    stbi_image_free(hp);
  }
  std::ifstream in(ROOT "Outfit.ttf", std::ios::binary);
  vector<unsigned char> data((std::istreambuf_iterator<char>(in)), {});
  if (data.empty() || !stbtt_InitFont(&font, data.data(), 0))
    return 7;
  vector<unsigned char> jpData;
  if (std::ifstream jpIn(ROOT "ipagp.ttf", std::ios::binary); jpIn) {
    jpData.assign((std::istreambuf_iterator<char>(jpIn)), {});
    hasJpFont = !jpData.empty() && stbtt_InitFont(&jpFont, jpData.data(), 0);
  }
#ifndef __SWITCH__
  if (argc == 2 && string(argv[1]) == "--language-test") {
    key(Refresh);
    draw();
    SDL_SaveBMP(canvas, "language.bmp");
    running = false;
  }
  if (argc == 2 && string(argv[1]) == "--check-english") {
    if (language != En)
      return 33;
    key(Accept);
    draw();
    SDL_SaveBMP(canvas, "english.bmp");
    running = false;
  }
  if (argc == 2 && string(argv[1]) == "--check-japanese") {
    if (language != Ja || !hasJpFont)
      return 35;
    draw();
    SDL_SaveBMP(canvas, "japanese-home.bmp");
    key(Accept);
    draw();
    SDL_SaveBMP(canvas, "japanese-setup.bmp");
    running = false;
  }
  if (argc == 2 && string(argv[1]) == "--pair-test") {
    pairer.begin(htonl(INADDR_LOOPBACK));
    screen = Pair;
    if (screen != Pair)
      return 21;
    draw();
    SDL_SaveBMP(canvas, "test-qr.bmp");
    while (screen == Pair) {
      poll();
      SDL_Delay(8);
    }
    if (screen != Review || job.api.token != "fixture")
      return 22;
    key(Back);
    if (screen != Setup || !job.api.token.empty())
      return 23;
    running = false;
  }
  if (argc == 2 && string(argv[1]) == "--holo") {
    holo.load("HomeNX2-CasaHolo.json");
    if (holo.metrics.size() != 6)
      return 81;
    screen = Live;
    dash.open("demo", "");
    holo.match(dash.all);
    if (holo.active)
      return 82;
    auto put = [](string id, string state, string unit = "", string temp = "") {
      if (!id.empty())
        dash.all.push_back({id, "Demo", state, unit, "", temp});
    };
    for (int i = 0; i < 10; i++)
      put(holo.panels[i], std::to_string(98 + 4 * i), "W");
    string values[] = {"1.16", "36", "0.70", "-0.46", "53", "sunny"};
    for (int i = 0; i < 6; i++)
      put(holo.metrics[i], values[i], i == 1 || i == 4 ? "%" : "kW",
          i == 5 ? "8.7°" : "");
    for (auto &id : holo.people)
      put(id, "home");
    int n = 0, d = 0;
    for (auto &z : holo.rooms) {
      if (!z.ac.empty()) {
        ++n;
        put(z.ac, n == 1 ? "cool" : "off", "",
            std::to_string(18 + n % 3) + "°");
      }
      put(z.light, "on");
      for (auto &id : z.sensors)
        put(id, ++d == 2 ? "on" : "off");
    }
    holo.match(dash.all);
    if (!holo.active)
      return 83;
    showTab(Summary);
    draw();
    SDL_SaveBMP(canvas, "outside.bmp");
    key(Pin);
    draw();
    SDL_SaveBMP(canvas, "inside.bmp");
    running = false;
  }
  if (argc == 2 && (string(argv[1]) == "--ui-048" || string(argv[1]) == "--ui-050-en" || string(argv[1]) == "--ui-050-ja")) {
    language = string(argv[1]) == "--ui-050-en" ? En : string(argv[1]) == "--ui-050-ja" ? Ja : Es;
    if (language == Ja) {
      screen = Home; draw(); SDL_SaveBMP(canvas, "050-home.bmp");
      screen = Setup; draw(); SDL_SaveBMP(canvas, "050-setup.bmp");
      screen = Home; menu = savedServer ? 2 : 1; key(Accept); draw(); SDL_SaveBMP(canvas, "050-demo.bmp");
    }
    screen=Live; dash.open("ui050","");dash.areasOk=true; last=SDL_GetTicks();
    dash.all={
      {"light.salon","Lámpara del salón","on",""},
      {"light.dorm","Luz del dormitorio","off",""},
      {"light.kitchen","Luz de la cocina","on",""},
      {"climate.ac","Aire acondicionado del salón","cool","°C","","23°"},
      {"switch.office","Enchufe escritorio","off",""},
      {"cover.terrace","Persiana de la terraza","closed",""},
      {"fan.study","Ventilador","off",""},
      {"person.alex","Alex","home",""},
      {"person.sam","Sam","not_home",""},
      {"binary_sensor.door","Puerta de entrada","on","","door"},
      {"sensor.solar","Potencia solar","2.8","kW"},
      {"sensor.energy","Consumo","0.7","kW"},
      {"weather.outside","Exterior","cloudy","","","15°"}
    };
    const char *areasEs[]={"Salón","Dormitorio","Cocina","Salón","Despacho","Terraza","Estudio"};
    const char *areasEn[]={"Living room","Bedroom","Kitchen","Living room","Office","Terrace","Study"};
    const char *areasJa[]={"リビング","寝室","キッチン","リビング","書斎","テラス","仕事部屋"};
    const char *namesEn[]={"Living room lamp","Bedroom light","Kitchen light","Living room AC","Desk plug","Terrace blind","Study fan","Alex","Sam","Front door","Solar power","Consumption","Outdoor"};
    const char *namesJa[]={"リビング照明","寝室ライト","キッチン照明","リビングエアコン","デスクプラグ","テラスシャッター","書斎の扇風機","太郎","花子","玄関ドア","太陽光発電","消費電力","屋外"};
    for(int i=0;i<7;i++)dash.all[i].area=language==En?areasEn[i]:language==Ja?areasJa[i]:areasEs[i];
    if(language==En)for(size_t i=0;i<dash.all.size();i++)dash.all[i].name=namesEn[i];
    else if(language==Ja)for(size_t i=0;i<dash.all.size();i++)dash.all[i].name=namesJa[i];
    auto &ac=dash.all[3];
    ac.attrs={{"supported_features",1|8|16|32},{"temperature",23},{"min_temp",16},{"max_temp",30},{"target_temp_step",0.5},
      {"hvac_modes",{"off","cool","heat","auto","dry","fan_only"}},{"fan_modes",{"auto","low","high"}},
      {"preset_modes",{"eco","comfort"}},{"swing_modes",{"on","off"}}};
    dash.slots={"sensor.solar","sensor.energy","climate.ac","light.salon","weather.outside","light.kitchen"};
    showTab(Summary); draw(); SDL_SaveBMP(canvas,"048-exterior.bmp");
    tap(140,365); if(summaryPopup!=1 || summaryEntries(dash.all,1).size()!=2) return 101;
    draw(); SDL_SaveBMP(canvas,"048-presence.bmp"); key(Back);
    tap(140,430); if(summaryPopup!=2 || summaryEntries(dash.all,2).size()!=3) return 102;
    draw(); SDL_SaveBMP(canvas,"048-lights.bmp"); key(Back);
    tap(140,310); if(summaryPopup!=0) return 103;
    draw(); SDL_SaveBMP(canvas,"048-alerts.bmp");
    notices={NoticeStatus::Ready,{{"backup",tr("Copia completada","Backup complete","バックアップ完了"),tr("La copia de seguridad de Home Assistant se ha completado correctamente.","The Home Assistant backup was completed successfully.","Home Assistant のバックアップが正常に完了しました。"),"2026-12-23T12:00:00Z"},{"battery",tr("Batería baja","Low battery","バッテリー残量低下"),tr("Revisa la batería del sensor de entrada.","Check the battery in the front door sensor.","玄関ドアセンサーのバッテリー残量を確認してください。"),"2026-12-23T11:00:00Z"}}};
    key(More);if(!noticeOpen||noticeDetail)return 151;
    draw();SDL_SaveBMP(canvas,"051-notifications.bmp");
    key(Accept);if(!noticeDetail||selectedNotice.id!="backup")return 152;
    draw();SDL_SaveBMP(canvas,"051-notification-detail.bmp");
    key(Back);key(Back);if(noticeOpen||summaryPopup!=0)return 153;
    key(Back);
    tap(140,530); if(!dash.inside) return 104;
    draw(); SDL_SaveBMP(canvas,"048-interior.bmp");
    tap(380,430); if(dash.tab!=Rooms || dash.room.empty() || items.empty()) return 105;
    draw(); SDL_SaveBMP(canvas,"048-room.bmp"); key(Back);
    if(dash.tab!=Summary || !dash.inside) return 106;
    tap(960,270); if(!climatePanel() || adjusting || actionPos!=0) return 107;
    key(Right); if(adjustValue!=23.5) return 108;
    key(Down); if(actionPos==0 || !climatePanel()) return 109;
    key(Up); if(actionPos!=0) return 110;
    tap(600,244); if(adjustValue==23.5) return 111;
    draw(); SDL_SaveBMP(canvas,"048-climate.bmp");
    key(Back); if(screen!=Live) return 112;
    key(NextTab); if(dash.tab!=Rooms)return 130;
    key(NextTab); if(dash.tab!=Favorites)return 131;
    dash.fav={"light.salon","light.kitchen"};showTab(Favorites);key(NextPage);
    if(dash.fav[1]!="light.salon" || pos!=1)return 132;
    draw();SDL_SaveBMP(canvas,"050-favorites.bmp");
    key(NextTab);if(dash.tab!=Settings)return 133;
    draw();SDL_SaveBMP(canvas,"050-settings.bmp");
    settingsPos=3;key(Accept);if(!dash.dim)return 134;key(Accept);
    settingsPos=2;key(Accept);if(dash.tab!=Energy || items.size()!=2)return 135;
    draw();SDL_SaveBMP(canvas,"050-energy.bmp");
    key(Back);if(dash.tab!=Settings)return 136;
    key(NextTab);if(dash.tab!=Summary)return 137;
    openSummaryPopup(2);key(More);if(!bulkConfirm)return 138;
    draw();SDL_SaveBMP(canvas,"050-all-off.bmp");
    key(Back);if(bulkConfirm || summaryPopup!=2)return 139;
    key(Back);if(summaryPopup!=-1)return 140;
    running=false;
  }
  if (argc == 2 && string(argv[1]) == "--auto") {
    screen = Live;
    dash.open("auto-test", "");
    dash.all = {{"light.dining", "Comedor", "on", ""},
                {"weather.local", "Exterior", "cloudy", "", "", "15°"},
                {"climate.upstairs", "Dormitorio", "heat", "", "", "21°"},
                {"cover.blind", "Persiana del salón", "closed", ""},
                {"sensor.hum", "Humedad", "48", "%", "humidity"},
                {"sensor.kitchen", "Cocina", "19", "°C", "temperature"},
                {"person.a", "A", "home", ""},
                {"binary_sensor.b", "B", "off", "", "window"}};
    holo.load("HomeNX2-CasaHolo.json");
    holo.match(dash.all);
    if (holo.active)
      return 90;
    showTab(Summary);
    draw();
    SDL_SaveBMP(canvas, "auto.bmp");
    key(Pin);
    draw();
    SDL_SaveBMP(canvas, "auto-inside.bmp");
    if (Overview(dash).ids[0] != "weather.local")
      return 91;
    dash.toggle("cover.blind");
    if (Overview(dash).ids[0] != "cover.blind")
      return 92;
    dash.slots[0] = "person.a";
    dash.save();
    dash.open("second-test", "");
    dash.all = {{"light.b", "B", "off", ""}};
    if (Overview(dash).ids[0] != "light.b" || !dash.fav.empty())
      return 93;
    dash.open("auto-test", "");
    if (dash.slots[0] != "person.a")
      return 94;
    showTab(Settings);settingsPos=5;key(Accept);
    if (!dash.slots[0].empty())
      return 95;
    running = false;
  }
  if (argc == 2 && string(argv[1]) == "--dashboard") {
    screen = Live;
    dash.open("demo", "");
    for (int i = 0; i < 806; i++)
      dash.all.push_back(
          {"binary_sensor.example" + std::to_string(i), "Door", "off", ""});
    dash.all.insert(dash.all.end(), sample.begin(), sample.end());
    dash.all.push_back({"person.demo", "Demo", "home", ""});
    dash.all.push_back({"climate.demo", "Salón", "cool", "", "", "22"});
    dash.all.push_back({"sensor.casa", "Casa", "2,1", "kW"});
    dash.all.push_back({"sensor.red", "Red", "0,7", "kW"});
    dash.all.push_back({"sensor.ev", "EV", "53", "%"});
    dash.all.push_back({"binary_sensor.door", "Puerta", "off", "", "door"});
    dash.slots = {"sensor.solar", "sensor.bateria", "sensor.casa",
                  "sensor.red",   "sensor.ev",      "sensor.temp"};
    showTab(Summary);
    draw();
    SDL_SaveBMP(canvas, "summary.bmp");
    key(Pin);
    draw();
    SDL_SaveBMP(canvas, "inside.bmp");
    showTab(Everything);
    if(items.size()!=4) return 41;
    dash.query="salon";showTab(Everything);
    if(items.size()!=2) return 42;
    dash.toggle(items[0].id);showTab(Favorites);
    if(items.size()!=1) return 43;
    showTab(Controls);if(items.size()!=4) return 46;
    showTab(Climate);if(items.size()!=1) return 47;
    showTab(Rooms);if(items.size()!=1) return 48;
    dash.query.clear();showTab(Summary);dash.inside=false;
    dash.assign=0;findStart();dash.draft="solar";letter=46;key(Accept);key(Accept);
    if(dash.tab!=Summary || dash.reading(0)!="2,8 kW") return 44;
    dash.open("demo","");
    if(dash.fav.size()!=1 || dash.slots[0]!="sensor.solar") return 45;
    running = false;
  }
  if(argc==3 && string(argv[1])=="--ui-service-048") {
    addr=argv[2];secret="fixture";screen=Setup;field=2;key(Accept);
    auto drain=[](){while(worker){poll();SDL_Delay(10);}};
    drain(); if(screen!=Live || !message.empty() || !dash.areasOk) return 115;
    tap(140,430); if(summaryPopup!=2) return 116;
    key(Accept);drain();
    if(summaryPopup!=2 || summaryEntries(dash.all,2)[0].state!="on" || !message.empty()) return 117;
    key(Back);showTab(Climate);if(items.size()!=1) return 118;
    key(Accept);if(!climatePanel())return 119;
    key(Right);key(Accept);drain();
    if(!climatePanel() || !message.empty() || adjustValue!=22.5) return 120;
    key(Down);key(Right);key(Accept);drain();
    if(!climatePanel() || !message.empty() || selectedAction.state!="heat") return 121;
    key(Back);if(screen!=Live) return 122;
    showTab(Summary);openSummaryPopup(2);key(More);if(!bulkConfirm)return 141;
    key(Accept);drain();if(summaryEntries(dash.all,2)[0].state!="off")return 142;
    key(Back);showTab(Energy);if(items.size()!=1)return 143;
    key(Accept);drain();if(screen!=Detail||historyValues.size()!=3)return 144;
    if(!historyTimed||historyHours!=24)return 154;
    draw();SDL_SaveBMP(canvas,"051-history.bmp");
    key(PrevPage);drain();if(historyHours!=6||historyValues.size()!=3||!historyTimed)return 155;
    tap(770,140);drain();if(historyHours!=1||historyValues.size()!=3||!historyTimed)return 160;
    tap(900,570);if(screen!=Live)return 161;
    showTab(Cameras);if(items.size()!=1)return 145;
    key(Accept);drain();if(screen!=Detail||!cameraTexture)return 146;
    key(More);if(!cameraAuto)return 156;
    draw();SDL_SaveBMP(canvas,"051-camera.bmp");
    auto previous=cameraTexture;
    cameraLast=SDL_GetTicks()-3100;poll();if(!worker)return 157;drain();
    if(screen!=Detail||cameraTexture!=previous||message.empty())return 162;
    cameraLast=SDL_GetTicks()-10100;poll();if(!worker)return 163;
    key(Back);if(screen!=Live||cameraAuto||cameraTexture)return 158;drain();if(screen!=Live||cameraTexture)return 159;
    showTab(Scenes);if(items.size()!=1)return 147;
    key(Accept);if(screen!=Confirm)return 148;key(Accept);drain();if(!message.empty())return 149;
    running=false;
  }
  if (argc == 3 && string(argv[1]) == "--fixture") {
    addr = argv[2];
    secret = "fixture";
    screen = Setup;
    field = 2;
    key(Accept);
    auto drain = []() {
      while (worker) {
        poll();
        SDL_Delay(10);
      }
    };
    drain();
    showTab(Everything);
    if (screen != Live || items.size() != 1)
      return 14;
    key(Accept);
    if (screen != Confirm)
      return 15;
    key(Back);
    if (screen != Live || worker)
      return 16;
    key(More);
    drain();
    if (!message.empty() || items[0].state != "on")
      return 17;
    running = false;
  }
  if (argc > 1 && string(argv[1]) == "--test") {
    key(Down);
    key(Accept);
    draw();
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 1200, 675, 32,
                                                    SDL_PIXELFORMAT_ARGB8888);
    if (SDL_RenderReadPixels(r, nullptr, s->format->format, s->pixels,
                             s->pitch) ||
        SDL_SaveBMP(s, "demo.bmp"))
      return 8;
    SDL_FreeSurface(s);
    tap(90, 210);
    if (items[0].state != "off")
      return 9;
    key(Down);
    key(Accept);
    if (items[3].state != "on")
      return 10;
    key(Back);
    key(Up);
    key(Accept);
    if (screen != Setup)
      return 11;
    field = 4;
    draw();
    SDL_SaveBMP(canvas, "setup.bmp");
    SDL_Surface *out = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32,
                                                      SDL_PIXELFORMAT_ARGB8888);
    if (!out ||
        SDL_RenderReadPixels(display, nullptr, out->format->format, out->pixels,
                             out->pitch) ||
        SDL_SaveBMP(out, "output.bmp"))
      return 29;
    SDL_FreeSurface(out);
    field = 0;
    key(Accept);
    draw();
    tap(65, 220);
    if (addr != "https://1")
      return 12;
    key(Refresh);
    key(Back);
    if (addr != "https://" || screen != Setup)
      return 13;
    key(Back);
    Lang was = language;
    key(Refresh);
    draw();
    if (language == was)
      return 18;
    key(Refresh);
    if (language != Ja)
      return 19;
    key(Refresh);
    if (language != was)
      return 20;
    running = false;
  }
#endif
#ifndef __SWITCH__
  if (argc > 1 && string(argv[1]) == "--exit-test") {
    if (argc > 2 && string(argv[2]) == "pair") {
      pairer.begin(htonl(INADDR_LOOPBACK));
      screen = Pair;
    }
    if (argc > 2 && string(argv[2]) == "demo") {
      key(Down);
      key(Accept);
    }
    if (argc > 2 && string(argv[2]) == "back")
      key(Back);
    else
      key(Exit);
  }
  if (argc == 3 && string(argv[1]) == "--exit-transfer") {
    addr = argv[2];
    secret = "fixture";
    screen = Setup;
    field = 2;
    key(Accept);
    if (!worker)
      return 34;
    SDL_Delay(250);
    key(Exit);
  }
#endif
  while (running) {
#ifdef __SWITCH__
    if (!appletMainLoop()) {
      exitReason = "applet";
      break;
    }
    padUpdate(&pad);
    auto b = padGetButtonsDown(&pad);
    if (b & HidNpadButton_Plus) {
      exitReason="plus";shuttingDown=true;running=false;
      break;
    } else if (b & HidNpadButton_L)
      key(PrevTab);
    else if (b & HidNpadButton_R)
      key(NextTab);
    else if (b & HidNpadButton_ZL)
      key(PrevPage);
    else if (b & HidNpadButton_ZR)
      key(NextPage);
    else if (b & HidNpadButton_Minus)
      key(Search);
    else if (b & HidNpadButton_Y)
      key(Pin);
    else if (b & HidNpadButton_A)
      key(Accept);
    else if (b & HidNpadButton_B)
      key(Back);
    else if (b & HidNpadButton_X)
      key(More);
    else if (b & HidNpadButton_AnyLeft)
      key(Left);
    else if (b & HidNpadButton_AnyRight)
      key(Right);
    else if (b & HidNpadButton_AnyUp)
      key(Up);
    else if (b & HidNpadButton_AnyDown)
      key(Down);
    HidTouchScreenState ts = {};
    hidGetTouchScreenStates(&ts, 1);
    if (ts.count && (!touched || (screen==Confirm && ((adjusting && ts.touches[0].y*675/720>=350 && ts.touches[0].y*675/720<=430) || (climatePanel() && ts.touches[0].y*675/720>=224 && ts.touches[0].y*675/720<=268 && ts.touches[0].x*1200/1280>=350 && ts.touches[0].x*1200/1280<=835)))))
      tap(ts.touches[0].x * 1200 / 1280, ts.touches[0].y * 675 / 720);
    touched = ts.count > 0;
#endif
    SDL_Event ev;
    while (running && SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) {
        exitReason = "sdl";
        running = false;
        break;
      }
      if (ev.type == SDL_WINDOWEVENT)
        dirty = true;
#ifndef __SWITCH__
      if (ev.type == SDL_MOUSEBUTTONDOWN)
        tap(ev.button.x, ev.button.y);
      if(ev.type==SDL_MOUSEMOTION && (ev.motion.state&SDL_BUTTON_LMASK) && climatePanel() &&
         ev.motion.y>=224 && ev.motion.y<=268 && ev.motion.x>=350 && ev.motion.x<=835)
        tap(ev.motion.x,ev.motion.y);
#endif
      if (ev.type == SDL_KEYDOWN && !ev.key.repeat)
        switch (ev.key.keysym.sym) {
        case SDLK_y:
          key(Pin);
          break;
        case SDLK_q:
          key(PrevTab);
          break;
        case SDLK_e:
          key(NextTab);
          break;
        case SDLK_MINUS:
          key(Search);
          break;
        case SDLK_PAGEUP:
          key(PrevPage);
          break;
        case SDLK_PAGEDOWN:
          key(NextPage);
          break;
        case SDLK_LEFT:
          key(Left);
          break;
        case SDLK_RIGHT:
          key(Right);
          break;
        case SDLK_UP:
          key(Up);
          break;
        case SDLK_DOWN:
          key(Down);
          break;
        case SDLK_RETURN:
          key(Accept);
          break;
        case SDLK_ESCAPE:
          key(Back);
          break;
        case SDLK_x:
          key(More);
          break;
        }
    }
    if (!running)
      break;
    poll();
    if (dirty) {
      draw();
      dirty = false;
    }
    SDL_Delay(16);
  }
  shuttingDown = true;
  exitLog("HomeNX2 0.5.1", true);
  exitLog(exitReason);
  pairer.stop();
  exitLog("pairing closed");
  if (worker) {
    exitLog("waiting for worker");
    SDL_WaitThread(worker, nullptr);
    worker = nullptr;
  }
  exitLog("worker stopped");
  events.close();
  if(cameraTexture)SDL_DestroyTexture(cameraTexture);
  if (houseArt) SDL_DestroyTexture(houseArt);
  if (interiorArt) SDL_DestroyTexture(interiorArt);
  SDL_DestroyTexture(art);
  SDL_DestroyRenderer(r);
  SDL_FreeSurface(canvas);
  SDL_DestroyTexture(frame);
  SDL_DestroyRenderer(display);
  exitLog("renderers closed");
  SDL_DestroyWindow(win);
  SDL_Quit();
  exitLog("SDL closed");
  curl_global_cleanup();
  exitLog("curl closed");
#ifdef __SWITCH__
  if (sockets)
    socketExit();
  exitLog("sockets closed");
  romfsExit();
  exitLog("romfs closed");
  exitLog(envIsNso() ? "NSO" : "NRO");
  exitLog(envHasNextLoad() ? "next-load available" : "no next-load");
#endif
  exitLog("return main");
  return 0;
}
