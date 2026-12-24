#pragma once
#include <ctime>
const int cyan = 0x65dafa, muted = 0x9cb6cf, amber = 0xffc267;
string titleFor(int t) {
  string names[] = {tr("Inicio", "Home", "ホーム"),        tr("Estancias", "Rooms", "部屋"),
                    tr("Favoritos", "Favorites", "お気に入り"), tr("Ajustes", "Settings", "設定"), tr("Controles", "Controls", "操作"),
                    tr("Clima", "Climate", "空調"),      tr("Búsqueda", "Search", "検索"), tr("Energía","Energy","エネルギー"), tr("Cámaras","Cameras","カメラ"), tr("Escenas","Scenes","シーン")};
  return names[t];
}
string slotName(int k) {
  string names[] = {
      tr("Solar", "Solar", "太陽光"),           tr("Batería", "Battery", "バッテリー"),  tr("Casa", "Home", "ホーム"),
      tr("Red", "Grid", "系統電力"), tr("Vehículo", "Vehicle", "車両"), tr("Exterior", "Outside", "屋外")};
  return names[k];
}
void nav() {
  img({26, 665, 316, 72}, {12, 8, 251, 57});
  for (int n = 0; n <= Settings; n++) {
    int x = 275 + n * 223;
    rect(x, 18, 215, 47, dash.tab == n ? mint : 0x102440, 14);
    label(x + 17, 49, titleFor(n), 23, 190, dash.tab == n ? navy : white);
  }
}
void quad(SDL_Point a, SDL_Point b, SDL_Point c, SDL_Point d, int fill,
          int edge) {
  SDL_Point pts[] = {a, b, c, d, a};
  int top = a.y, bottom = a.y;
  for (auto p : pts) {
    top = std::min(top, p.y);
    bottom = std::max(bottom, p.y);
  }
  color(fill);
  for (int y = top; y < bottom; y++) {
    int lo = 2000, hi = -1;
    for (int k = 0; k < 4; k++) {
      auto u = pts[k], v = pts[k + 1];
      if ((u.y <= y) == (v.y <= y))
        continue;
      int x = u.x + (v.x - u.x) * (y - u.y) / (v.y - u.y);
      lo = std::min(lo, x);
      hi = std::max(hi, x);
    }
    if (lo <= hi)
      SDL_RenderDrawLine(r, lo, y, hi, y);
  }
  color(edge);
  SDL_RenderDrawLines(r, pts, 5);
}
void house(int active) {
  if (houseArt) {
    SDL_Rect dest{282, 98, 580, 439};
    SDL_RenderCopy(r, houseArt, nullptr, &dest);
  } else {
    label(350, 330, tr("Imagen no disponible", "Image unavailable", "画像を表示できません"), 24, 450, muted);
  }
}
#include "automatic.hpp"
#include "holo.hpp"
void summary() { drawHolo(); }
