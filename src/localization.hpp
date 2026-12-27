#pragma once
#include "nes_menu_font.hpp"
#include <array>
#include <vector>
#include <string>
#include <string_view>
#include <algorithm>
namespace ki {
enum class TextScene { Attract, Dialogue, Interlude, Warp, Notice, CampaignCard, EndingCard, Epilogue, Title, Stage, Retry, Clear, GameOver };
struct LocalText {
 int col, row, width, stride;
 std::vector<std::wstring> lines;
};
inline bool spanishInk(const RetroGraphics& gfx,wchar_t ch,int x,int y){
 wchar_t base=menuLetter(ch);
 bool accent=ch==L'á'||ch==L'é'||ch==L'í'||ch==L'ó'||ch==L'ú'||ch==L'Á'||ch==L'É'||ch==L'Í'||ch==L'Ó'||ch==L'Ú';
 bool tilde=ch==L'ñ'||ch==L'Ñ';
 bool diaeresis=ch==L'ü'||ch==L'Ü';
 if(y<0){
  if(!(accent||tilde||diaeresis))return false;
  if(y==-2)return accent?x==5:tilde?(x==3||x==4||x==6):(x==2||x==5);
  if(y==-1)return accent?x==4:tilde?(x==2||x==5):false;
  return false;
 }
 // The original eight-pixel body stays bit-for-bit identical, including
 // its baseline. Diacritics use two extra scanlines only above the body.
 if(accent||tilde||diaeresis)return menuInk(gfx,base,x,y);
 if(ch==L';')return (x>=3&&x<=4&&(y>=1&&y<=2||y>=4&&y<=5))||(x==2&&y==6);
 if(ch==L'¿'||ch==L'¡')return menuInk(gfx,base,7-x,7-y);
 return menuInk(gfx,ch,x,y);
}
inline bool textFits(const LocalText&t,int w=256,int h=240){
 if(t.col<0||t.row<0||t.width<=0||t.col+t.width>w/8||t.stride<1)return false;
 if(!t.lines.empty()&&t.row*8+int(t.lines.size()-1)*(t.stride==1?12:t.stride*8)+8>h)return false;
 return std::all_of(t.lines.begin(),t.lines.end(),[&](auto&s){return int(s.size())<=t.width;});
}
inline void spanishLine(uint32_t* canvas,int w,int h,const RetroGraphics& gfx,int x,int y,std::wstring_view text,uint32_t ink){
 for(auto ch:text){for(int yy=-2;yy<8;yy++)for(int xx=0;xx<8;xx++){
  if(x+xx>=0&&x+xx<w&&y+yy>=0&&y+yy<h&&spanishInk(gfx,ch,xx,yy))canvas[(y+yy)*w+x+xx]=ink;
 }x+=8;}
}
// Palette and reveal are derived from the actual original screen each time.
// Timing and animation owner remain Presentation; only rendered pixels change.
inline void translatedDialogue(uint32_t* canvas,int w,int h,const RetroGraphics& gfx,
 const PresentationFrame& current,const PresentationFrame& empty,const PresentationFrame& full,
 const LocalText& translation){
 if(!current.present||!textFits(translation,w,h))return;
 auto pal=gfx.palette(current.screen.paletteIndex);
 unsigned total=0,seen=0;
 std::array<unsigned,32> inkCounts{};
 auto clean=current;
 for(int tile=0;tile<960;tile++){
  if(full.screen.nametable[tile]==empty.screen.nametable[tile])continue;
  ++total;if(current.screen.nametable[tile]!=empty.screen.nametable[tile])++seen;
  clean.screen.nametable[tile]=empty.screen.nametable[tile];
  int x=tile%32*8,y=tile/32*8;
  for(int yy=0;yy<8;++yy)for(int xx=0;xx<8;++xx){
   auto fg=gfx.screenPixel(full.screen,pal,x+xx,y+yy);
   auto bg=gfx.screenPixel(empty.screen,pal,x+xx,y+yy);
   if(fg!=bg){for(int p=1;p<16;p++)if(RetroGraphics::argb(pal[p])==fg){++inkCounts[p];break;}}
   if(current.screen.nametable[tile]!=empty.screen.nametable[tile]&&x+xx<w&&y+yy<h)
     canvas[(y+yy)*w+x+xx]=gfx.presentationPixel(clean,pal,x+xx,y+yy);
  }
 }
 if(!total)return;
 unsigned n=0;for(auto&line:translation.lines)n+=line.size();
 unsigned budget=current.complete?n:std::min(n,unsigned((uint64_t(n)*seen)/total));
 auto inkIndex=std::max_element(inkCounts.begin()+1,inkCounts.begin()+16)-inkCounts.begin();
 auto ink=RetroGraphics::argb(pal[inkIndex]);
 for(unsigned i=0;i<translation.lines.size();i++){
  auto&line=translation.lines[i];unsigned count=std::min<unsigned>(budget,line.size());
  spanishLine(canvas,w,h,gfx,translation.col*8,translation.row*8+int(i)*(translation.stride==1?12:translation.stride*8),std::wstring_view(line).substr(0,count),ink);
  budget-=count;
 }
}
inline void eraseTextRect(uint32_t* canvas,int w,int h,int col,int row,int width,int rows,uint32_t background){
 for(int y=row*8;y<(row+rows)*8&&y<h;y++)for(int x=col*8;x<(col+width)*8&&x<w;x++)if(x>=0&&y>=0)canvas[y*w+x]=background;
}
inline void staticText(uint32_t* canvas,int w,int h,const RetroGraphics& gfx,const LocalText&t,uint32_t bg,uint32_t ink,int rows=1){
 if(!textFits(t,w,h))return;
 eraseTextRect(canvas,w,h,t.col,t.row,t.width,rows,bg);
 for(unsigned i=0;i<t.lines.size();i++)spanishLine(canvas,w,h,gfx,t.col*8,t.row*8+int(i)*(t.stride==1?12:t.stride*8),t.lines[i],ink);
}
// Explicitly mapped text bands only. Derive the original text palette.
inline void translatedBand(uint32_t* canvas,int w,int h,const RetroGraphics& gfx,
 int col,int row,int width,int rows,const std::vector<std::wstring>& lines,int startRow,int stride=1){
 if(col<0||row<0||width<1||rows<1||(col+width)*8>w||(row+rows)*8>h)return;
 int pitch=stride<0?-stride:stride*8;
 if(pitch<8||startRow<row||(!lines.empty()&&startRow*8+pitch*(int(lines.size())-1)+8>(row+rows)*8))return;
 for(auto&line:lines)if(int(line.size())>width)return;
 std::vector<std::pair<uint32_t,unsigned>> histogram;
 for(int y=row*8;y<(row+rows)*8;y++)for(int x=col*8;x<(col+width)*8;x++){
  auto p=canvas[y*w+x];auto it=std::find_if(histogram.begin(),histogram.end(),[&](auto&a){return a.first==p;});
  if(it==histogram.end())histogram.emplace_back(p,1);else ++it->second;
 }
 std::sort(histogram.begin(),histogram.end(),[](auto&a,auto&b){return a.second>b.second;});
 if(histogram.empty())return;
 uint32_t bg=histogram[0].first,ink=histogram.size()>1?histogram[1].first:bg;
 eraseTextRect(canvas,w,h,col,row,width,rows,bg);
 for(int i=0;i<int(lines.size());i++){
  // Center card labels on the actual viewport, independently of the
  // source-language erasure rectangle, which can be asymmetric.
  int x=(w-int(lines[i].size())*8)/2;
  if(x<0||x+int(lines[i].size())*8>w)continue;
  spanishLine(canvas,w,h,gfx,x,startRow*8+i*pitch,lines[i],ink);
 }
}
}
