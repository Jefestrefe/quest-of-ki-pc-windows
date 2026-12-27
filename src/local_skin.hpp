#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
namespace ki {
inline int skinDeathPose(int age,bool timeout){if(age<1)age=1;if(age<76)return 22+((age>>2)&7);if(age<80)return 30;if(age<88)return 31;return timeout?33:32;}
class LocalSkin {
 unsigned size_=0,px_=0,py_=0;uint64_t mask_=0;unsigned count_=0;std::vector<uint8_t> data_;
public:
 bool load(const std::filesystem::path& p){
  *this=LocalSkin{};std::error_code ec;if(!std::filesystem::is_regular_file(p,ec))return false;
  auto n=std::filesystem::file_size(p,ec);if(ec||n<12||n>557072)return false;
  std::ifstream f(p,std::ios::binary);std::vector<uint8_t>d(static_cast<size_t>(n));if(!f.read(reinterpret_cast<char*>(d.data()),d.size())||f.peek()!=EOF)return false;return loadBytes(d);
 }
 bool loadBytes(const std::vector<uint8_t>& raw){
  *this=LocalSkin{};if(raw.size()<12)return false;auto h=raw.data();
  if(h[0]!='K'||h[1]!='I'||h[2]!='S'||(h[3]!='1'&&h[3]!='2')||h[4]<16||h[4]>64||h[5]>h[4]||h[6]>h[4]||h[7])return false;
  unsigned count=h[3]=='2'?34:22,header=count==34?16:12,sz=h[4];if(raw.size()!=header+count*sz*sz*4u)return false;
  uint64_t m=0;for(unsigned i=0;i<header-8;++i)m|=uint64_t(h[8+i])<<(8*i);if(!m||(m>>count))return false;
  std::vector<uint8_t>d(raw.begin()+header,raw.end());
  for(unsigned i=0;i<count;++i){bool visible=false;for(unsigned j=0;j<sz*sz;++j){auto* p=&d[(i*sz*sz+j)*4];if(!(m&(uint64_t(1)<<i))||!p[3])p[0]=p[1]=p[2]=p[3]=0;visible|=p[3]!=0;}if((m&(uint64_t(1)<<i))&&!visible)return false;}
  count_=count;size_=sz;px_=h[5];py_=h[6];mask_=m;data_=std::move(d);return true;
 }
 std::vector<uint8_t> canonicalBytes()const{
  if(!size_)return {};unsigned header=count_==34?16:12;std::vector<uint8_t> raw(header);
  raw[0]='K';raw[1]='I';raw[2]='S';raw[3]=count_==34?'2':'1';raw[4]=uint8_t(size_);raw[5]=uint8_t(px_);raw[6]=uint8_t(py_);
  for(unsigned i=0;i<header-8;++i)raw[8+i]=uint8_t(mask_>>(8*i));raw.insert(raw.end(),data_.begin(),data_.end());return raw;
 }
 bool draw(uint32_t* dst,int w,int h,int x,int y,int pose,unsigned opacity=255)const{
  if(!size_||pose<0||unsigned(pose)>=count_||!(mask_&(uint64_t(1)<<pose)))return false;
  x+=8-int(px_);y+=32-int(py_);
  for(unsigned j=0;j<size_;++j)for(unsigned i=0;i<size_;++i){int sx=x+int(i),sy=y+int(j);if(sx<0||sy<0||sx>=w||sy>=h)continue;
   auto p=&data_[4*(unsigned(pose)*size_*size_+j*size_+i)];unsigned a=(unsigned(p[3])*opacity+127)/255;if(!a)continue;uint32_t& b=dst[sy*w+sx];auto blend=[&](unsigned c,unsigned shift){return (c*a+((b>>shift)&255)*(255-a)+127)/255;};b=0xff000000u|(blend(p[0],16)<<16)|(blend(p[1],8)<<8)|blend(p[2],0);
  }return true;
 }
};
}
