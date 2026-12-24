#pragma once
void paintShape(const Shape &s, int fill, int edge) {
  auto &pts = s.pts;
  if (s.fill) {
    int lo = 600, hi = 0;
    for (auto p : pts) {
      lo = std::min(lo, p.y);
      hi = std::max(hi, p.y);
    }
    color(fill);
    for (int y = lo; y < hi; ++y) {
      int cuts[64], n = 0;
      auto a = pts.back();
      for (auto b : pts) {
        if ((a.y <= y) != (b.y <= y))
          cuts[n++] = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
        a = b;
      }
      std::sort(cuts, cuts + n);
      for (int i = 1; i < n; i += 2)
        SDL_RenderDrawLine(r, cuts[i - 1], y, cuts[i], y);
    }
  }
  color(edge);
  SDL_RenderDrawLines(r, pts.data(), pts.size());
  if (s.fill || s.style == "edge" || s.style == "pglow")
    SDL_RenderDrawLine(r, pts.front().x, pts.front().y, pts.back().x,
                       pts.back().y);
}
void centered(SDL_Point p, string text, int size, int ink) {
  int width = textWidth(text, size);
  label(p.x - width / 2, p.y + 4, text, size, 180, 0x04142d);
  label(p.x - width / 2, p.y + 3, text, size, 180, ink);
}
void drawHolo() {
  std::map<string, const Entity *> index;
  for (auto &e : dash.all)
    if (available(e))
      index[e.id] = &e;
  auto state = [&](const string &id) -> string {
    return index.count(id) ? index.at(id)->state : "";
  };
  auto number = [&](const string &id) {
    string v = state(id);
    std::replace(v.begin(), v.end(), ',', '.');
    char *end = nullptr;
    double x = strtod(v.c_str(), &end);
    return end != v.c_str() && !*end && std::isfinite(x) && fabs(x) < 1e7 ? x
                                                                          : NAN;
  };
  struct Status {
    int tint = 0;
    string value;
  };
  std::map<string, Status> status;
  int alerts = 0, home = 0, seen = 0, ac = 0, units = 0, known = 0,
      contacts = 0, checked = 0;
  const int red = 0xff5877;
  Overview overview(dash);
  if (holo.active)
    for (auto &z : holo.rooms) {
      auto &v = status[z.id];
      string mode = state(z.ac), media = state(z.media);
      if (!z.ac.empty()) {
        units++;
        if (!mode.empty()) {
          known++;
          ac += mode != "off";
        }
        v.value = index.count(z.ac) ? index[z.ac]->temp : "—";
      }
      if (!z.ev.empty())
        v.value = state(z.ev).empty() ? "—" : state(z.ev) + "%";
      if (mode == "heat")
        v.tint = 0xff9440;
      else if (mode == "cool" || mode == "dry" || mode == "fan_only" ||
               mode == "heat_cool" || mode == "auto")
        v.tint = cyan;
      else if (state(z.light) == "on")
        v.tint = amber;
      else if (media == "playing" || media == "on" || media == "paused")
        v.tint = cyan;
      else if (std::find(z.modes.begin(), z.modes.end(), state(z.appliance)) !=
               z.modes.end())
        v.tint = mint;
      bool alarm = false, smoke = false;
      for (auto &id : z.sensors) {
        contacts++;
        auto st = state(id);
        checked += st == "on" || st == "off";
        if (st == "on") {
          alarm = true;
          smoke |= id == holo.smoke;
        }
      }
      if (alarm) {
        alerts++;
        v.tint = red;
        v.value = smoke ? tr("HUMO", "SMOKE", "煙検知") : tr("ABIERTA", "OPEN", "開");
      }
    }
  if (holo.active)
    for (auto &id : holo.people) {
      home += state(id) == "home";
      seen += !state(id).empty();
    }
  rect(29, 84, 1142, 502, 0x091b36, 25);
  if (dash.inside || !holo.active)
    schematic(overview);
  else
    for (auto &s : holo.views[dash.inside ? 1 : 0]) {
      auto &v = status[s.room];
      auto &c = s.style;
      int fill = s.color, edge = fill;
      string text = s.text;
      int ink = white;
      if (c == "rf") {
        edge = v.tint ? v.tint : 0x359dde;
        fill = v.tint ? ((v.tint & 0xfcfcfc) >> 2) + 0x0d2044 : 0x103572;
      } else if (c == "rv") {
        text = v.value;
        ink = v.tint ? v.tint : cyan;
      } else if (c == "win" || c == "door" || c == "sgate") {
        if (v.tint)
          edge = fill = v.tint;
      } else if (c == "pv")
        edge = 0xa9bad6;
      if (s.panel >= 0) {
        auto id = holo.panels.at(s.panel);
        double w = number(id);
        if (index.count(id) && index[id]->unit == "kW")
          w *= 1000;
        bool ok = std::isfinite(w) && w >= 0 && w < 1e6;
        if (c == "pw")
          text = ok ? std::to_string(int(w + 0.5)) + " W" : "—";
        else {
          int b = ok ? int(std::min(1., w / 300) * 150) : 0;
          if (c == "pglow" && !b)
            continue;
          edge = b ? amber : 0x5886bc;
          fill = b ? 0x594025 + b * 0x010100 : 0x112646;
        }
      }
      if (s.pts.size() == 1) {
        if (!text.empty())
          centered(s.pts[0], text, c == "rn" ? 10 : 11, ink);
      } else
        paintShape(s, fill, edge);
    }
  char clock[12] = "--:--", date[20] = "";
  auto now = std::time(nullptr);
  if (auto t = std::localtime(&now)) {
    strftime(clock, sizeof clock, "%H:%M", t);
    strftime(date, sizeof date, language == Ja ? "%Y / %m / %d" : "%d / %m / %Y", t);
  }
  label(55, 143, holo.active ? "CASA   HOLO" : tr("MI CASA", "MY HOME", "マイホーム"), 22,
        226, mint);
  label(50, 224, clock, 76, 250);
  label(56, 260, date, 21, 210, muted);
  string names[] = {tr("Alertas","Alerts","アラート"),tr("En casa","At home","在宅"),tr("Luces","Lights","照明")};
  alerts=int(activeAlerts(dash.all).size());
  string counts[]={std::to_string(alerts),overview.people.count(),overview.lights.count()};
  for(int i=0;i<3;i++) {
    int y=293+60*i, tint=i==0 && alerts?red:i==1?mint:i==2 && overview.lights.on?amber:cyan;
    bool focus=dash.tile==6+i;
    rect(50,y,226,48,focus?mint:0x29465e,15);
    rect(53,y+3,220,42,0x142c4a,13);
    rect(65,y+19,10,10,tint,5);
    label(83,y+30,names[i],19,95);
    label(184,y+30,counts[i],counts[i].size()>7?13:17,65,tint);
    label(253,y+30,">",17,17,mint);
  }
  rect(50, 505, 226, 50, 0x183f5f, 18);
  label(71, 538, "Y     " + (dash.inside ? tr("INTERIOR", "INTERIOR", "室内") : tr("EXTERIOR", "EXTERIOR", "外観")), 20,
        199, mint);
  int colors[] = {amber, 0xc0a1ff, mint, cyan, white, cyan};
  for (int i = 0; i < 6; i++) {
    int y = 88 + 83 * i;
    int tint = colors[i];
    if (dash.tile == i)
      rect(875, y, 292, 78, mint, 19);
    rect(878, y + 3, 286, 72, 0x132d4f, 16);
    if (!holo.active || !dash.slots[i].empty()) {
      auto title = overview.title(i), value = overview.value(i);
      label(898, y + 29, title, textWidth(title, 18) > 240 ? 15 : 18, 247, tint);
      label(898, y + 60, value, textWidth(value, 24) > 240 ? 18 : 24, 247);
      continue;
    }
    string id = dash.slots[i].empty() ? holo.metrics[i] : dash.slots[i];
    string val = "—";
    double f = number(id);
    if (index.count(id)) {
      auto &e = *index[id];
      val = e.temp.empty() ? e.state + " " + e.unit : e.temp;
      if (id == holo.metrics[i] && std::isfinite(f) && i != 5) {
        if ((i == 0 || i == 2 || i == 3) && e.unit == "W")
          f /= 1000.;
        char buf[64];
        snprintf(buf, sizeof buf, i == 1 || i == 4 ? "%.0f %%" : "%.2f kW",
                 i == 3 ? fabs(f) : f);
        val = buf;
        if (i == 3 && f != 0)
          val = tr(f > 0 ? "Entra " : "Sale ", f > 0 ? "In " : "Out ", f > 0 ? "買電 " : "売電 ") + val;
      } else if (i == 5 && id == holo.metrics[i] && e.temp.empty())
        val = "—";
    }
    label(897, y + 32, slotName(i), 19, 110, tint);
    label(1010, y + 33, val, textWidth(val, 23) > 145 ? 18 : 23, 150);
    rect(897, y + 52, 244, 5, 0x294863, 2);
    if (id == holo.metrics[i] && std::isfinite(f) && i < 5) {
      int length =
          int(244 * std::min(1., fabs(f) / (i == 1 || i == 4 ? 100. : 6.)));
      if (length > 4)
        rect(897, y + 52, length, 5, tint, 2);
    }
  }
}
