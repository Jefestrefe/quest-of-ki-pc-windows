#include "audio.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
namespace ki {
namespace {
constexpr uint32_t mask24=0xffffff, overflow24=0x1000000;
constexpr unsigned group_first[4]={0,3,4,5}, group_last[4]={3,4,5,9};
constexpr unsigned max_ids[4]={10,7,3,8};
constexpr double cpu_hz=1789773.0;
constexpr unsigned noise_period[16]={4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068};
constexpr double duty_cycle[4]={0.125,0.25,0.5,0.75};
}
AudioSequencer::AudioSequencer()=default;
AudioSequencer::~AudioSequencer()=default;
uint8_t AudioSequencer::read(uint16_t a) {
    if(a<0xa000||a>0xbfff||bank_.size()!=8192){fault_=true;return 0;}
    return bank_[a-0xa000];
}
uint16_t AudioSequencer::word(uint16_t a){uint16_t lo=read(a);return uint16_t(lo|(uint16_t(read(uint16_t(a+1)))<<8));}
uint8_t AudioSequencer::fetch(Voice& v){return read(v.ptr++);}
void AudioSequencer::stop(){
    v_={};ids_={};rate_={};phase_={};delta_={};ticks_={};channel_={};marker_=false;waveform_phase_={};noise_lfsr_=1;last_in_=last_out_=0;
}
bool AudioSequencer::load_rom(const std::vector<uint8_t>& rom){
    stop();bank_.clear();fault_=false;
    if(rom.size()<16||std::memcmp(rom.data(),"NES\x1a",4)!=0||rom[4]!=8||rom[5]!=8||((rom[6]>>4)|(rom[7]&0xf0))!=4||(rom[7]&0x0c)==8)return false;
    size_t offset=16+((rom[6]&4)?512:0)+8192;
    if(rom.size()<offset+8192)return false;
    bank_.assign(rom.begin()+offset,rom.begin()+offset+8192);
    // Basic structural check for this revision, not a cryptographic ROM validation.
    if(word(0xa000)!=0xa004||word(0xa002)!=0xa05e||word(0xa81f)!=0xa82f){bank_.clear();fault_=false;return false;}
    return true;
}
void AudioSequencer::clear_group(unsigned g){
    if(g>3)return;
    ids_[g]=0;
    for(size_t i=group_first[g];i<group_last[g];++i)v_[i]=Voice{};
}
void AudioSequencer::load_voice(size_t slot,uint16_t a){
    Voice v{};v.ptr=a;v.ch=fetch(v);auto e=fetch(v);v.env=word(uint16_t(0xa8f7+2*e));v.base=fetch(v)&0xf0;v.active=!fault_&&v.ch<4;
    if(v.ch>=4)fault_=true;
    v_[slot]=v;
}
bool AudioSequencer::play_music(uint8_t id){
    if(!loaded()||id>max_ids[3])return false;
    if(id==ids_[3])return true;
    clear_group(3);if(!id)return true;
    const uint16_t p=word(uint16_t(0xa81f+2*(id-1)));
    const uint32_t r=uint32_t(word(uint16_t(p+8)))<<8;
    rate_[1]=r;phase_[1]=overflow24-r;delta_[1]=0;ticks_[1]=0;
    for(unsigned i=0;i<4;++i)load_voice(i+5,word(uint16_t(p+2*i)));
    ids_[3]=id;return !fault_;
}
bool AudioSequencer::play_sfx(uint8_t g,uint8_t id){
    if(!loaded()||g>2||id>max_ids[g])return false;
    if(!id){clear_group(g);return true;}
    if(g==0&&id==ids_[g])return true;
    if(g>0&&ids_[g]>id)return true; // priority as in driver
    clear_group(g);
    if(!g){
        uint16_t p=word(uint16_t(0xa7a7+2*(id-1)));
        rate_[0]=uint32_t(word(uint16_t(p+6)))<<8;delta_[0]=0;phase_[0]=overflow24-rate_[0];ticks_[0]=0;
        for(unsigned i=0;i<3;++i)load_voice(i,word(uint16_t(p+2*i)));
    }else{
        uint16_t p=word(uint16_t((g==1?0xa80b:0xa819)+2*(id-1)));
        load_voice(group_first[g],p);
    }
    ids_[g]=id;return !fault_;
}
void AudioSequencer::restart_envelope(Voice& v){v.envpos=0;v.envstep=v.envcount=0;}
void AudioSequencer::envelope(Voice& v){
    if(!v.active||!v.sounding||!v.period){v.level=0;return;}
    if(v.ch==2){v.level=15;return;}
    // Envelope commands are native control data interpreted from the provided ROM.
    for(unsigned guard=0;guard<12;++guard){
        uint8_t c=read(uint16_t(v.env+v.envpos));
        if(c<16){v.envstep=c;v.envcount=0;++v.envpos;}
        else if(c==0x10)return;
        else if(c==0x12||c==0x18){unsigned lim=c==0x18?unsigned(v.level)*2:v.level;if(v.remaining<lim&&v.level)--v.level;return;}
        else if(c==0x14){v.envpos=0;continue;}
        else if(c==0x16){if(++v.envcount<read(uint16_t(v.env+v.envpos+1)))return;v.envcount=0;if(v.envstep)--v.envstep;}
        else {fault_=true;v.active=false;v.level=0;return;}
        v.level=read(uint16_t(0xa347+(v.base|v.envstep)));return;
    }
    fault_=true;v.active=false;v.level=0;
}
void AudioSequencer::sequence(size_t slot){
    Voice& v=v_[slot];if(!v.active)return;
    for(unsigned guard=0;guard<4096;++guard){
        const uint8_t c=fetch(v);
        if(fault_){v.active=false;return;}
        if(c<=0x40){
            v.sounding=(c!=0x40);v.onset=v.sounding;
            v.remaining=v.duration?v.duration:1;
            if(v.sounding){
                if(v.ch==3){v.noise=c&0x8f;v.period=v.noise;}
                else if(c<60)v.period=word(uint16_t(0xa87f+2*c));
                else {fault_=true;v.active=false;return;}
            }else v.period=0;
            restart_envelope(v);
            return;
        }
        if(c<0xf0){v.duration=c-0x40;continue;}
        switch(c){
        case 0xf0: // A54F receives A5 from the indirect dispatch, so this slot stays claimed until master-group clear.
            v.ending=true;v.remaining=0;return;
        case 0xf1:ids_[3]=0;v.active=false;return;
        case 0xf2:{uint8_t e=fetch(v);v.env=word(uint16_t(0xa8f7+2*e));break;}
        case 0xf3:v.base=fetch(v)&0xf0;break;
        case 0xf4:v.ptr=word(v.ptr);break;
        case 0xf5:case 0xf6:case 0xf7:{
            unsigned n=c-0xf5;uint8_t lim=fetch(v);uint16_t p=word(v.ptr);
            bool equal=++v.repeat[n]==lim;
            if(equal)v.repeat[n]=0;
            bool jump=n==0?!equal:equal;
            v.ptr=jump?p:uint16_t(v.ptr+2);break;
        }
        case 0xf8:v.duty=(fetch(v)>>6)&3;break;
        case 0xf9:(void)fetch(v);break; // DAC write intentionally not emulated
        case 0xfa:ids_[0]=0;v.active=false;return;
        case 0xfb:ids_[1]=0;v.active=false;return;
        case 0xfc:ids_[2]=0;v.active=false;return;
        case 0xfd:marker_=true;break; // RAM06FF sticky presentation synchronization flag
        case 0xfe:{
            unsigned n=fetch(v)?1:0;uint32_t x=fetch(v),y=fetch(v),z=fetch(v);delta_[n]=x|(y<<8)|(z<<16);break;
        }
        case 0xff:{
            unsigned n=fetch(v)?1:0;uint32_t x=fetch(v),y=fetch(v);rate_[n]=(x<<8)|(y<<16);delta_[n]=0;break;
        }
        }
    }
    fault_=true;v.active=false;
}
void AudioSequencer::advance(size_t first,size_t last,unsigned clock){
    if(clock<2){
        rate_[clock]=(rate_[clock]+delta_[clock])&mask24;
        uint32_t p=phase_[clock]+rate_[clock];phase_[clock]=p&mask24;
        if(p<overflow24)return;
        ++ticks_[clock];
    }
    for(size_t i=first;i<last;++i){Voice& v=v_[i];if(v.active&&!v.ending&&(!v.remaining||!--v.remaining))sequence(i);}
}
void AudioSequencer::mix(bool paused){
    channel_={};
    std::array<bool,4> used{};
    for(unsigned i=0;i<9;++i){
        Voice& v=v_[i];if(paused&&i>=3)continue;
        if(!v.active||v.ch>=4||used[v.ch])continue;
        used[v.ch]=true;
        envelope(v);
        bool gate=v.sounding&&v.period;
        if(v.ch==2&&v.remaining<2){unsigned clock=i<3?0:1; if(i==3||i==4||phase_[clock]+rate_[clock]>=overflow24)gate=false;}
        channel_[v.ch]={true,gate,v.period,v.level,v.duty,uint8_t(i),v.onset,v.remaining};
        if(v.onset&&v.ch<2)waveform_phase_[v.ch]=0;
        v.onset=false;
    }
}
void AudioSequencer::tick(bool paused){
    if(!loaded())return;
    for(unsigned g=0;g<4;++g)if(!ids_[g])clear_group(g);
    if(ids_[0])advance(0,3,0);
    if(!paused){
        if(ids_[1])advance(3,4,2);
        if(ids_[2])advance(4,5,2);
        if(ids_[3])advance(5,9,1);
    }
    for(unsigned g=0;g<4;++g){bool a=false;for(unsigned i=group_first[g];i<group_last[g];++i)a|=v_[i].active;if(!a)ids_[g]=0;}
    mix(paused);
}
void AudioSequencer::render(float* mono,size_t count,unsigned sample_rate){
    if(!mono||!sample_rate)return;
    for(size_t n=0;n<count;++n){
        double p[4]={};
        for(unsigned ch=0;ch<4;++ch){
            const auto& v=channel_[ch];if(!v.active||!v.sounding)continue;
            if(ch==3){
                waveform_phase_[ch]+=cpu_hz/(double(noise_period[v.period&15])*sample_rate);
                while(waveform_phase_[ch]>=1){waveform_phase_[ch]-=1;unsigned shift=(v.period&128)?6:1;unsigned bit=(noise_lfsr_^(noise_lfsr_>>shift))&1;noise_lfsr_=uint16_t((noise_lfsr_>>1)|(bit<<14));}
                p[ch]=(noise_lfsr_&1)?0:v.volume;
            }else if(v.period>=8){
                double step=cpu_hz/(double(ch==2?32:16)*(v.period+1)*sample_rate);
                waveform_phase_[ch]+=step;waveform_phase_[ch]-=std::floor(waveform_phase_[ch]);
                if(ch==2){unsigned t=unsigned(waveform_phase_[ch]*32)&31;p[ch]=t<16?15-t:t-16;}
                else p[ch]=waveform_phase_[ch]<duty_cycle[v.duty&3]?v.volume:0;
            }

        }
        const double pulses=p[0]+p[1];
        const double pulse=pulses?95.88/(8128.0/pulses+100.0):0;
        const double tnd_input=p[2]/8227.0+p[3]/12241.0;
        const double tnd=tnd_input?159.79/(1.0/tnd_input+100.0):0;
        // Simple DC blocking, not a measured NES analog output filter.
        const double x=pulse+tnd,y=x-last_in_+0.995*last_out_;last_in_=x;last_out_=y;
        mono[n]=float(std::clamp(y*1.1,-1.0,1.0));
    }
}
}

