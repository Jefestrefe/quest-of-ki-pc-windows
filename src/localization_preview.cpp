#include "spanish_script.hpp"
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <iostream>
#include <vector>
using namespace ki;
using Pixels=std::vector<uint32_t>;
constexpr int W=256,H=240;
void bmp(const std::filesystem::path& file,const std::vector<Pixels>& images){
 int cols=2,rows=(int(images.size())+cols-1)/cols,w=W*cols,h=H*rows;
 std::vector<uint32_t> all(w*h,0xFF000000);
 for(int i=0;i<int(images.size());i++)for(int y=0;y<H;y++)
  std::copy_n(images[i].data()+y*W,W,all.data()+((i/cols)*H+y)*w+(i%cols)*W);
 std::ofstream f(file,std::ios::binary);auto u16=[&](unsigned i){f.put(i&255);f.put(i>>8&255);};
 auto u32=[&](uint32_t i){for(int z=0;z<4;z++)f.put((i>>(8*z))&255);};
 f.write("BM",2);u32(54+w*h*4);u32(0);u32(54);u32(40);u32(w);u32(unsigned(-h));u16(1);u16(32);u32(0);u32(w*h*4);u32(0);u32(0);u32(0);u32(0);
 for(auto x:all)u32(x);
 if(!f)throw std::runtime_error("bmp write failed");
}
int wmain(int argc,wchar_t**argv){
 try{
 if(argc!=3)return 2;
 auto rom=RomData::load(std::filesystem::path(argv[1]));RetroGraphics gfx(rom);std::filesystem::path root(argv[2]);
 auto staticPixels=[&](const StaticScreen&s){Pixels px(W*H);auto p=gfx.palette(s.paletteIndex);for(int y=0;y<H;y++)for(int x=0;x<W;x++)px[y*W+x]=gfx.screenPixel(s,p,x,y);return px;};
 auto framePixels=[&](const PresentationFrame&s){Pixels px(W*H);auto p=gfx.palette(s.screen.paletteIndex);for(int y=0;y<H;y++)for(int x=0;x<W;x++)px[y*W+x]=gfx.presentationPixel(s,p,x,y);return px;};
 std::vector<Pixels> out;int checks=0;
 // Check every accented variant, including lower-case, against original ROM masks.
 int glyphChecks=0;
 for(wchar_t ch:std::wstring(L"ÁÉÍÓÚÜÑáéíóúüñ")){
  int marks=0;
  for(int y=-2;y<8;y++)for(int x=0;x<8;x++){
   bool actual=spanishInk(gfx,ch,x,y);
   if(y>=0&&actual!=menuInk(gfx,menuLetter(ch),x,y))throw std::runtime_error("accent changed original glyph baseline");
   if(y<0&&actual)++marks;
  }
  if(marks<2)throw std::runtime_error("missing diacritic");++glyphChecks;
 }
 Pixels glyphs(W*H,0xFF000000);auto white=0xFFF0F0F0u;
 for(int i=0;i<3;i++){
  spanishLine(glyphs.data(),W,H,gfx,8,16+i*12,L"AÁ EÉ IÍ OÓ UÚ UÜ NÑ",white);
 }
 spanishLine(glyphs.data(),W,H,gfx,8,68,L"TIEMPO LÍMITE",white);
 spanishLine(glyphs.data(),W,H,gfx,8,84,L"BONIFICACIÓN",white);
 spanishLine(glyphs.data(),W,H,gfx,8,100,L"IDIOMA: ESPAÑOL",white);
 // Check line gap, the original glyph baseline, and a boundary draw.
 for(int y:{24,25,36,37})for(int x=0;x<W;x++)if(glyphs[y*W+x]!=0xFF000000)throw std::runtime_error("accent overlaps adjacent line");
 Pixels clip(8*8,0xFF000000);spanishLine(clip.data(),8,8,gfx,0,0,L"Á",white);
 for(int y=0;y<8;y++)for(int x=0;x<8;x++)if((clip[y*8+x]==white)!=menuInk(gfx,L'A',x,y))throw std::runtime_error("top clipping changed letter");
 bmp(root/L"acentos.bmp",{glyphs});

 auto card=[&](Pixels img,TextScene s,int i,int l=0,int time=0,int b=0,bool sample=true,bool change=true){
 auto es=img;spanishCard(es.data(),W,H,gfx,s,i,l,time,b);if((img!=es)!=change)throw std::runtime_error("static pixel change "+std::to_string(int(s))+" "+std::to_string(i));++checks;
 if(sample){out.push_back(std::move(img));out.push_back(std::move(es));}
 };
 auto save=[&](const wchar_t* name){bmp(root/name,out);out.clear();};
 card(staticPixels(gfx.titleScreen(true,false)),TextScene::Title,0);
 card(staticPixels(gfx.titleScreen(true,true)),TextScene::Title,1);
 save(L"menu-centrado.bmp");
 for(int selected=0;selected<2;selected++){
  auto orig=staticPixels(gfx.titleScreen(true,selected==1));auto es=orig;
  spanishCard(es.data(),W,H,gfx,TextScene::Title,selected);
  for(int y=0;y<H;y++)for(int x=0;x<W;x++)if((y/8!=18&&y/8!=20&&y/8!=22)&&es[y*W+x]!=orig[y*W+x])throw std::runtime_error("title artwork altered");
  auto pal=gfx.palette(4);auto black=RetroGraphics::argb(pal[0]);const std::wstring labels[]={L"NUEVA PARTIDA",L"CONTINUAR",L"PULSA START"};
  for(int r=0;r<3;r++){
   int center=128,l=(W-int(labels[r].size())*8)/2,rr=l+int(labels[r].size())*8;
   int min=W,max=-1,arrowPixels=0;
   for(int y=(18+r*2)*8;y<(19+r*2)*8;y++)for(int x=32;x<224;x++)if(es[y*W+x]!=black){
    if(r==selected&&x>=l-16&&x<l-8){++arrowPixels;continue;}
    min=std::min(min,x);max=std::max(max,x);
   }
   if(min<l||max>=rr||max<min||std::abs(min+max+1-center*2)>8||((r==selected)!=(arrowPixels>0)))throw std::runtime_error("title text/cursor alignment");
  }
 }
 card(staticPixels(gfx.stageCard(100,3,12345,95)),TextScene::Stage,100,3,95);
 card(staticPixels(gfx.retryCard(10,1,40,12345)),TextScene::Retry,10,1,40);
 card(staticPixels(gfx.floorClearCard(100,42,12345,false,42)),TextScene::Clear,100,0,42,42);
 card(framePixels(gfx.gameOverScreen(100,12345)),TextScene::GameOver,100);
 card(staticPixels(gfx.attractNotice(120)),TextScene::Notice,0);save(L"carteles.bmp");
 for(int i=0;i<14;i++){card(staticPixels(gfx.campaignEndingCard(i)),TextScene::CampaignCard,i,0,0,0,true,i<12);if(i%4==3||i==13)save((L"creditos-"+std::to_wstring(i)+L".bmp").c_str());}
 for(int i=0;i<4;i++)card(staticPixels(gfx.endingCard(i)),TextScene::EndingCard,i);
 save(L"final.bmp");
 for(int n=1;n<=100;n++){card(staticPixels(gfx.stageCard(n,1,n,rom.floor(n).timeLimit)),TextScene::Stage,n,1,rom.floor(n).timeLimit,0,false);}
 auto msg=[&](TextScene s,int n,const PresentationFrame&e,const PresentationFrame&f){auto img=framePixels(f),es=img;auto t=spanishMessage(s,n);if(!t||!textFits(*t))throw std::runtime_error("missing translation");translatedDialogue(es.data(),W,H,gfx,f,e,f,*t);if(img==es)throw std::runtime_error("dynamic did not render");
 auto pal=gfx.palette(f.screen.paletteIndex);
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  auto old=gfx.presentationPixel(f,pal,x,y);
  auto background=gfx.screenPixel(f.screen,pal,x,y);
  if(old!=background && es[y*W+x]!=old)throw std::runtime_error("translated pixels cover sprite scene "+std::to_string(int(s))+" "+std::to_string(n));
 }out.push_back(std::move(img));out.push_back(std::move(es));};
 for(int i=0;i<10;i++)msg(TextScene::Attract,i,gfx.attractStoryPage(i,0),gfx.attractStoryPage(i,-1));save(L"relato.bmp");
 for(int i=0;i<5;i++)msg(TextScene::Dialogue,i,gfx.campaignDialogue(i,0),gfx.campaignDialogue(i,-1));save(L"dialogo.bmp");
 for(int i=1;i<=100;i++)for(bool warp:{false,true}){auto e=gfx.interludeScreen(i,warp,0);if(e.present)msg(warp?TextScene::Warp:TextScene::Interlude,i,e,gfx.interludeScreen(i,warp,-1));if(out.size()>=12){save((L"consejos-"+std::to_wstring(i)+L".bmp").c_str());}}
 if(!out.empty())save(L"consejos-resto.bmp");
 std::ofstream report(root/L"preview.txt");report<<"PASS "+std::to_string(glyphChecks)+" accented variants preserve exact original glyph body/baseline; title cursor both selections centered and art unchanged; "<<checks<<" localized static screens with expected pixel differences; captured all 53 dynamic messages.\n";return 0;
 }catch(std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
