// Render only the original Quox type (palette 0x1e), not later warp speakers.
// All text reveal and scene lifetime still belong to original presentation.
bool renderQuoxVideo(int w,int h){
 if(!animatedCutscenes||raceMode||shellPage!=ShellPage::None)return false;
 int floor=game->state().floor;bool warp=presentation.phase==ki::ScreenPhase::Active&&game->state().stage==ki::ProgressStage::WarpPresentation;bool ishtar=presentation.phase==ki::ScreenPhase::Intro;
 if(!warp&&!ishtar)return false;
 auto empty=gfx->interludeScreen(floor,warp,0);if(!empty.present||(warp&&empty.screen.paletteIndex!=0x1e)||(ishtar&&empty.screen.paletteIndex!=5))return false;
 auto&clip=warp?quoxClip:ishtarClip;const auto&path=warp?quoxPath:ishtarPath;
 if(!clip.open(path))return false;
 int age=warp?warpRevealAge+std::max(0,warpInitialTicks-game->state().warpTicks):presentation.age;
 if(!clip.at((std::max(0,age)*24/60)%clip.frames))return false;
 auto full=gfx->interludeScreen(floor,warp,-1);auto cur=gfx->interludeScreen(floor,warp,warp?warpReveal/5:introReveal/5);
 auto scene=warp?ki::TextScene::Warp:ki::TextScene::Interlude;
 int ww=w,hh=h;if(int64_t(w)*9>int64_t(h)*16)ww=std::max(1,h*16/9);else hh=std::max(1,w*9/16);int left=(w-ww)/2,top=(h-hh)/2;
 std::fill_n(clientFrame.mutableData(),size_t(w)*h,0xff000000u);BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=QuoxClip::width;bi.bmiHeader.biHeight=-QuoxClip::height;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 SetStretchBltMode(clientFrame.dc(),HALFTONE);SetBrushOrgEx(clientFrame.dc(),0,0,nullptr);if(StretchDIBits(clientFrame.dc(),left,top,ww,hh,0,0,QuoxClip::width,QuoxClip::height,clip.frame.data(),&bi,DIB_RGB_COLORS,SRCCOPY)==GDI_ERROR)return false;GdiFlush();
 int scale=std::max(1,hh/360);int pitch=8*scale,cols=std::min(52,std::max(16,(ww-64*scale)/pitch));
 auto* dest=clientFrame.mutableData();
 auto plot=[&](int x,int y,uint32_t c){for(int dy=0;dy<scale;dy++)for(int dx=0;dx<scale;dx++){int px=x+dx,py=y+dy;if(px>=left&&px<left+ww&&py>=top&&py<top+hh)dest[size_t(py)*w+px]=c;}};
 struct Glyph{wchar_t ch=L' ';int tile=-1;bool seen=false;};std::vector<std::vector<Glyph>> lines(1);
 auto append=[&](Glyph g){if(int(lines.back().size())>=cols)lines.emplace_back();lines.back().push_back(g);};
 if(!ki::japaneseUi()){
  auto t=ki::englishUi()?ki::englishMessage(scene,floor):ki::spanishMessage(scene,floor);if(!t)return false;
  unsigned total=0,seen=0,n=0;for(int i=0;i<960;i++)if(full.screen.nametable[i]!=empty.screen.nametable[i]){++total;if(cur.screen.nametable[i]!=empty.screen.nametable[i])++seen;}for(auto&l:t->lines)n+=l.size();if(!total)return false;
  unsigned budget=cur.complete?n:std::min(n,unsigned(uint64_t(n)*seen/total));
  std::vector<Glyph> word;bool revealedSpace=false;auto flush=[&](){if(word.empty())return;if(!lines.back().empty()&&int(lines.back().size()+word.size()+1)>cols)lines.emplace_back();if(!lines.back().empty())append({L' ',-1,revealedSpace});for(auto&g:word)append(g);word.clear();};
  for(auto&l:t->lines){for(wchar_t ch:l){bool yes=budget>0;if(budget)--budget;if(ch==L' '){flush();revealedSpace=yes;}else word.push_back({ch,-1,yes});}flush();revealedSpace=true;}
 }else{
  // Original tile glyphs and diacritics, not inferred Japanese text.
  int firstCol=warp?14:5,lastCol=warp?32:20;for(int row=warp?7:6;row<30;row+=2){int end=-1;for(int col=firstCol;col<lastCol;col++){int k=row*32+col;if(full.screen.nametable[k]!=empty.screen.nametable[k]||full.screen.nametable[k-32]!=empty.screen.nametable[k-32])end=col;}
   if(end<firstCol)continue;for(int col=firstCol;col<=end;col++){int k=row*32+col;append({L' ',k,cur.screen.nametable[k]!=empty.screen.nametable[k]||cur.screen.nametable[k-32]!=empty.screen.nametable[k-32]});}append({});
  }
 }
 if(lines.back().empty())lines.pop_back();if(lines.empty())return true;
 // Pixel-text at stable positions, with darkened video only under the dialogue.
 int lineHeight=(ki::japaneseUi()?18:13)*scale;int bandHeight=int(lines.size())*lineHeight+12*scale;int bandTop=top+hh-bandHeight-8*scale;
 if(bandTop<top)return false;for(int py=bandTop;py<top+hh;py++)for(int px=left;px<left+ww;px++){auto &v=dest[size_t(py)*w+px];v=0xff000000u|((v&0x00fcfcfcu)>>2);}
 auto pal=gfx->palette(cur.screen.paletteIndex);for(unsigned i=0;i<lines.size();++i){int x=left+(ww-int(lines[i].size())*pitch)/2;int y=bandTop+8*scale+int(i)*lineHeight+(ki::japaneseUi()?6*scale:0);
  for(auto&g:lines[i]){if(g.seen){if(g.tile<0){for(int yy=-2;yy<8;yy++)for(int xx=0;xx<8;xx++)if(ki::spanishInk(*gfx,g.ch,xx,yy))plot(x+xx*scale,y+yy*scale,0xffffffffu);}else{int sx=g.tile%32*8,sy=g.tile/32*8;for(int yy=-8;yy<8;yy++)for(int xx=0;xx<8;xx++)if(gfx->screenPixel(cur.screen,pal,sx+xx,sy+yy)!=gfx->screenPixel(empty.screen,pal,sx+xx,sy+yy))plot(x+xx*scale,y+yy*scale,0xffffffffu);}}x+=pitch;}
 }
 return true;
}
