#pragma once
#include "retrographics.h"
#include <cstdint>
#include <string>
#include <algorithm>
#include <array>
#include <map>
#ifdef _WIN32
#include <windows.h>
#endif
namespace ki {
// Glyphs are looked up from the player's own ROM at runtime. No extracted or
// copied pixels are part of the executable. Stage font background mapping:
// tile 60..69 digits, 6A..83 uppercase, F8 dash, F9 bang, FD dot, FE colon.
inline wchar_t menuLetter(wchar_t ch) noexcept {
 if(ch>=L'a'&&ch<=L'z')return ch-L'a'+L'A';
 switch(ch){
 case L'á':case L'Á':return L'A';case L'é':case L'É':return L'E';
 case L'í':case L'Í':return L'I';case L'ó':case L'Ó':return L'O';
 case L'ú':case L'Ú':case L'ü':case L'Ü':return L'U';
 case L'ñ':case L'Ñ':return L'N';case L'¿':return L'?';case L'¡':return L'!';
 default:return ch;
 }
}
#ifdef _WIN32
inline const std::array<unsigned char,64>& kanaGlyph(wchar_t ch){
 static std::map<wchar_t,std::array<unsigned char,64>> cache;
 auto found=cache.find(ch);if(found!=cache.end())return found->second;
 std::array<unsigned char,64> glyph{};
 HDC dc=CreateCompatibleDC(nullptr); if(!dc)return cache.emplace(ch,glyph).first->second;
 BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=8;bi.bmiHeader.biHeight=-8;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 uint32_t* pixels=nullptr; HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
 HFONT font=CreateFontW(-8,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,SHIFTJIS_CHARSET,OUT_TT_ONLY_PRECIS,CLIP_DEFAULT_PRECIS,NONANTIALIASED_QUALITY,FIXED_PITCH|FF_MODERN,L"MS Gothic");
 if(bmp&&pixels&&font){
  auto ob=SelectObject(dc,bmp);auto of=SelectObject(dc,font);
  wchar_t face[LF_FACESIZE]{};GetTextFaceW(dc,LF_FACESIZE,face);WORD index=0xffff;
  if(std::wstring(face)==L"MS Gothic"&&GetGlyphIndicesW(dc,&ch,1,&index,GGI_MARK_NONEXISTING_GLYPHS)!=GDI_ERROR&&index!=0xffff){
   std::fill_n(pixels,64,0u);SetBkColor(dc,RGB(0,0,0));SetBkMode(dc,OPAQUE);SetTextColor(dc,RGB(255,255,255));
   TEXTMETRICW tm{};GetTextMetricsW(dc,&tm);TextOutW(dc,0,std::min(0,8-int(tm.tmHeight)),&ch,1);GdiFlush();
   for(int i=0;i<64;i++)glyph[i]=(pixels[i]&0xffffffu)!=0;
  }
  SelectObject(dc,of);SelectObject(dc,ob);
 }
 if(font)DeleteObject(font);if(bmp)DeleteObject(bmp);DeleteDC(dc);
 return cache.emplace(ch,glyph).first->second;
}
#endif
inline bool menuInk(const RetroGraphics& gfx,wchar_t ch,int x,int y){
#ifdef _WIN32
 if(ch>=0x3000&&ch<=0x9fff)return x>=0&&x<8&&y>=0&&y<8&&kanaGlyph(ch)[y*8+x];
#endif
 ch=menuLetter(ch);
 int tile=-1;if(ch>=L'0'&&ch<=L'9')tile=0x60+ch-L'0';
 else if(ch>=L'A'&&ch<=L'Z')tile=0x6A+ch-L'A';
 else if(ch==L'-')tile=0xF8;else if(ch==L'!')tile=0xF9;else if(ch==L'.')tile=0xFD;else if(ch==L':')tile=0xFE;
 if(tile>=0)return gfx.patternPixel(tile/64,tile%64,x,y)==3;
 // Only missing punctuation is drawn using tiny geometric strokes. Original
 // alphanumerics are unchanged. Space is transparent.
 switch(ch){
 case L' ':return false;
 case L'\'':return (x==3&&y==1)||(x==2&&y==2)||(x==3&&y==2);
 case L'"':return (x==2||x==5)&&(y==1||y==2);
 case L'_':return y==6&&x>=1&&x<=6;
 case L'/':return y>=1&&y<=6&&x==7-y;
 case L'%':return (y>=1&&y<=6&&x==7-y)||(x==1&&y==1)||(x==2&&y==2)||(x==5&&y==5)||(x==6&&y==6);
 case L'*':return (x==3&&y>=1&&y<=5)||(y==3&&x>=1&&x<=5)||(x==y&&x>=2&&x<=4)||(x+y==6&&x>=2&&x<=4);
 case L'[':case L'(':return (x==2&&y>=1&&y<=6)||((y==1||y==6)&&x>=2&&x<=4);
 case L']':case L')':return (x==5&&y>=1&&y<=6)||((y==1||y==6)&&x>=3&&x<=5);
 case L'+':return (x==3&&y>=1&&y<=5)||(y==3&&x>=1&&x<=5);
 case L'>':return (y>=1&&y<=5)&&(x==2+std::min(y-1,5-y));
 case L'=':return (y==2||y==4)&&x>=1&&x<=6;
 case L'|':return x==3&&y>=1&&y<=6;
 case L',':return (x==3&&y==5)||(x==2&&y==6);
 case L'?':return ((y==1&&x>=2&&x<=5)||(x==5&&y<=3&&y>=1)||(x==4&&y==3)||(x==3&&y==4)||(x==3&&y==6));
 default:return false;
 }
}
inline void menuTextPixels(uint32_t* canvas,int w,int h,const RetroGraphics& gfx,int x,int y,const std::wstring& text,uint32_t color){
 for(wchar_t ch:text){
  if(x>=w)break;
  for(int yy=0;yy<8;yy++)for(int xx=0;xx<8;xx++)
   if(x+xx>=0&&x+xx<w&&y+yy>=0&&y+yy<h&&menuInk(gfx,ch,xx,yy))canvas[(y+yy)*w+x+xx]=color;
  x+=8;
 }
}
inline void menuCursor(uint32_t* canvas,int w,int h,const RetroGraphics& gfx,int x,int y,const NesPalette& pal){
 for(int yy=0;yy<8;yy++)for(int xx=0;xx<8;xx++){
  auto c=gfx.patternPixel(4+0x2A/64,0x2A%64,xx,yy);
  if(c&&x+xx>=0&&x+xx<w&&y+yy>=0&&y+yy<h)canvas[(y+yy)*w+x+xx]=RetroGraphics::argb(pal[12+c]);
 }
}
}
