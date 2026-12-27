#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <memory>

namespace ki {
struct AudioVoiceView {
    bool active=false, sounding=false;
    uint16_t period=0;
    uint8_t volume=0, duty=0;
    uint8_t owner=0xff;
    bool onset=false;
    uint8_t remaining=0;
};
class AudioSequencer {
public:
    AudioSequencer();
    ~AudioSequencer();
    static constexpr double video_hz=60.0988;
    bool load_rom(const std::vector<uint8_t>& rom);
    bool play_music(uint8_t id);
    bool play_sfx(uint8_t group, uint8_t id);
    void stop();
    void tick(bool paused=false);
    // Mono, normalized floating-point. Call tick at video_hz, render samples between ticks.
    // The caller must serialize access, or use a single audio thread/queued requests.
    void render(float* mono, size_t count, unsigned sample_rate=48000);
    const std::array<AudioVoiceView,4>& channels() const { return channel_; }
    uint8_t music_id() const { return ids_[3]; }
    uint8_t sfx_id(unsigned group) const { return group<3?ids_[group]:0; }
    // FD sets a sticky marker; presentation explicitly consumes/clears it, as in original $06FF.
    bool music_marker() const { return marker_; }
    bool consume_music_marker() { bool value=marker_;marker_=false;return value; }
    void clear_music_marker() { marker_=false; }
    bool loaded() const { return bank_.size()==8192; }
    bool faulted() const { return fault_; }
    uint64_t music_ticks() const { return ticks_[1]; }
private:
    struct Voice {
        uint16_t ptr=0, env=0, period=0;
        uint8_t ch=0, base=0,duty=0,level=0,noise=0;
        uint8_t duration=1, remaining=0, envpos=0, envstep=0, envcount=0;
        bool active=false, sounding=false, onset=false, ending=false;
        std::array<uint8_t,3> repeat{};
    };
    std::vector<uint8_t> bank_;
    std::array<Voice,9> v_{};
    std::array<uint8_t,4> ids_{};
    std::array<uint32_t,2> rate_{}, phase_{}, delta_{};
    std::array<uint64_t,2> ticks_{};
    std::array<AudioVoiceView,4> channel_{};
    std::array<double,4> waveform_phase_{};
    uint16_t noise_lfsr_=1;
    double last_in_=0,last_out_=0;
    bool fault_=false, marker_=false;
    uint8_t read(uint16_t a);
    uint16_t word(uint16_t a);
    uint8_t fetch(Voice& v);
    void load_voice(size_t slot,uint16_t a);
    void clear_group(unsigned g);
    void restart_envelope(Voice& v);
    void envelope(Voice& v);
    void sequence(size_t slot);
    void advance(size_t first,size_t last,unsigned clock);
    void mix(bool paused);
};
}

