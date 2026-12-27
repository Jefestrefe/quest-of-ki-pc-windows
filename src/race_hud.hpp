#pragma once
#include "race.hpp"
#include "ui_language.hpp"
#include "nes_menu_font.hpp"
#include <vector>
#include <string>
#include <array>
#include <algorithm>
namespace ki {
inline constexpr int RaceCanvasW=426,RaceCanvasH=240,RaceGameW=256,RaceGameH=240;
inline constexpr int RaceGameX=(RaceCanvasW-RaceGameW)/2,RaceGameY=RaceCanvasH-RaceGameH;
inline constexpr std::array<uint32_t,5> RaceHudTint{{0,0xFF70D8FFu,0xFFF9A1D0u,0xFFE5D46Bu,0xFF79F3ADu}};
inline std::wstring hudTime(uint32_t ms){
 auto min=ms/60000,sec=ms/1000%60,tenth=ms/100%10;
 return std::to_wstring(min)+L":"+(sec<10?L"0":L"")+std::to_wstring(sec)+L"."+std::to_wstring(tenth);
}
inline std::vector<RacePeer> hudRows(std::vector<RacePeer> rows,uint32_t localId,
 const RaceSnapshot& local,bool connected,uint32_t elapsed,uint32_t finishedMs){
 rows.erase(std::remove_if(rows.begin(),rows.end(),[](auto&r){return r.id<1||r.id>4;}),rows.end());
 auto self=std::find_if(rows.begin(),rows.end(),[&](auto&r){return r.id==localId;});
 if(self!=rows.end()){if(!self->state.finished){self->state=local;if(local.finished&&finishedMs)self->elapsedMs=finishedMs;}}
 else if(localId>=1&&localId<=4){RacePeer p{};p.id=localId;p.state=local;p.online=connected;p.elapsedMs=local.finished?finishedMs:elapsed;rows.push_back(p);}
 std::sort(rows.begin(),rows.end(),[](const auto&a,const auto&b){
  if(a.state.finished!=b.state.finished)return a.state.finished;
  if(a.state.finished)return a.elapsedMs!=b.elapsedMs?a.elapsedMs<b.elapsedMs:a.id<b.id;
  if(a.online!=b.online)return a.online;
  if(a.state.floor!=b.state.floor)return a.state.floor>b.state.floor;
  if(a.state.progress!=b.state.progress)return a.state.progress>b.state.progress;
  return a.id<b.id;
 });
 if(rows.size()>4)rows.resize(4);return rows;
}
inline std::wstring hudName(const RacePeer&r){
 std::wstring n=(r.nickname.empty()||r.nickname=="Jugador "+std::to_string(r.id))?uiText(L"Jugador ")+std::to_wstring(r.id):std::wstring(r.nickname.begin(),r.nickname.end());
 if(n.size()>12)n=n.substr(0,12);return n;
}
inline constexpr int RaceHudTop=26;
inline constexpr int RaceTimerTextY=60,RaceTimerHeight=25,RaceTimerY=47,RaceTimerRight=RaceCanvasW-4;
inline std::wstring hudTimerLabel(uint32_t elapsed){return hudTime(elapsed);}
inline int hudTimerLeft(uint32_t elapsed){(void)elapsed;return RaceCanvasW-84;}
inline bool hudContains(int x,int y,uint32_t elapsed){
 return y>=0&&y<RaceHudTop||(y>=RaceTimerY&&y<RaceTimerY+RaceTimerHeight&&x>=hudTimerLeft(elapsed)&&x<RaceTimerRight+2);
}
inline void renderRaceHud(uint32_t* canvas,const RetroGraphics&gfx,const std::vector<RacePeer>&rows,
 uint32_t localId,uint32_t elapsed,bool diagnostic){
 (void)diagnostic; // F9 is still available; never a permanent on-map hint.
 auto pal=gfx.palette(4);auto white=RetroGraphics::argb(pal[15]),dim=RetroGraphics::argb(0x10);
 // Two translucent bands only. 60% of underlying pixel intensity is retained.
 auto shade=[&](int x,int y,int w,int h){for(int yy=y;yy<y+h&&yy<RaceCanvasH;yy++)for(int xx=x;xx<x+w&&xx<RaceCanvasW;xx++)if(xx>=0&&yy>=0){
  uint32_t v=canvas[yy*RaceCanvasW+xx],out=0xff000000u;
  for(unsigned c:{0u,8u,16u})out|=(((v>>c)&255u)*60/100)<<c;
  canvas[yy*RaceCanvasW+xx]=out;
 }};
 auto text=[&](int x,int y,const std::wstring&s,uint32_t c){
  // Outline is only one native pixel, to remain readable over bright maps.
  for(int dy:{-1,0,1})for(int dx:{-1,0,1})if(dx||dy)
    menuTextPixels(canvas,RaceCanvasW,RaceCanvasH,gfx,x+dx,y+dy,s,0xff000000u);
  menuTextPixels(canvas,RaceCanvasW,RaceCanvasH,gfx,x,y,s,c);
 };
 shade(0,0,RaceCanvasW,RaceHudTop);
 for(int i=0;i<4;i++){
  int x0=i*RaceCanvasW/4,x1=(i+1)*RaceCanvasW/4,slot=x1-x0;
  auto center=[&](int y,const std::wstring&t,uint32_t c){text(x0+(slot-int(t.size())*8)/2,y,t,c);};
  if(i>=int(rows.size())){center(3,L"---",dim);center(14,uiText(L"LIBRE"),dim);continue;}
  const auto&r=rows[i];if(r.id<1||r.id>4)continue;
  center(3,hudName(r),RaceHudTint[r.id]);
  std::wstring status=std::to_wstring(i+1)+L" "+(r.state.finished?uiText(L"META"):!r.online?uiText(L"OFFLINE"):(japaneseUi()?L"かい":(englishUi()?L"F":L"P"))+std::to_wstring(r.state.floor)+(japaneseUi()?L" のこり":(englishUi()?L" L":L" V"))+std::to_wstring(r.state.lives)+(japaneseUi()?(r.state.progress==2?L" とびら":r.state.progress==1?L" かぎ":L" -"):(r.state.progress==2?L" D":r.state.progress==1?L" K":L" -")));
  if(r.id==localId&&status.size()<13)status+=L"*";
  if(status.size()>13)status.resize(13);
  center(14,status,white);
 }
 auto label=hudTimerLabel(elapsed);int left=hudTimerLeft(elapsed);
 shade(left,RaceTimerY,RaceTimerRight+2-left,RaceTimerHeight);
 {auto t=uiText(L"TOTAL");text(RaceTimerRight-int(t.size())*8,49,t,white);}
 text(RaceTimerRight-int(label.size())*8,RaceTimerTextY,label,white);
}
}
