#pragma once
struct Action { string name, service; J params = J::object(); double lo=0, hi=0, step=0; string field; };
inline vector<Action> actions(const Entity &e) {
  vector<Action> a;
  if (!e.control()) return a;
  auto d=e.domain();
  auto add=[&](string n,string s,J p=J::object()){a.push_back({n,s,p});};
  auto num=[&](const char *k,double fallback){auto i=e.attrs.find(k);return i!=e.attrs.end() && i->is_number()?i->get<double>():fallback;};
  auto features=static_cast<unsigned>(std::clamp(num("supported_features",0),0.,4294967295.));
  auto slider=[&](string n,string service,string field,double v,double lo,double hi,double step){if(step>0 && hi>lo) a.push_back({n,service,J{{field,std::clamp(v,lo,hi)}},lo,hi,step,field});};
  auto toggle=[&](){add(e.state=="on"?tr("Apagar","Turn off","オフにする"):tr("Encender","Turn on","オンにする"),e.state=="on"?"turn_off":"turn_on");};
  if(d=="light" || d=="switch" || d=="fan" || d=="input_boolean" || d=="automation") toggle();
  if(d=="light") {
    bool dim=e.attrs.contains("brightness");
    if(e.attrs.contains("supported_color_modes") && e.attrs["supported_color_modes"].is_array())
      for(auto &m:e.attrs["supported_color_modes"]) if(m.is_string() && m!="onoff" && m!="unknown") dim=true;
    if(dim) slider(tr("Brillo","Brightness","明るさ"),"turn_on","brightness_pct",num("brightness",128)*100/255,1,100,1);
  }
  if(d=="light" && e.attrs.contains("supported_color_modes") && e.attrs["supported_color_modes"].is_array()) {
    for(auto &m:e.attrs["supported_color_modes"]) if(m=="color_temp") {
      slider(tr("Temperatura de color","Color temperature","色温度"),"turn_on","color_temp_kelvin",num("color_temp_kelvin",3500),num("min_color_temp_kelvin",2000),num("max_color_temp_kelvin",6500),100);break;
    }
  }
  if(d=="fan" && (features&1)) slider(tr("Velocidad","Speed","風量"),"set_percentage","percentage",num("percentage",50),0,100,num("percentage_step",1));
  if(d=="fan" && (features&2))add(tr("Oscilar","Oscillate","首振り"),"oscillate",J{{"oscillating",!(e.attrs.contains("oscillating") && e.attrs["oscillating"]==true)}});
  if(d=="climate") {
    auto modes=[&](const char *key,const char *service,const char *field) {
      auto it=e.attrs.find(key);
      if(it!=e.attrs.end() && it->is_array())
        for(auto &m:*it) if(m.is_string()) add(m.get<string>(),service,J{{field,m}});
    };
    if((features&1) && e.attrs.contains("temperature") && e.attrs["temperature"].is_number()) {
      double t=num("temperature",22), step=num("target_temp_step",1), lo=num("min_temp",7),hi=num("max_temp",35);
      slider(tr("Temperatura","Temperature","温度"),"set_temperature","temperature",t,lo,hi,step);
    }
    modes("hvac_modes","set_hvac_mode","hvac_mode");
    if(features&8) modes("fan_modes","set_fan_mode","fan_mode");
    if(features&16) modes("preset_modes","set_preset_mode","preset_mode");
    if(features&32) modes("swing_modes","set_swing_mode","swing_mode");
    if(features&512) modes("swing_horizontal_modes","set_swing_horizontal_mode","swing_horizontal_mode");
  }
  if(d=="cover") {if(features&1)add(tr("Abrir","Open","開く"),"open_cover");if(features&2)add(tr("Cerrar","Close","閉じる"),"close_cover");if(features&8)add(tr("Detener","Stop","停止"),"stop_cover");if(features&4)slider(tr("Posición","Position","位置"),"set_cover_position","position",num("current_position",50),0,100,1);}
  if(d=="media_player") {if(features&128)add(tr("Encender","Turn on","オンにする"),"turn_on");if(features&256)add(tr("Apagar","Turn off","オフにする"),"turn_off");if(features&16)add(tr("Anterior","Previous","前へ"),"media_previous_track");if(features&32)add(tr("Siguiente","Next","次へ"),"media_next_track");if(features&16384)add(tr("Reproducir","Play","再生"),"media_play");if(features&1)add(tr("Pausar","Pause","一時停止"),"media_pause");if(features&4)slider(tr("Volumen","Volume","音量"),"volume_set","volume_level",num("volume_level",0.5),0,1,0.01);}
  if(d=="vacuum") {if(features&8192)add(tr("Limpiar","Clean","掃除開始"),"start");if(features&4)add(tr("Pausar","Pause","一時停止"),"pause");if(features&16)add(tr("Volver a base","Return to dock","ドックへ戻る"),"return_to_base");}
  if(d=="scene" || d=="script")add(tr("Ejecutar","Run","実行"),"turn_on");
  return a;
}

inline bool quickToggle(const Entity &e) {
  auto d=e.domain();
  return e.control() && (e.state=="on" || e.state=="off") && (d=="light" || d=="switch" || d=="fan" || d=="input_boolean");
}
