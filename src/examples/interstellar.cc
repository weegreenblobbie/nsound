#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <Nsound/NsoundAll.h>
#include "run_from_examples_dir.h"


using namespace Nsound;
using std::cout;

// The 88 white keys on a piano:
//     https://en.wikipedia.org/wiki/Piano_key_frequencies

const auto tune = 1.00;

const auto F1 =  43.65353 * tune;
const auto G1 =  48.99943 * tune;
const auto A1 =  55.00000 * tune;
const auto D2 =  73.41619 * tune;
const auto F2 =  87.30706 * tune;
const auto G2 =  97.99886 * tune;
const auto A2 = 110.0000  * tune;
const auto B2 = 123.4708  * tune;
const auto C3 = 130.8128  * tune;
const auto D3 = 146.8324  * tune;
const auto E3 = 164.8138  * tune;
const auto F3 = 174.6141  * tune;
const auto G3 = 195.9977  * tune;
const auto A3 = 220.0000  * tune;
const auto B3 = 246.9417  * tune;
const auto C4 = 261.6256  * tune;
const auto D4 = 293.6648  * tune;
const auto E4 = 329.6276  * tune;
const auto F4 = 349.2282  * tune;
const auto G4 = 391.9954  * tune;
const auto A4 = 440.0000  * tune;
const auto B4 = 493.8833  * tune;
const auto C5 = 523.2511  * tune;
const auto D5 = 587.3295  * tune;
const auto E5 = 659.2551  * tune;
const auto F5 = 698.4565  * tune;
const auto G5 = 783.9909  * tune;
const auto A5 = 880.0000  * tune;
const auto B5 = 987.7666  * tune;
const auto C6 = 1046.502  * tune;
const auto D6 = 1174.659  * tune;
const auto E6 = 1318.510  * tune;
const auto F6 = 1396.913  * tune;
const auto G6 = 1567.982  * tune;
const auto A6 = 1760.000  * tune;
const auto B6 = 1975.533  * tune;
const auto C7 = 2093.005  * tune;
const auto D7 = 2349.318  * tune;
const auto E7 = 2637.020  * tune;


struct Asdr
{
    float64 _attack;
    float64 _delay;
    float64 _sustain_amp;
    float64 _release;
    bool    _bypass = false;    //!< leaves the sound as it is
};

AudioStream operator*(const AudioStream & lhs, const Asdr & rhs)
{
    if (rhs._bypass) return lhs;

    auto gen = Generator(lhs.getSampleRate());
    auto duration = lhs.getDuration();
    auto att_dur = duration * rhs._attack;
    auto del_dur = duration * rhs._delay;
    auto rel_dur = duration * rhs._release;
    auto sus_dur = std::max(duration - att_dur - del_dur - rel_dur, 0.001);

    auto env = gen.drawLine(att_dur, 0.0, 1.0)
            << gen.drawLine(del_dur, 1.0, rhs._sustain_amp)
            << gen.drawLine(sus_dur, rhs._sustain_amp, rhs._sustain_amp)
            << gen.drawLine(rel_dur, rhs._sustain_amp, 0.0);

    while(lhs.getLength() > env.getLength())
    {
        env << 0.0;
    }

    return lhs * env;
}
AudioStream operator*(const Asdr & lhs, const AudioStream & rhs){return rhs * lhs;}


void play_n(AudioStream & out, float64 time, const AudioStream & in1)
{
    out.add(in1, time);
}

void play_n(AudioStream & out, float64 time, const AudioStream & in1, const AudioStream & in2)
{
    out.add(in1, time);
    out.add(in2, time);
}

void play_n(AudioStream & out, float64 time, const AudioStream & in1, const AudioStream & in2, const AudioStream & in3)
{
    out.add(in1, time);
    out.add(in2, time);
    out.add(in3, time);
}

void play_n(AudioStream & out, float64 time, const AudioStream & in1, const AudioStream & in2, const AudioStream & in3, const AudioStream & in4)
{
    out.add(in1, time);
    out.add(in2, time);
    out.add(in3, time);
    out.add(in4, time);
}


//! n values evenly spaced from start to stop.
std::vector<float64> linspace(float64 start, float64 stop, std::size_t n)
{
    std::vector<float64> values;

    for (std::size_t i = 0; i < n; ++i)
    {
        values.push_back(start + (stop - start) * i / (n - 1.0));
    }

    return values;
}


inline bool file_exists(const std::string & name)
{
    std::ifstream fin(name.c_str());
    return fin.good();
}


int main(int argc, char ** argv)
{
    const bool use_cello = argc == 2 && std::string(argv[1]) == "--cello";

    if (argc > 1 && !use_cello)
    {
        cout << "usage: interstellar [--cello]\n";
        return 1;
    }

    run_from_examples_dir();

    // The rendered notes are kept here for the next run.
    std::filesystem::create_directories("cache");

    cout << "Constructing instruments and filters ..."; fflush(stdout);
    const auto sr = 44100.0;

    auto out = AudioStream(sr, 2);
    auto gen = Generator(sr);
    auto po = OrganPipe(sr);
    auto cello = Cello(sr);
    auto filter = FilterLowPassIIR(sr, 5, 5000.0, 0.05);
    auto reverb = ReverberationRoom(sr, 0.10, 0.5, 0.50, 5000.0, 0.10);

    Tic();

    cout << "\nRendering notes ..."; fflush(stdout);

    // Interstellar Main Theme Arranged by Patrik Pietschmann.
    //     https://www.youtube.com/watch?v=4y33h81phKU
    //
    // Quarter notes are ~100 BPM.
    //
    const auto _quarter = 60.0 / 98.0;
    const auto _eighth = _quarter / 2.0;
    const auto _sixth  = _eighth / 2.0;

    // Actual note durations.
    const auto sixth = _sixth ; //- 0.005;
    const auto eighth = _eighth - 0.05;
    const auto quarter = _quarter - 0.1;
    const auto half = 2 * _quarter - 0.1;
    const auto half_dot = 3 * _quarter - 0.1;
    const auto half_dot_2 = 6 * _quarter - 0.1;

    auto env_s   = Asdr{0.10, 0.25, 0.80, 0.25};
    auto env_e   = Asdr{0.10, 0.25, 0.80, 0.25};
    auto env     = Asdr{0.10, 0.25, 0.80, 0.25};
    auto env_h   = Asdr{0.08, 0.15, 0.80, 0.15};
    auto env_hd  = Asdr{0.04, 0.10, 0.80, 0.10};
    auto env_2hd = Asdr{0.02, 0.05, 0.80, 0.05};

    // The cello's notes have their own attack and release.
    for (auto * e : {&env_s, &env_e, &env, &env_h, &env_hd, &env_2hd})
    {
        e->_bypass = use_cello;
    }

    // A cello note held for duration, then ringing out into the next ones.
    auto cello_play = [&cello, sr](float64 duration, float64 frequency)
    {
        cello.reset();
        cello.noteOn(frequency);

        Buffer sound = cello.generate(static_cast<uint32>(duration * sr));

        cello.noteOff();

        while (!cello.isSilent()) sound << cello.generate(1024);

        // Half to each side, as the organ in the middle.
        auto stereo = AudioStream(sr, 2);
        stereo[0] = 0.5 * sound;
        stereo[1] = 0.5 * sound;

        return stereo;
    };

    auto cached_play = [&](float64 duration, float64 frequency)
    {
        // Quick to render, so not kept.
        if (use_cello) return cello_play(duration, frequency);

        std::stringstream ss;
        ss << "cache/organ-" << static_cast<int>(duration * 1'000)
           << "-" << static_cast<int>(frequency) << ".wav";

        const auto cached_name = ss.str();

        if (file_exists(cached_name))
        {
            return 2.0 * AudioStream(cached_name);
        }

        const auto out = po.play(duration, frequency);

        (0.5 * out) >> cached_name.c_str();

        return out;
    };

    const auto a2_s = cached_play(sixth, A2) * env_s;
    const auto a3_s = cached_play(sixth, A3) * env_s;
    const auto a4_s = cached_play(sixth, A4) * env_s;
    const auto a5_s = cached_play(sixth, A5) * env_s;
    const auto a6_s = cached_play(sixth, A6) * env_s;
    const auto b2_s = cached_play(sixth, B2) * env_s;
    const auto b3_s = cached_play(sixth, B3) * env_s;
    const auto b4_s = cached_play(sixth, B4) * env_s;
    const auto b5_s = cached_play(sixth, B5) * env_s;
    const auto b6_s = cached_play(sixth, B6) * env_s;
    const auto c3_s = cached_play(sixth, C3) * env_s;
    const auto c4_s = cached_play(sixth, C4) * env_s;
    const auto c5_s = cached_play(sixth, C5) * env_s;
    const auto c6_s = cached_play(sixth, C6) * env_s;
    const auto c7_s = cached_play(sixth, C7) * env_s;
    const auto d2_s = cached_play(sixth, D2) * env_s;
    const auto d3_s = cached_play(sixth, D3) * env_s;
    const auto d4_s = cached_play(sixth, D4) * env_s;
    const auto d5_s = cached_play(sixth, D5) * env_s;
    const auto d6_s = cached_play(sixth, D6) * env_s;
    const auto d7_s = cached_play(sixth, D7) * env_s;
    const auto e3_s = cached_play(sixth, E3) * env_s;
    const auto e4_s = cached_play(sixth, E4) * env_s;
    const auto e5_s = cached_play(sixth, E5) * env_s;
    const auto e6_s = cached_play(sixth, E6) * env_s;
    const auto e7_s = cached_play(sixth, E7) * env_s;
    const auto f2_s = cached_play(sixth, F2) * env_s;
    const auto f3_s = cached_play(sixth, F3) * env_s;
    const auto f4_s = cached_play(sixth, F4) * env_s;
    const auto f5_s = cached_play(sixth, F5) * env_s;
    const auto f6_s = cached_play(sixth, F6) * env_s;
    const auto g2_s = cached_play(sixth, G2) * env_s;
    const auto g3_s = cached_play(sixth, G3) * env_s;
    const auto g4_s = cached_play(sixth, G4) * env_s;
    const auto g5_s = cached_play(sixth, G5) * env_s;
    const auto g6_s = cached_play(sixth, G6) * env_s;

    const auto a4_e = cached_play(eighth, A4) * env_e;
    const auto a5_e = cached_play(eighth, A5) * env_e;
    const auto b4_e = cached_play(eighth, B4) * env_e;
    const auto b5_e = cached_play(eighth, B5) * env_e;
    const auto c4_e = cached_play(eighth, C4) * env_e;
    const auto c5_e = cached_play(eighth, C5) * env_e;
    const auto c6_e = cached_play(eighth, C6) * env_e;
    const auto d4_e = cached_play(eighth, D4) * env_e;
    const auto d5_e = cached_play(eighth, D5) * env_e;
    const auto d6_e = cached_play(eighth, D6) * env_e;
    const auto e4_e = cached_play(eighth, E4) * env_e;
    const auto e5_e = cached_play(eighth, E5) * env_e;
    const auto e6_e = cached_play(eighth, E6) * env_e;
    const auto f4_e = cached_play(eighth, F4) * env_e;
    const auto f5_e = cached_play(eighth, F5) * env_e;
    const auto f6_e = cached_play(eighth, F6) * env_e;
    const auto g4_e = cached_play(eighth, G4) * env_e;
    const auto g5_e = cached_play(eighth, G5) * env_e;
    const auto g6_e = cached_play(eighth, G6) * env_e;

    const auto a1 = cached_play(quarter, A1) * env;
    const auto a2 = cached_play(quarter, A2) * env;
    const auto a3 = cached_play(quarter, A3) * env;
    const auto a4 = cached_play(quarter, A4) * env;
    const auto a5 = cached_play(quarter, A5) * env;
    const auto b3 = cached_play(quarter, B3) * env;
    const auto b4 = cached_play(quarter, B4) * env;
    const auto b5 = cached_play(quarter, B5) * env;
    const auto c3 = cached_play(quarter, C3) * env;
    const auto c4 = cached_play(quarter, C4) * env;
    const auto c5 = cached_play(quarter, C5) * env;
    const auto c6 = cached_play(quarter, C6) * env;
    const auto d4 = cached_play(quarter, D4) * env;
    const auto d5 = cached_play(quarter, D5) * env;
    const auto d6 = cached_play(quarter, D6) * env;
    const auto e4 = cached_play(quarter, E4) * env;
    const auto e5 = cached_play(quarter, E5) * env;
    const auto e6 = cached_play(quarter, E6) * env;
    const auto f1 = cached_play(quarter, F1) * env;
    const auto f2 = cached_play(quarter, F2) * env;
    const auto f4 = cached_play(quarter, F4) * env;
    const auto f5 = cached_play(quarter, F5) * env;
    const auto g1 = cached_play(quarter, G1) * env;
    const auto g2 = cached_play(quarter, G2) * env;
    const auto g4 = cached_play(quarter, G4) * env;
    const auto g5 = cached_play(quarter, G5) * env;

    const auto a3_h = cached_play(half, A3) * env_h;
    const auto a4_h = cached_play(half, A4) * env_h;
    const auto e4_h = cached_play(half, E4) * env_h;

    const auto a3_hd = cached_play(half_dot, A3) * env_hd;
    const auto a4_hd = cached_play(half_dot, A4) * env_hd;
    const auto c3_hd = cached_play(half_dot, C3) * env_hd;
    const auto c4_hd = cached_play(half_dot, C4) * env_hd;
    const auto c5_hd = cached_play(half_dot, C5) * env_hd;
    const auto d3_hd = cached_play(half_dot, D3) * env_hd;
    const auto d4_hd = cached_play(half_dot, D4) * env_hd;
    const auto d5_hd = cached_play(half_dot, D5) * env_hd;
    const auto e4_hd = cached_play(half_dot, E4) * env_hd;
    const auto e5_hd = cached_play(half_dot, E5) * env_hd;
    const auto e6_hd = cached_play(half_dot, E6) * env_hd;
    const auto e7_hd = cached_play(half_dot, E7) * env_hd;
    const auto f3_hd = cached_play(half_dot, F3) * env_hd;
    const auto f4_hd = cached_play(half_dot, F4) * env_hd;
    const auto g3_hd = cached_play(half_dot, G3) * env_hd;
    const auto g4_hd = cached_play(half_dot, G4) * env_hd;

    const auto a2_2hd = cached_play(half_dot_2, A2) * env_2hd;
    const auto a3_2hd = cached_play(half_dot_2, A3) * env_2hd;
    const auto b3_2hd = cached_play(half_dot_2, B3) * env_2hd;
    const auto b4_2hd = cached_play(half_dot_2, B4) * env_2hd;
    const auto f2_2hd = cached_play(half_dot_2, F2) * env_2hd;
    const auto f3_2hd = cached_play(half_dot_2, F3) * env_2hd;
    const auto g2_2hd = cached_play(half_dot_2, G2) * env_2hd;
    const auto g3_2hd = cached_play(half_dot_2, G3) * env_2hd;

    // Utility to compute the time at the measure and quarter note given.
    auto move_to = [&](float64 measure, float64 qnote = 1.0, float64 enote = 1.0, float64 snote = 1.0)
    {
        static auto m = -1.0;
        if (std::abs(measure - m) > 0.5)
        {
            m = measure;
            cout << measure << " ";
            fflush(stdout);
        }
        return 3.0 * _quarter * (measure - 1.0) + _quarter * (qnote - 1.0) + _eighth * (enote - 1.0) + _sixth * (snote - 1.0);
    };

    auto play = [&](float64 time, const auto&... args)
    {
        play_n(out, time, args...);
    };

    cout << "\nRendering measures ..."; fflush(stdout);

//~#define ORGAN_TEST
#ifdef ORGAN_TEST
    //-------------------------------------------------------------------------
    // Testing C scales on the organ.
    {
//~        {
//~            auto f1 = po.play(quarter, F1) * env;
//~            auto f4 = po.play(quarter, F4) * env;
//~        }

        play(move_to(1, 1), c5, c4);
        play(move_to(1, 2), d5, d4);
        play(move_to(1, 3), e5, e4);
        play(move_to(2, 1), f5, f4);
        play(move_to(2, 2), g5, g4);
        play(move_to(2, 3), a5, a4);
        play(move_to(3, 1), b5, b4);
        play(move_to(3, 2), c6, c5);
        play(move_to(3, 3), d6, d5);


        play(move_to(4, 1, 1), c5_e, c4_e);
        play(move_to(4, 1, 2), d5_e, d4_e);
        play(move_to(4, 1, 3), e5_e, e4_e);
        play(move_to(4, 1, 4), f5_e, f4_e);
        play(move_to(4, 1, 5), g5_e, g4_e);
        play(move_to(4, 1, 6), a5_e, a4_e);
        play(move_to(5, 1, 1), b5_e, b4_e);
        play(move_to(5, 1, 2), c6_e, c5_e);
        play(move_to(5, 1, 3), d6_e, d5_e);
        play(move_to(5, 1, 4), e6_e, e5_e);
        play(move_to(5, 1, 5), f6_e, f5_e);
        play(move_to(5, 1, 6), g6_e, g5_e);



        play(move_to(6, 1, 1,  1), c5_s, c4_s);
        play(move_to(6, 1, 1,  2), d5_s, d4_s);
        play(move_to(6, 1, 1,  3), e5_s, e4_s);
        play(move_to(6, 1, 1,  4), f5_s, f4_s);
        play(move_to(6, 1, 1,  5), g5_s, g4_s);
        play(move_to(6, 1, 1,  6), a5_s, a4_s);
        play(move_to(6, 1, 1,  7), b5_s, b4_s);
        play(move_to(6, 1, 1,  8), c6_s, c5_s);
        play(move_to(6, 1, 1,  9), d6_s, d5_s);
        play(move_to(6, 1, 1, 10), e6_s, e5_s);
        play(move_to(6, 1, 1, 11), f6_s, f5_s);
        play(move_to(6, 1, 1, 12), g6_s, g5_s);

    }
#endif
#ifndef ORGAN_TEST


    // The first 12 E4's are marked with <, start soft and increase volume.
    auto v = linspace(0.1, 1.0, 12);
    for (std::size_t i = 0; i < 12; ++i) play(move_to(1, i + 1.0), e4 * v[i]);

    play(move_to(5, 1), a4_hd, a3_hd, e4);
    play(move_to(5, 2), e4);
    play(move_to(5, 3), e4);

    play(move_to(6, 1), b4_2hd, b3_2hd, e4);
    play(move_to(6, 2), e4);
    play(move_to(6, 3), e4);

    play(move_to(7, 1), e4);
    play(move_to(7, 2), e4);
    play(move_to(7, 3), e4);

    play(move_to(8, 1), a4, e4, a3);
    play(move_to(8, 2), b4, e4, b3);
    play(move_to(8, 3), c5, e4, c4);

    play(move_to(9, 1), b4, e4, b3);
    play(move_to(9, 2), a4, e4, a3);
    play(move_to(9, 3), b4, e4, b3);

    play(move_to(10, 1), c5_hd, e4, c4_hd);
    play(move_to(10, 2), e4);
    play(move_to(10, 3), e4);

    play(move_to(11, 1), b4_2hd, e4, b3_2hd);
    play(move_to(11, 2), e4);
    play(move_to(11, 3), e4);

    play(move_to(12, 1), e4);
    play(move_to(12, 2), e4);
    play(move_to(12, 3), e4);

    play(move_to(13, 1), a4_h, e4, a3_h);
    play(move_to(13, 2), e4);
    play(move_to(13, 3), e5, e4);

    play(move_to(14, 1), c5_hd, e4, c4_hd);
    play(move_to(14, 2), e4);
    play(move_to(14, 3), e4);

    play(move_to(15, 1), b4_2hd, e4, b3_2hd);
    play(move_to(15, 2), e4);
    play(move_to(15, 3), e4);

    play(move_to(16, 1), e4);
    play(move_to(16, 2), e4);
    play(move_to(16, 3), e4);

    play(move_to(17, 1), a4, e4, a3_h);
    play(move_to(17, 2), e5, e4);
    play(move_to(17, 3), c5, e4, c4);

    play(move_to(18, 1), b4, e4, b3);
    play(move_to(18, 2), a4, e4, a3);
    play(move_to(18, 3), b4, e4, b3);

    play(move_to(19, 1), c5_hd, e4, c4_hd);
    play(move_to(19, 2), e4);
    play(move_to(19, 3), e4);

    play(move_to(20, 1), b4_2hd, e4, b3_2hd);
    play(move_to(20, 2), e4);
    play(move_to(20, 3), e4);

    play(move_to(21, 1), e4);
    play(move_to(21, 2), e4);
    play(move_to(21, 3), e4);

    play(move_to(22, 1), a4, e4, a3_h);
    play(move_to(22, 2), e5, e4);
    play(move_to(22, 3), c5, e4, c4);

    play(move_to(23, 1), b4, e4, b3);
    play(move_to(23, 2), a4, e4, a3);
    play(move_to(23, 3), b4, e4, b3);

    play(move_to(24, 1), c5_hd, e4, c4_hd);
    play(move_to(24, 2), e4);
    play(move_to(24, 3), e4);

    play(move_to(25, 1), d5_hd, e4, d4_hd);
    play(move_to(25, 2), e4);
    play(move_to(25, 3), e4);

    play(move_to(26, 1), e5_hd, e4);
    play(move_to(26, 2), e4);
    play(move_to(26, 3), e4);

    play(move_to(27, 1, 1), a4_e, e4, a3_hd);
    play(move_to(27, 1, 2), b4_e);
    play(move_to(27, 1, 3), c5_e, e4);
    play(move_to(27, 1, 4), b4_e);
    play(move_to(27, 1, 5), a4_e, e4);
    play(move_to(27, 1, 6), c5_e);

    play(move_to(28, 1, 1), b4_e, e4, b3_2hd);
    play(move_to(28, 1, 2), a4_e);
    play(move_to(28, 1, 3), g4_e, e4);
    play(move_to(28, 1, 4), a4_e);
    play(move_to(28, 1, 5), b4_e, e4);
    play(move_to(28, 1, 6), g4_e);

    play(move_to(29, 1, 1), b4_e, e4);
    play(move_to(29, 1, 2), a4_e);
    play(move_to(29, 1, 3), g4_e, e4);
    play(move_to(29, 1, 4), a4_e);
    play(move_to(29, 1, 5), b4_e, e4);
    play(move_to(29, 1, 6), g4_e);

    play(move_to(30, 1, 1), a4_e, e4, a3);
    play(move_to(30, 1, 2), c5_e);
    play(move_to(30, 1, 3), b4_e, e4, b3);
    play(move_to(30, 1, 4), d5_e);
    play(move_to(30, 1, 5), c5_e, e4, c4);
    play(move_to(30, 1, 6), a4_e);

    play(move_to(31, 1, 1), b4_e, e4, b3);
    play(move_to(31, 1, 2), g4_e);
    play(move_to(31, 1, 3), a4_e, e4, a3);
    play(move_to(31, 1, 4), c5_e);
    play(move_to(31, 1, 5), b4_e, e4, b3);
    play(move_to(31, 1, 6), d5_e);

    play(move_to(32, 1, 1), c5_e, e4, c4_hd);
    play(move_to(32, 1, 2), d5_e);
    play(move_to(32, 1, 3), c5_e, e4);
    play(move_to(32, 1, 4), b4_e);
    play(move_to(32, 1, 5), a4_e, e4);
    play(move_to(32, 1, 6), c5_e);

    play(move_to(33, 1, 1), b4_e, e4, b3_2hd);
    play(move_to(33, 1, 2), a4_e);
    play(move_to(33, 1, 3), g4_e, e4);
    play(move_to(33, 1, 4), a4_e);
    play(move_to(33, 1, 5), b4_e, e4);
    play(move_to(33, 1, 6), g4_e);

    play(move_to(34, 1, 1), b4_e, e4);
    play(move_to(34, 1, 2), a4_e);
    play(move_to(34, 1, 3), g4_e, e4);
    play(move_to(34, 1, 4), e5_e);
    play(move_to(34, 1, 5), b4_e, e4);
    play(move_to(34, 1, 6), g4_e);

    play(move_to(35, 1, 1,  1), a4_s, a3_hd);
    play(move_to(35, 1, 1,  2), e4_s);
    play(move_to(35, 1, 1,  3), b4_s);
    play(move_to(35, 1, 1,  4), e4_s);
    play(move_to(35, 1, 1,  5), c5_s);
    play(move_to(35, 1, 1,  6), e4_s);
    play(move_to(35, 1, 1,  7), b4_s);
    play(move_to(35, 1, 1,  8), e4_s);
    play(move_to(35, 1, 1,  9), a4_s);
    play(move_to(35, 1, 1, 10), e4_s);
    play(move_to(35, 1, 1, 11), c5_s);
    play(move_to(35, 1, 1, 12), e4_s);

    play(move_to(36, 1, 1,  1), b4_s, b3_2hd);
    play(move_to(36, 1, 1,  2), e4_s);
    play(move_to(36, 1, 1,  3), a4_s);
    play(move_to(36, 1, 1,  4), e4_s);
    play(move_to(36, 1, 1,  5), g4_s);
    play(move_to(36, 1, 1,  6), e4_s);
    play(move_to(36, 1, 1,  7), a4_s);
    play(move_to(36, 1, 1,  8), e4_s);
    play(move_to(36, 1, 1,  9), b4_s);
    play(move_to(36, 1, 1, 10), e4_s);
    play(move_to(36, 1, 1, 11), g4_s);
    play(move_to(36, 1, 1, 12), e4_s);

    play(move_to(37, 1, 1,  1), b4_s);
    play(move_to(37, 1, 1,  2), e4_s);
    play(move_to(37, 1, 1,  3), a4_s);
    play(move_to(37, 1, 1,  4), e4_s);
    play(move_to(37, 1, 1,  5), g4_s);
    play(move_to(37, 1, 1,  6), e4_s);
    play(move_to(37, 1, 1,  7), e5_s);
    play(move_to(37, 1, 1,  8), e4_s);
    play(move_to(37, 1, 1,  9), b4_s);
    play(move_to(37, 1, 1, 10), e4_s);
    play(move_to(37, 1, 1, 11), g4_s);
    play(move_to(37, 1, 1, 12), e4_s);

    play(move_to(38, 1, 1,  1), a4_s, a3);
    play(move_to(38, 1, 1,  2), e4_s);
    play(move_to(38, 1, 1,  3), c5_s);
    play(move_to(38, 1, 1,  4), e4_s);
    play(move_to(38, 1, 1,  5), b4_s, b3);
    play(move_to(38, 1, 1,  6), e4_s);
    play(move_to(38, 1, 1,  7), d5_s);
    play(move_to(38, 1, 1,  8), e4_s);
    play(move_to(38, 1, 1,  9), c5_s, c4);
    play(move_to(38, 1, 1, 10), e4_s);
    play(move_to(38, 1, 1, 11), a4_s);
    play(move_to(38, 1, 1, 12), e4_s);

    play(move_to(39, 1, 1,  1), b4_s, b3);
    play(move_to(39, 1, 1,  2), e4_s);
    play(move_to(39, 1, 1,  3), g4_s);
    play(move_to(39, 1, 1,  4), e4_s);
    play(move_to(39, 1, 1,  5), a4_s, a3);
    play(move_to(39, 1, 1,  6), e4_s);
    play(move_to(39, 1, 1,  7), c5_s);
    play(move_to(39, 1, 1,  8), e4_s);
    play(move_to(39, 1, 1,  9), b4_s, b3);
    play(move_to(39, 1, 1, 10), e4_s);
    play(move_to(39, 1, 1, 11), d5_s);
    play(move_to(39, 1, 1, 12), e4_s);

    play(move_to(40, 1, 1,  1), c5_s, c4_hd);
    play(move_to(40, 1, 1,  2), e4_s);
    play(move_to(40, 1, 1,  3), d5_s);
    play(move_to(40, 1, 1,  4), e4_s);
    play(move_to(40, 1, 1,  5), c5_s);
    play(move_to(40, 1, 1,  6), e4_s);
    play(move_to(40, 1, 1,  7), b4_s);
    play(move_to(40, 1, 1,  8), e4_s);
    play(move_to(40, 1, 1,  9), a4_s);
    play(move_to(40, 1, 1, 10), e4_s);
    play(move_to(40, 1, 1, 11), c5_s);
    play(move_to(40, 1, 1, 12), e4_s);

    play(move_to(41, 1, 1,  1), b4_s, b3_2hd);
    play(move_to(41, 1, 1,  2), e4_s);
    play(move_to(41, 1, 1,  3), a4_s);
    play(move_to(41, 1, 1,  4), e4_s);
    play(move_to(41, 1, 1,  5), g4_s);
    play(move_to(41, 1, 1,  6), e4_s);
    play(move_to(41, 1, 1,  7), a4_s);
    play(move_to(41, 1, 1,  8), e4_s);
    play(move_to(41, 1, 1,  9), b4_s);
    play(move_to(41, 1, 1, 10), e4_s);
    play(move_to(41, 1, 1, 11), g4_s);
    play(move_to(41, 1, 1, 12), e4_s);

    play(move_to(42, 1, 1,  1), b4_s);
    play(move_to(42, 1, 1,  2), e4_s);
    play(move_to(42, 1, 1,  3), a4_s);
    play(move_to(42, 1, 1,  4), e4_s);
    play(move_to(42, 1, 1,  5), g4_s);
    play(move_to(42, 1, 1,  6), e4_s);
    play(move_to(42, 1, 1,  7), e5_s);
    play(move_to(42, 1, 1,  8), e4_s);
    play(move_to(42, 1, 1,  9), b4_s);
    play(move_to(42, 1, 1, 10), e4_s);
    play(move_to(42, 1, 1, 11), g4_s);
    play(move_to(42, 1, 1, 12), e4_s);

    play(move_to(43, 1, 1,  1), a4_s, a3_h);
    play(move_to(43, 1, 1,  2), e4_s);
    play(move_to(43, 1, 1,  3), b4_s);
    play(move_to(43, 1, 1,  4), e4_s);
    play(move_to(43, 1, 1,  5), c5_s);
    play(move_to(43, 1, 1,  6), e4_s);
    play(move_to(43, 1, 1,  7), b4_s);
    play(move_to(43, 1, 1,  8), e4_s);
    play(move_to(43, 1, 1,  9), e5_s, e4_s);
    play(move_to(43, 1, 1, 10), e4_s);
    play(move_to(43, 1, 1, 11), b4_s);
    play(move_to(43, 1, 1, 12), e4_s);

    play(move_to(44, 1, 1,  1), c5_s, c4_hd);
    play(move_to(44, 1, 1,  2), e4_s);
    play(move_to(44, 1, 1,  3), d5_s);
    play(move_to(44, 1, 1,  4), e4_s);
    play(move_to(44, 1, 1,  5), c5_s);
    play(move_to(44, 1, 1,  6), e4_s);
    play(move_to(44, 1, 1,  7), b4_s);
    play(move_to(44, 1, 1,  8), e4_s);
    play(move_to(44, 1, 1,  9), a4_s);
    play(move_to(44, 1, 1, 10), e4_s);
    play(move_to(44, 1, 1, 11), c5_s);
    play(move_to(44, 1, 1, 12), e4_s);

    play(move_to(45, 1, 1,  1), b4_s, b3_2hd);
    play(move_to(45, 1, 1,  2), e4_s);
    play(move_to(45, 1, 1,  3), a4_s);
    play(move_to(45, 1, 1,  4), e4_s);
    play(move_to(45, 1, 1,  5), g4_s);
    play(move_to(45, 1, 1,  6), e4_s);
    play(move_to(45, 1, 1,  7), a4_s);
    play(move_to(45, 1, 1,  8), e4_s);
    play(move_to(45, 1, 1,  9), b4_s);
    play(move_to(45, 1, 1, 10), e4_s);
    play(move_to(45, 1, 1, 11), g4_s);
    play(move_to(45, 1, 1, 12), e4_s);

    play(move_to(46, 1, 1,  1), b4_s);
    play(move_to(46, 1, 1,  2), e4_s);
    play(move_to(46, 1, 1,  3), a4_s);
    play(move_to(46, 1, 1,  4), e4_s);
    play(move_to(46, 1, 1,  5), g4_s);
    play(move_to(46, 1, 1,  6), e4_s);
    play(move_to(46, 1, 1,  7), e5_s);
    play(move_to(46, 1, 1,  8), e4_s);
    play(move_to(46, 1, 1,  9), b4_s);
    play(move_to(46, 1, 1, 10), e4_s);
    play(move_to(46, 1, 1, 11), g4_s);
    play(move_to(46, 1, 1, 12), e4_s);

    play(move_to(47, 1, 1,  1), a4_s, a3);
    play(move_to(47, 1, 1,  2), e4_s);
    play(move_to(47, 1, 1,  3), c5_s);
    play(move_to(47, 1, 1,  4), e4_s);
    play(move_to(47, 1, 1,  5), e5_s, e4_s);
    play(move_to(47, 1, 1,  6), e4_s);
    play(move_to(47, 1, 1,  7), b4_s);
    play(move_to(47, 1, 1,  8), e4_s);
    play(move_to(47, 1, 1,  9), c5_s, c4);
    play(move_to(47, 1, 1, 10), e4_s);
    play(move_to(47, 1, 1, 11), a4_s);
    play(move_to(47, 1, 1, 12), e4_s);

    play(move_to(48, 1, 1,  1), b4_s, b3);
    play(move_to(48, 1, 1,  2), e4_s);
    play(move_to(48, 1, 1,  3), g4_s);
    play(move_to(48, 1, 1,  4), e4_s);
    play(move_to(48, 1, 1,  5), a4_s, a3);
    play(move_to(48, 1, 1,  6), e4_s);
    play(move_to(48, 1, 1,  7), c5_s);
    play(move_to(48, 1, 1,  8), e4_s);
    play(move_to(48, 1, 1,  9), b4_s, b3);
    play(move_to(48, 1, 1, 10), e4_s);
    play(move_to(48, 1, 1, 11), d5_s);
    play(move_to(48, 1, 1, 12), e4_s);

    play(move_to(49, 1, 1,  1), c5_s, c4_hd);
    play(move_to(49, 1, 1,  2), e4_s);
    play(move_to(49, 1, 1,  3), b4_s);
    play(move_to(49, 1, 1,  4), e4_s);
    play(move_to(49, 1, 1,  5), a4_s);
    play(move_to(49, 1, 1,  6), e4_s);
    play(move_to(49, 1, 1,  7), b4_s);
    play(move_to(49, 1, 1,  8), e4_s);
    play(move_to(49, 1, 1,  9), c5_s);
    play(move_to(49, 1, 1, 10), e4_s);
    play(move_to(49, 1, 1, 11), a4_s);
    play(move_to(49, 1, 1, 12), e4_s);

    play(move_to(50, 1, 1,  1), b4_s, b3_2hd);
    play(move_to(50, 1, 1,  2), e4_s);
    play(move_to(50, 1, 1,  3), a4_s);
    play(move_to(50, 1, 1,  4), e4_s);
    play(move_to(50, 1, 1,  5), g4_s);
    play(move_to(50, 1, 1,  6), e4_s);
    play(move_to(50, 1, 1,  7), a4_s);
    play(move_to(50, 1, 1,  8), e4_s);
    play(move_to(50, 1, 1,  9), b4_s);
    play(move_to(50, 1, 1, 10), e4_s);
    play(move_to(50, 1, 1, 11), g4_s);
    play(move_to(50, 1, 1, 12), e4_s);

    play(move_to(51, 1, 1,  1), b4_s);
    play(move_to(51, 1, 1,  2), e4_s);
    play(move_to(51, 1, 1,  3), a4_s);
    play(move_to(51, 1, 1,  4), e4_s);
    play(move_to(51, 1, 1,  5), g4_s);
    play(move_to(51, 1, 1,  6), e4_s);
    play(move_to(51, 1, 1,  7), e5_s);
    play(move_to(51, 1, 1,  8), e4_s);
    play(move_to(51, 1, 1,  9), b4_s);
    play(move_to(51, 1, 1, 10), e4_s);
    play(move_to(51, 1, 1, 11), g4_s);
    play(move_to(51, 1, 1, 12), e4_s);

    play(move_to(52, 1, 1,  1), a4_s, a3);
    play(move_to(52, 1, 1,  2), e4_s);
    play(move_to(52, 1, 1,  3), c5_s);
    play(move_to(52, 1, 1,  4), e4_s);
    play(move_to(52, 1, 1,  5), e5_s, e4_s);
    play(move_to(52, 1, 1,  6), e4_s);
    play(move_to(52, 1, 1,  7), b4_s);
    play(move_to(52, 1, 1,  8), e4_s);
    play(move_to(52, 1, 1,  9), c5_s, c4);
    play(move_to(52, 1, 1, 10), e4_s);
    play(move_to(52, 1, 1, 11), a4_s);
    play(move_to(52, 1, 1, 12), e4_s);

    play(move_to(53, 1, 1,  1), b4_s, b3);
    play(move_to(53, 1, 1,  2), e4_s);
    play(move_to(53, 1, 1,  3), g4_s);
    play(move_to(53, 1, 1,  4), e4_s);
    play(move_to(53, 1, 1,  5), a4_s, a3);
    play(move_to(53, 1, 1,  6), e4_s);
    play(move_to(53, 1, 1,  7), c5_s);
    play(move_to(53, 1, 1,  8), e4_s);
    play(move_to(53, 1, 1,  9), b4_s, b3);
    play(move_to(53, 1, 1, 10), e4_s);
    play(move_to(53, 1, 1, 11), d5_s);
    play(move_to(53, 1, 1, 12), e4_s);

    play(move_to(54, 1, 1,  1), c5_s, c4_hd);
    play(move_to(54, 1, 1,  2), e4_s);
    play(move_to(54, 1, 1,  3), b4_s);
    play(move_to(54, 1, 1,  4), e4_s);
    play(move_to(54, 1, 1,  5), a4_s);
    play(move_to(54, 1, 1,  6), e4_s);
    play(move_to(54, 1, 1,  7), b4_s);
    play(move_to(54, 1, 1,  8), e4_s);
    play(move_to(54, 1, 1,  9), c5_s);
    play(move_to(54, 1, 1, 10), e4_s);
    play(move_to(54, 1, 1, 11), a4_s);
    play(move_to(54, 1, 1, 12), e4_s);

    play(move_to(55, 1, 1,  1), d5_s, d4_hd);
    play(move_to(55, 1, 1,  2), e4_s);
    play(move_to(55, 1, 1,  3), c5_s);
    play(move_to(55, 1, 1,  4), e4_s);
    play(move_to(55, 1, 1,  5), b4_s);
    play(move_to(55, 1, 1,  6), e4_s);
    play(move_to(55, 1, 1,  7), c5_s);
    play(move_to(55, 1, 1,  8), e4_s);
    play(move_to(55, 1, 1,  9), d5_s);
    play(move_to(55, 1, 1, 10), e4_s);
    play(move_to(55, 1, 1, 11), b4_s);
    play(move_to(55, 1, 1, 12), e4_s);

    // Fade out.
    v = linspace(1.0, 0.5, 12);

    play(move_to(56, 1, 1), e5_e * v[0], e4_e * v[0]);
    play(move_to(56, 1, 2), e4_e * v[1]);
    play(move_to(56, 1, 3), e5_e * v[2]);
    play(move_to(56, 1, 4), e4_e * v[3]);
    play(move_to(56, 1, 5), e5_e * v[4]);
    play(move_to(56, 1, 6), e4_e * v[5]);

    play(move_to(57, 1, 1), e5_e * v[6]);
    play(move_to(57, 1, 2), e4_e * v[7]);
    play(move_to(57, 1, 3), e5_e * v[8]);
    play(move_to(57, 1, 4), e4_e * v[9]);
    play(move_to(57, 1, 5), e5_e * v[10]);
    play(move_to(57, 1, 6), e4_e * v[11]);

    // Fade in.
    v = linspace(0.5, 1.0, 6);

    play(move_to(58, 1), e5 * v[0], e4 * v[0]);
    play(move_to(58, 2), e5 * v[1], e4 * v[1]);
    play(move_to(58, 3), e5 * v[2], e4 * v[2]);

    play(move_to(59, 1), e5 * v[3], e4 * v[3]);
    play(move_to(59, 2), e5 * v[4], e4 * v[4]);
    play(move_to(59, 3), e5 * v[5], e4 * v[5]);

    play(move_to(60, 1), a4, e4, f3_2hd);
    play(move_to(60, 2), e5, e4);
    play(move_to(60, 3), e4);

    play(move_to(61, 1), a4, e4);
    play(move_to(61, 2), e5, e4);
    play(move_to(61, 3), e4);

    play(move_to(62, 1), b4, e4, g3_2hd);
    play(move_to(62, 2), e5, e4);
    play(move_to(62, 3), e4);

    play(move_to(63, 1), b4, e4);
    play(move_to(63, 2), e5, e4);
    play(move_to(63, 3), e4);

    play(move_to(64, 1), c5, e4, a3_2hd);
    play(move_to(64, 2), e5, e4);
    play(move_to(64, 3), e4);

    play(move_to(65, 1), c5, e4);
    play(move_to(65, 2), e5, e4);
    play(move_to(65, 3), e4);

    play(move_to(66, 1), d5, e4, g3_2hd);
    play(move_to(66, 2), e5, e4);
    play(move_to(66, 3), e4);

    play(move_to(67, 1), d5, e4);
    play(move_to(67, 2), e5, e4);
    play(move_to(67, 3), b4, e4);

    play(move_to(68, 1, 1), a4_e, e4, f3_2hd, f2_2hd);
    play(move_to(68, 1, 2), e5_e);
    play(move_to(68, 1, 3), e5_e, e4);
    play(move_to(68, 1, 4), e5_e);
    play(move_to(68, 1, 5), e4);
    play(move_to(68, 1, 6), e5_e);

    play(move_to(69, 1, 1), a4_e, e4);
    play(move_to(69, 1, 2), e5_e);
    play(move_to(69, 1, 3), e5_e, e4);
    play(move_to(69, 1, 4), e5_e);
    play(move_to(69, 1, 5), e4);
    play(move_to(69, 1, 6), e5_e);

    play(move_to(70, 1, 1), b4_e, e4, g3_2hd, g2_2hd);
    play(move_to(70, 1, 2), e5_e);
    play(move_to(70, 1, 3), e5_e, e4);
    play(move_to(70, 1, 4), e5_e);
    play(move_to(70, 1, 5), e4);
    play(move_to(70, 1, 6), e5_e);

    play(move_to(71, 1, 1), b4_e, e4);
    play(move_to(71, 1, 2), e5_e);
    play(move_to(71, 1, 3), e5_e, e4);
    play(move_to(71, 1, 4), e5_e);
    play(move_to(71, 1, 5), e4);
    play(move_to(71, 1, 6), e5_e);

    play(move_to(72, 1, 1), c5_e, e4, a3_2hd, a2_2hd);
    play(move_to(72, 1, 2), e5_e);
    play(move_to(72, 1, 3), e5_e, e4);
    play(move_to(72, 1, 4), e5_e);
    play(move_to(72, 1, 5), e4);
    play(move_to(72, 1, 6), e5_e);

    play(move_to(73, 1, 1), c5_e, e4);
    play(move_to(73, 1, 2), e5_e);
    play(move_to(73, 1, 3), e5_e, e4);
    play(move_to(73, 1, 4), e5_e);
    play(move_to(73, 1, 5), e4);
    play(move_to(73, 1, 6), e5_e);

    play(move_to(74, 1, 1), d5_e, e4, g3_2hd, g2_2hd);
    play(move_to(74, 1, 2), e5_e);
    play(move_to(74, 1, 3), e5_e, e4);
    play(move_to(74, 1, 4), e5_e);
    play(move_to(74, 1, 5), e4);
    play(move_to(74, 1, 6), e5_e);

    play(move_to(75, 1, 1), d5_e, e4);
    play(move_to(75, 1, 2), e5_e);
    play(move_to(75, 1, 3), e5_e, e4);
    play(move_to(75, 1, 4), e5_e);
    play(move_to(75, 1, 5), e4);
    play(move_to(75, 1, 6), e5_e);

    play(move_to(76, 1, 1,  1), b5_s, a4_s);
    play(move_to(76, 1, 1,  2), c6_s, c5_s);
    play(move_to(76, 1, 1,  3), b5_s, e5_e);
    play(move_to(76, 1, 1,  4), c6_s);
    play(move_to(76, 1, 1,  5), b5_s, a4_s);
    play(move_to(76, 1, 1,  6), c6_s, c5_s);
    play(move_to(76, 1, 1,  7), b5_s, e5_e);
    play(move_to(76, 1, 1,  8), c6_s);
    play(move_to(76, 1, 1,  9), b5_s, a4_s);
    play(move_to(76, 1, 1, 10), c6_s, c5_s);
    play(move_to(76, 1, 1, 11), b5_s, e5_e);
    play(move_to(76, 1, 1, 12), c6_s);

    play(move_to(77, 1, 1,  1), b5_s, b4_s);
    play(move_to(77, 1, 1,  2), c6_s, d5_s);
    play(move_to(77, 1, 1,  3), b5_s, e5_e);
    play(move_to(77, 1, 1,  4), c6_s);
    play(move_to(77, 1, 1,  5), b5_s, b4_s);
    play(move_to(77, 1, 1,  6), c6_s, d5_s);
    play(move_to(77, 1, 1,  7), b5_s, e5_e);
    play(move_to(77, 1, 1,  8), c6_s);
    play(move_to(77, 1, 1,  9), b5_s, b4_s);
    play(move_to(77, 1, 1, 10), c6_s, d5_s);
    play(move_to(77, 1, 1, 11), b5_s, e5_e);
    play(move_to(77, 1, 1, 12), c6_s);

    play(move_to(78, 1, 1,  1), b5_s, b4_s);
    play(move_to(78, 1, 1,  2), c6_s, d5_s);
    play(move_to(78, 1, 1,  3), b5_s, e5_e);
    play(move_to(78, 1, 1,  4), c6_s);
    play(move_to(78, 1, 1,  5), b5_s, b4_s);
    play(move_to(78, 1, 1,  6), c6_s, d5_s);
    play(move_to(78, 1, 1,  7), b5_s, e5_e);
    play(move_to(78, 1, 1,  8), c6_s);
    play(move_to(78, 1, 1,  9), b5_s, b4_s);
    play(move_to(78, 1, 1, 10), c6_s, d5_s);
    play(move_to(78, 1, 1, 11), b5_s, e5_e);
    play(move_to(78, 1, 1, 12), c6_s);

    play(move_to(79, 1, 1,  1), b5_s, a4_s);
    play(move_to(79, 1, 1,  2), c6_s, c5_s);
    play(move_to(79, 1, 1,  3), b5_s, e5_e);
    play(move_to(79, 1, 1,  4), c6_s);
    play(move_to(79, 1, 1,  5), b5_s, g4_s);
    play(move_to(79, 1, 1,  6), c6_s, b4_s);
    play(move_to(79, 1, 1,  7), b5_s, e5_e);
    play(move_to(79, 1, 1,  8), c6_s);
    play(move_to(79, 1, 1,  9), b5_s, a4_s);
    play(move_to(79, 1, 1, 10), c6_s, c5_s);
    play(move_to(79, 1, 1, 11), b5_s, e5_e);
    play(move_to(79, 1, 1, 12), c6_s);

    play(move_to(80, 1, 1,  1), b5_s, b4_s);
    play(move_to(80, 1, 1,  2), c6_s, d5_s);
    play(move_to(80, 1, 1,  3), b5_s, e5_e);
    play(move_to(80, 1, 1,  4), c6_s);
    play(move_to(80, 1, 1,  5), b5_s, a4_s);
    play(move_to(80, 1, 1,  6), c6_s, c5_s);
    play(move_to(80, 1, 1,  7), b5_s, e5_e);
    play(move_to(80, 1, 1,  8), c6_s);
    play(move_to(80, 1, 1,  9), b5_s, g4_s);
    play(move_to(80, 1, 1, 10), c6_s, b4_s);
    play(move_to(80, 1, 1, 11), b5_s, e5_e);
    play(move_to(80, 1, 1, 12), c6_s);

    play(move_to(81, 1, 1,  1), f3_s, a5, a4);
    play(move_to(81, 1, 1,  2), c4_s);
    play(move_to(81, 1, 1,  3), e4_s);
    play(move_to(81, 1, 1,  4), a4_s);
    play(move_to(81, 1, 1,  5), e4_s, e6, e5);
    play(move_to(81, 1, 1,  6), c4_s);
    play(move_to(81, 1, 1,  7), f3_s);
    play(move_to(81, 1, 1,  8), c4_s);
    play(move_to(81, 1, 1,  9), e4_s);
    play(move_to(81, 1, 1, 10), a4_s);
    play(move_to(81, 1, 1, 11), e4_s);
    play(move_to(81, 1, 1, 12), c4_s);

    play(move_to(82, 1, 1,  1), f3_s, a5, a4);
    play(move_to(82, 1, 1,  2), c4_s);
    play(move_to(82, 1, 1,  3), e4_s);
    play(move_to(82, 1, 1,  4), a4_s);
    play(move_to(82, 1, 1,  5), e4_s, e6, e5);
    play(move_to(82, 1, 1,  6), c4_s);
    play(move_to(82, 1, 1,  7), f3_s);
    play(move_to(82, 1, 1,  8), c4_s);
    play(move_to(82, 1, 1,  9), e4_s);
    play(move_to(82, 1, 1, 10), a4_s);
    play(move_to(82, 1, 1, 11), e4_s);
    play(move_to(82, 1, 1, 12), c4_s);

    play(move_to(83, 1, 1,  1), g3_s, b5, b4);
    play(move_to(83, 1, 1,  2), d4_s);
    play(move_to(83, 1, 1,  3), e4_s);
    play(move_to(83, 1, 1,  4), b4_s);
    play(move_to(83, 1, 1,  5), e4_s, e6, e5);
    play(move_to(83, 1, 1,  6), d4_s);
    play(move_to(83, 1, 1,  7), g3_s);
    play(move_to(83, 1, 1,  8), d4_s);
    play(move_to(83, 1, 1,  9), e4_s);
    play(move_to(83, 1, 1, 10), b4_s);
    play(move_to(83, 1, 1, 11), e4_s);
    play(move_to(83, 1, 1, 12), d4_s);

    play(move_to(84, 1, 1,  1), g3_s, b5, b4);
    play(move_to(84, 1, 1,  2), d4_s);
    play(move_to(84, 1, 1,  3), e4_s);
    play(move_to(84, 1, 1,  4), b4_s);
    play(move_to(84, 1, 1,  5), e4_s, e6, e5);
    play(move_to(84, 1, 1,  6), d4_s);
    play(move_to(84, 1, 1,  7), g3_s);
    play(move_to(84, 1, 1,  8), d4_s);
    play(move_to(84, 1, 1,  9), e4_s);
    play(move_to(84, 1, 1, 10), b4_s);
    play(move_to(84, 1, 1, 11), e4_s);
    play(move_to(84, 1, 1, 12), d4_s);

    play(move_to(85, 1, 1,  1), a3_s, c6, c5);
    play(move_to(85, 1, 1,  2), c4_s);
    play(move_to(85, 1, 1,  3), e4_s);
    play(move_to(85, 1, 1,  4), c5_s);
    play(move_to(85, 1, 1,  5), e4_s, e6, e5);
    play(move_to(85, 1, 1,  6), c4_s);
    play(move_to(85, 1, 1,  7), a3_s);
    play(move_to(85, 1, 1,  8), c4_s);
    play(move_to(85, 1, 1,  9), e4_s);
    play(move_to(85, 1, 1, 10), c5_s);
    play(move_to(85, 1, 1, 11), e4_s);
    play(move_to(85, 1, 1, 12), c4_s);

    play(move_to(86, 1, 1,  1), a3_s, c6, c5);
    play(move_to(86, 1, 1,  2), c4_s);
    play(move_to(86, 1, 1,  3), e4_s);
    play(move_to(86, 1, 1,  4), c5_s);
    play(move_to(86, 1, 1,  5), e4_s, e6, e5);
    play(move_to(86, 1, 1,  6), c4_s);
    play(move_to(86, 1, 1,  7), a3_s);
    play(move_to(86, 1, 1,  8), c4_s);
    play(move_to(86, 1, 1,  9), e4_s);
    play(move_to(86, 1, 1, 10), c5_s);
    play(move_to(86, 1, 1, 11), e4_s);
    play(move_to(86, 1, 1, 12), c4_s);

    play(move_to(87, 1, 1,  1), g3_s, d6, d5);
    play(move_to(87, 1, 1,  2), d4_s);
    play(move_to(87, 1, 1,  3), e4_s);
    play(move_to(87, 1, 1,  4), b4_s);
    play(move_to(87, 1, 1,  5), e4_s, e6, e5);
    play(move_to(87, 1, 1,  6), d4_s);
    play(move_to(87, 1, 1,  7), g3_s);
    play(move_to(87, 1, 1,  8), d4_s);
    play(move_to(87, 1, 1,  9), e4_s);
    play(move_to(87, 1, 1, 10), b4_s);
    play(move_to(87, 1, 1, 11), e4_s);
    play(move_to(87, 1, 1, 12), d4_s);

    play(move_to(88, 1, 1,  1), g3_s, d6, d5);
    play(move_to(88, 1, 1,  2), d4_s);
    play(move_to(88, 1, 1,  3), e4_s);
    play(move_to(88, 1, 1,  4), b4_s);
    play(move_to(88, 1, 1,  5), e4_s, e6, e5);
    play(move_to(88, 1, 1,  6), d4_s);
    play(move_to(88, 1, 1,  7), g3_s);
    play(move_to(88, 1, 1,  8), d4_s);
    play(move_to(88, 1, 1,  9), e4_s, b5, b4);
    play(move_to(88, 1, 1, 10), b4_s);
    play(move_to(88, 1, 1, 11), e4_s);
    play(move_to(88, 1, 1, 12), d4_s);

    play(move_to(89, 1, 1,  1), f2_s, a5, a4);
    play(move_to(89, 1, 1,  2), c3_s);
    play(move_to(89, 1, 1,  3), e3_s);
    play(move_to(89, 1, 1,  4), a3_s);
    play(move_to(89, 1, 1,  5), e3_s, e6, e5);
    play(move_to(89, 1, 1,  6), c3_s);
    play(move_to(89, 1, 1,  7), f2_s);
    play(move_to(89, 1, 1,  8), c3_s);
    play(move_to(89, 1, 1,  9), e3_s);
    play(move_to(89, 1, 1, 10), a3_s);
    play(move_to(89, 1, 1, 11), e3_s);
    play(move_to(89, 1, 1, 12), c3_s);

    play(move_to(90, 1, 1,  1), f2_s, a5, a4);
    play(move_to(90, 1, 1,  2), c3_s);
    play(move_to(90, 1, 1,  3), e3_s);
    play(move_to(90, 1, 1,  4), a3_s);
    play(move_to(90, 1, 1,  5), e3_s, e6, e5);
    play(move_to(90, 1, 1,  6), c3_s);
    play(move_to(90, 1, 1,  7), f2_s);
    play(move_to(90, 1, 1,  8), c3_s);
    play(move_to(90, 1, 1,  9), e3_s);
    play(move_to(90, 1, 1, 10), a3_s);
    play(move_to(90, 1, 1, 11), e3_s);
    play(move_to(90, 1, 1, 12), c3_s);

    play(move_to(91, 1, 1,  1), g2_s, b5, b4);
    play(move_to(91, 1, 1,  2), d3_s);
    play(move_to(91, 1, 1,  3), e3_s);
    play(move_to(91, 1, 1,  4), b3_s);
    play(move_to(91, 1, 1,  5), e3_s, e6, e5);
    play(move_to(91, 1, 1,  6), d3_s);
    play(move_to(91, 1, 1,  7), g2_s);
    play(move_to(91, 1, 1,  8), d3_s);
    play(move_to(91, 1, 1,  9), e3_s);
    play(move_to(91, 1, 1, 10), b3_s);
    play(move_to(91, 1, 1, 11), e3_s);
    play(move_to(91, 1, 1, 12), d3_s);

    play(move_to(92, 1, 1,  1), g2_s, b5, b4);
    play(move_to(92, 1, 1,  2), d3_s);
    play(move_to(92, 1, 1,  3), e3_s);
    play(move_to(92, 1, 1,  4), b3_s);
    play(move_to(92, 1, 1,  5), e3_s, e6, e5);
    play(move_to(92, 1, 1,  6), d3_s);
    play(move_to(92, 1, 1,  7), g2_s);
    play(move_to(92, 1, 1,  8), d3_s);
    play(move_to(92, 1, 1,  9), e3_s);
    play(move_to(92, 1, 1, 10), b3_s);
    play(move_to(92, 1, 1, 11), e3_s);
    play(move_to(92, 1, 1, 12), d3_s);

    play(move_to(93, 1, 1,  1), a2_s, c6, c5);
    play(move_to(93, 1, 1,  2), c3_s);
    play(move_to(93, 1, 1,  3), e3_s);
    play(move_to(93, 1, 1,  4), c4_s);
    play(move_to(93, 1, 1,  5), e3_s, e6, e5);
    play(move_to(93, 1, 1,  6), c3_s);
    play(move_to(93, 1, 1,  7), a2_s);
    play(move_to(93, 1, 1,  8), c3_s);
    play(move_to(93, 1, 1,  9), e3_s);
    play(move_to(93, 1, 1, 10), c4_s);
    play(move_to(93, 1, 1, 11), e3_s);
    play(move_to(93, 1, 1, 12), c3_s);

    play(move_to(94, 1, 1,  1), a2_s, c6, c5);
    play(move_to(94, 1, 1,  2), c3_s);
    play(move_to(94, 1, 1,  3), e3_s);
    play(move_to(94, 1, 1,  4), c4_s);
    play(move_to(94, 1, 1,  5), e3_s, e6, e5);
    play(move_to(94, 1, 1,  6), c3_s);
    play(move_to(94, 1, 1,  7), a2_s);
    play(move_to(94, 1, 1,  8), c3_s);
    play(move_to(94, 1, 1,  9), e3_s);
    play(move_to(94, 1, 1, 10), c4_s);
    play(move_to(94, 1, 1, 11), e3_s);
    play(move_to(94, 1, 1, 12), c3_s);

    play(move_to(95, 1, 1,  1), g2_s, d6, d5);
    play(move_to(95, 1, 1,  2), d3_s);
    play(move_to(95, 1, 1,  3), e3_s);
    play(move_to(95, 1, 1,  4), b3_s);
    play(move_to(95, 1, 1,  5), e3_s, e6, e5);
    play(move_to(95, 1, 1,  6), d3_s);
    play(move_to(95, 1, 1,  7), g2_s);
    play(move_to(95, 1, 1,  8), d3_s);
    play(move_to(95, 1, 1,  9), e3_s);
    play(move_to(95, 1, 1, 10), b3_s);
    play(move_to(95, 1, 1, 11), e3_s);
    play(move_to(95, 1, 1, 12), d3_s);

    play(move_to(96, 1, 1,  1), g2_s, d6, d5);
    play(move_to(96, 1, 1,  2), d3_s);
    play(move_to(96, 1, 1,  3), e3_s);
    play(move_to(96, 1, 1,  4), b3_s);
    play(move_to(96, 1, 1,  5), e3_s, e6, e5);
    play(move_to(96, 1, 1,  6), d3_s);
    play(move_to(96, 1, 1,  7), g2_s);
    play(move_to(96, 1, 1,  8), d3_s);
    play(move_to(96, 1, 1,  9), e3_s, b5, b4);
    play(move_to(96, 1, 1, 10), b3_s);
    play(move_to(96, 1, 1, 11), e3_s);
    play(move_to(96, 1, 1, 12), d3_s);

    auto vv = 2.0;

    play(move_to(97, 1, 1,  1), a3_s, f2 * vv, f1 * vv);
    play(move_to(97, 1, 1,  2), f3_s);
    play(move_to(97, 1, 1,  3), e3_s);
    play(move_to(97, 1, 1,  4), c3_s);
    play(move_to(97, 1, 1,  5),       e4);
    play(move_to(97, 1, 1,  6), c3_s);
    play(move_to(97, 1, 1,  7), e3_s);
    play(move_to(97, 1, 1,  8), f3_s);
    play(move_to(97, 1, 1,  9), a3_s);
    play(move_to(97, 1, 1, 10), f3_s);
    play(move_to(97, 1, 1, 11), e3_s);
    play(move_to(97, 1, 1, 12), c3_s);

    play(move_to(98, 1, 1,  1), a3_s, f2 * vv, f1 * vv);
    play(move_to(98, 1, 1,  2), f3_s);
    play(move_to(98, 1, 1,  3), e3_s);
    play(move_to(98, 1, 1,  4), c3_s);
    play(move_to(98, 1, 1,  5),       e4);
    play(move_to(98, 1, 1,  6), c3_s);
    play(move_to(98, 1, 1,  7), e3_s);
    play(move_to(98, 1, 1,  8), f3_s);
    play(move_to(98, 1, 1,  9), a3_s);
    play(move_to(98, 1, 1, 10), f3_s);
    play(move_to(98, 1, 1, 11), e3_s);
    play(move_to(98, 1, 1, 12), c3_s);

    play(move_to(99, 1, 1,  1), b3_s, g2 * vv, g1 * vv);
    play(move_to(99, 1, 1,  2), e3_s);
    play(move_to(99, 1, 1,  3), d3_s);
    play(move_to(99, 1, 1,  4), b2_s);
    play(move_to(99, 1, 1,  5),       e4);
    play(move_to(99, 1, 1,  6), b2_s);
    play(move_to(99, 1, 1,  7), d3_s);
    play(move_to(99, 1, 1,  8), e3_s);
    play(move_to(99, 1, 1,  9), b3_s);
    play(move_to(99, 1, 1, 10), e3_s);
    play(move_to(99, 1, 1, 11), d3_s);
    play(move_to(99, 1, 1, 12), b2_s);

    play(move_to(100, 1, 1,  1), b3_s, g2 * vv, g1 * vv);
    play(move_to(100, 1, 1,  2), e3_s);
    play(move_to(100, 1, 1,  3), d3_s);
    play(move_to(100, 1, 1,  4), b2_s);
    play(move_to(100, 1, 1,  5),       e4);
    play(move_to(100, 1, 1,  6), b2_s);
    play(move_to(100, 1, 1,  7), d3_s);
    play(move_to(100, 1, 1,  8), e3_s);
    play(move_to(100, 1, 1,  9), b3_s);
    play(move_to(100, 1, 1, 10), e3_s);
    play(move_to(100, 1, 1, 11), d3_s);
    play(move_to(100, 1, 1, 12), b2_s);

    play(move_to(101, 1, 1,  1), c4_s, a2 * vv, a1 * vv);
    play(move_to(101, 1, 1,  2), a3_s);
    play(move_to(101, 1, 1,  3), e3_s);
    play(move_to(101, 1, 1,  4), c3_s);
    play(move_to(101, 1, 1,  5),       e4);
    play(move_to(101, 1, 1,  6), c3_s);
    play(move_to(101, 1, 1,  7), e3_s);
    play(move_to(101, 1, 1,  8), a3_s);
    play(move_to(101, 1, 1,  9), c4_s);
    play(move_to(101, 1, 1, 10), a3_s);
    play(move_to(101, 1, 1, 11), e3_s);
    play(move_to(101, 1, 1, 12), c3_s);

    play(move_to(102, 1, 1,  1), c4_s, a2 * vv, a1 * vv);
    play(move_to(102, 1, 1,  2), a3_s);
    play(move_to(102, 1, 1,  3), e3_s);
    play(move_to(102, 1, 1,  4), c3_s);
    play(move_to(102, 1, 1,  5),       e4);
    play(move_to(102, 1, 1,  6), c3_s);
    play(move_to(102, 1, 1,  7), e3_s);
    play(move_to(102, 1, 1,  8), a3_s);
    play(move_to(102, 1, 1,  9), c4_s);
    play(move_to(102, 1, 1, 10), a3_s);
    play(move_to(102, 1, 1, 11), e3_s);
    play(move_to(102, 1, 1, 12), c3_s);

    play(move_to(103, 1, 1,  1), a4_s, f2 * vv, f1 * vv);
    play(move_to(103, 1, 1,  2), f4_s);
    play(move_to(103, 1, 1,  3), e4_s);
    play(move_to(103, 1, 1,  4), c4_s);
    play(move_to(103, 1, 1,  5),       e5);
    play(move_to(103, 1, 1,  6), c4_s);
    play(move_to(103, 1, 1,  7), e4_s);
    play(move_to(103, 1, 1,  8), f4_s);
    play(move_to(103, 1, 1,  9), a4_s);
    play(move_to(103, 1, 1, 10), f4_s);
    play(move_to(103, 1, 1, 11), e4_s);
    play(move_to(103, 1, 1, 12), c4_s);

    play(move_to(104, 1, 1,  1), a4_s, f2 * vv, f1 * vv);
    play(move_to(104, 1, 1,  2), f4_s);
    play(move_to(104, 1, 1,  3), e4_s);
    play(move_to(104, 1, 1,  4), c4_s);
    play(move_to(104, 1, 1,  5),       e5);
    play(move_to(104, 1, 1,  6), c4_s);
    play(move_to(104, 1, 1,  7), e4_s);
    play(move_to(104, 1, 1,  8), f4_s);
    play(move_to(104, 1, 1,  9), a4_s);
    play(move_to(104, 1, 1, 10), f4_s);
    play(move_to(104, 1, 1, 11), e4_s);
    play(move_to(104, 1, 1, 12), c4_s);

    play(move_to(105, 1, 1,  1), b4_s, g2 * vv, g1 * vv);
    play(move_to(105, 1, 1,  2), e4_s);
    play(move_to(105, 1, 1,  3), d4_s);
    play(move_to(105, 1, 1,  4), b3_s);
    play(move_to(105, 1, 1,  5),       e5);
    play(move_to(105, 1, 1,  6), b3_s);
    play(move_to(105, 1, 1,  7), d4_s);
    play(move_to(105, 1, 1,  8), e4_s);
    play(move_to(105, 1, 1,  9), b4_s);
    play(move_to(105, 1, 1, 10), e4_s);
    play(move_to(105, 1, 1, 11), d4_s);
    play(move_to(105, 1, 1, 12), b3_s);

    play(move_to(106, 1, 1,  1), b4_s, g2 * vv, g1 * vv);
    play(move_to(106, 1, 1,  2), e4_s);
    play(move_to(106, 1, 1,  3), d4_s);
    play(move_to(106, 1, 1,  4), b3_s);
    play(move_to(106, 1, 1,  5),       e5);
    play(move_to(106, 1, 1,  6), b3_s);
    play(move_to(106, 1, 1,  7), d4_s);
    play(move_to(106, 1, 1,  8), e4_s);
    play(move_to(106, 1, 1,  9), b4_s);
    play(move_to(106, 1, 1, 10), e4_s);
    play(move_to(106, 1, 1, 11), d4_s);
    play(move_to(106, 1, 1, 12), b3_s);

    play(move_to(107, 1, 1,  1), c5_s, a2 * vv, a1 * vv);
    play(move_to(107, 1, 1,  2), a4_s);
    play(move_to(107, 1, 1,  3), e4_s);
    play(move_to(107, 1, 1,  4), c4_s);
    play(move_to(107, 1, 1,  5),       e5);
    play(move_to(107, 1, 1,  6), c4_s);
    play(move_to(107, 1, 1,  7), e4_s);
    play(move_to(107, 1, 1,  8), a4_s);
    play(move_to(107, 1, 1,  9), c5_s);
    play(move_to(107, 1, 1, 10), a4_s);
    play(move_to(107, 1, 1, 11), e4_s);
    play(move_to(107, 1, 1, 12), c4_s);

    play(move_to(108, 1, 1,  1), c5_s, a2 * vv, a1 * vv);
    play(move_to(108, 1, 1,  2), a4_s);
    play(move_to(108, 1, 1,  3), e4_s);
    play(move_to(108, 1, 1,  4), c4_s);
    play(move_to(108, 1, 1,  5),       e5);
    play(move_to(108, 1, 1,  6), c4_s);
    play(move_to(108, 1, 1,  7), e4_s);
    play(move_to(108, 1, 1,  8), a4_s);
    play(move_to(108, 1, 1,  9), c5_s);
    play(move_to(108, 1, 1, 10), a4_s);
    play(move_to(108, 1, 1, 11), e4_s);
    play(move_to(108, 1, 1, 12), c4_s);

    play(move_to(109, 1, 1,  1), d5_s, g2 * vv, g1 * vv);
    play(move_to(109, 1, 1,  2), g4_s);
    play(move_to(109, 1, 1,  3), e4_s);
    play(move_to(109, 1, 1,  4), d4_s);
    play(move_to(109, 1, 1,  5),       e5);
    play(move_to(109, 1, 1,  6), d4_s);
    play(move_to(109, 1, 1,  7), e4_s);
    play(move_to(109, 1, 1,  8), g4_s);
    play(move_to(109, 1, 1,  9), d5_s);
    play(move_to(109, 1, 1, 10), g4_s);
    play(move_to(109, 1, 1, 11), e4_s);
    play(move_to(109, 1, 1, 12), d4_s);

    play(move_to(110, 1, 1,  1), d5_s, g2 * vv, g1 * vv);
    play(move_to(110, 1, 1,  2), g4_s);
    play(move_to(110, 1, 1,  3), e4_s);
    play(move_to(110, 1, 1,  4), d4_s);
    play(move_to(110, 1, 1,  5),       e5);
    play(move_to(110, 1, 1,  6), d4_s);
    play(move_to(110, 1, 1,  7), e4_s);
    play(move_to(110, 1, 1,  8), g4_s);
    play(move_to(110, 1, 1,  9), b4_s);
    play(move_to(110, 1, 1, 10), g4_s);
    play(move_to(110, 1, 1, 11), e4_s);
    play(move_to(110, 1, 1, 12), d4_s);

    play(move_to(111, 1, 1,  1), c5_s, a3, f3_hd);
    play(move_to(111, 1, 1,  2), d5_s);
    play(move_to(111, 1, 1,  3), e5_s);
    play(move_to(111, 1, 1,  4), f5_s);
    play(move_to(111, 1, 1,  5), e5_s, e4_h);
    play(move_to(111, 1, 1,  6), d5_s);
    play(move_to(111, 1, 1,  7), e5_s);
    play(move_to(111, 1, 1,  8), c5_s);
    play(move_to(111, 1, 1,  9), d5_s);
    play(move_to(111, 1, 1, 10), e5_s);
    play(move_to(111, 1, 1, 11), f5_s);
    play(move_to(111, 1, 1, 12), g5_s);

    play(move_to(112, 1, 1,  1), d5_s, a3, f3_hd);
    play(move_to(112, 1, 1,  2), e5_s);
    play(move_to(112, 1, 1,  3), f5_s);
    play(move_to(112, 1, 1,  4), g5_s);
    play(move_to(112, 1, 1,  5), a5_s, e4_h);
    play(move_to(112, 1, 1,  6), g5_s);
    play(move_to(112, 1, 1,  7), f5_s);
    play(move_to(112, 1, 1,  8), e5_s);
    play(move_to(112, 1, 1,  9), f5_s);
    play(move_to(112, 1, 1, 10), g5_s);
    play(move_to(112, 1, 1, 11), a5_s);
    play(move_to(112, 1, 1, 12), b5_s);

    play(move_to(113, 1, 1,  1), c6_s, b3, g3_hd);
    play(move_to(113, 1, 1,  2), b5_s);
    play(move_to(113, 1, 1,  3), a5_s);
    play(move_to(113, 1, 1,  4), b5_s);
    play(move_to(113, 1, 1,  5), g5_s, e4_h);
    play(move_to(113, 1, 1,  6), a5_s);
    play(move_to(113, 1, 1,  7), b5_s);
    play(move_to(113, 1, 1,  8), e5_s);
    play(move_to(113, 1, 1,  9), b5_s);
    play(move_to(113, 1, 1, 10), g5_s);
    play(move_to(113, 1, 1, 11), a5_s);
    play(move_to(113, 1, 1, 12), g5_s);

    play(move_to(114, 1, 1,  1), a5_s, b3, g3_hd);
    play(move_to(114, 1, 1,  2), b5_s);
    play(move_to(114, 1, 1,  3), d6_s);
    play(move_to(114, 1, 1,  4), e5_s);
    play(move_to(114, 1, 1,  5), g5_s, e4_h);
    play(move_to(114, 1, 1,  6), a5_s);
    play(move_to(114, 1, 1,  7), b5_s);
    play(move_to(114, 1, 1,  8), g5_s);
    play(move_to(114, 1, 1,  9), a5_s);
    play(move_to(114, 1, 1, 10), b5_s);
    play(move_to(114, 1, 1, 11), d6_s);
    play(move_to(114, 1, 1, 12), e5_s);

    play(move_to(115, 1, 1,  1), c6_s, c4, a3_hd);
    play(move_to(115, 1, 1,  2), b5_s);
    play(move_to(115, 1, 1,  3), c6_s);
    play(move_to(115, 1, 1,  4), a5_s);
    play(move_to(115, 1, 1,  5), b5_s, e4_h);
    play(move_to(115, 1, 1,  6), c6_s);
    play(move_to(115, 1, 1,  7), d6_s);
    play(move_to(115, 1, 1,  8), a5_s);
    play(move_to(115, 1, 1,  9), c6_s);
    play(move_to(115, 1, 1, 10), b5_s);
    play(move_to(115, 1, 1, 11), c6_s);
    play(move_to(115, 1, 1, 12), a5_s);

    play(move_to(116, 1, 1,  1), b5_s, c4, a3_hd);
    play(move_to(116, 1, 1,  2), c6_s);
    play(move_to(116, 1, 1,  3), d6_s);
    play(move_to(116, 1, 1,  4), a5_s);
    play(move_to(116, 1, 1,  5), c6_s, e4_h);
    play(move_to(116, 1, 1,  6), b5_s);
    play(move_to(116, 1, 1,  7), c6_s);
    play(move_to(116, 1, 1,  8), a5_s);
    play(move_to(116, 1, 1,  9), e5_s);
    play(move_to(116, 1, 1, 10), c6_s);
    play(move_to(116, 1, 1, 11), b5_s);
    play(move_to(116, 1, 1, 12), c6_s);

    play(move_to(117, 1, 1,  1), a5_s, d4, g3_hd);
    play(move_to(117, 1, 1,  2), b5_s);
    play(move_to(117, 1, 1,  3), c6_s);
    play(move_to(117, 1, 1,  4), d6_s);
    play(move_to(117, 1, 1,  5), c6_s, e4_h);
    play(move_to(117, 1, 1,  6), b5_s);
    play(move_to(117, 1, 1,  7), c6_s);
    play(move_to(117, 1, 1,  8), d6_s);
    play(move_to(117, 1, 1,  9), e6_s);
    play(move_to(117, 1, 1, 10), b5_s);
    play(move_to(117, 1, 1, 11), c6_s);
    play(move_to(117, 1, 1, 12), d6_s);

    play(move_to(118, 1, 1,  1), e6_s, d4, g3_hd);
    play(move_to(118, 1, 1,  2), b5_s);
    play(move_to(118, 1, 1,  3), c6_s);
    play(move_to(118, 1, 1,  4), d6_s);
    play(move_to(118, 1, 1,  5), e6_s, e4);
    play(move_to(118, 1, 1,  6), b5_s);
    play(move_to(118, 1, 1,  7), c6_s);
    play(move_to(118, 1, 1,  8), d6_s);
    play(move_to(118, 1, 1,  9), e6_s, b3);
    play(move_to(118, 1, 1, 10), d6_s);
    play(move_to(118, 1, 1, 11), c6_s);
    play(move_to(118, 1, 1, 12), b5_s);

    play(move_to(119, 1, 1,  1), c6_s, a4, f4_hd);
    play(move_to(119, 1, 1,  2), d6_s);
    play(move_to(119, 1, 1,  3), e6_s);
    play(move_to(119, 1, 1,  4), f6_s);
    play(move_to(119, 1, 1,  5), e6_s, e5);
    play(move_to(119, 1, 1,  6), d6_s);
    play(move_to(119, 1, 1,  7), e6_s);
    play(move_to(119, 1, 1,  8), c6_s);
    play(move_to(119, 1, 1,  9), d6_s, a4);
    play(move_to(119, 1, 1, 10), e6_s);
    play(move_to(119, 1, 1, 11), f6_s);
    play(move_to(119, 1, 1, 12), g6_s);

    play(move_to(120, 1, 1,  1), d6_s, a4, f4_hd);
    play(move_to(120, 1, 1,  2), e6_s);
    play(move_to(120, 1, 1,  3), f6_s);
    play(move_to(120, 1, 1,  4), g6_s);
    play(move_to(120, 1, 1,  5), a6_s, e5);
    play(move_to(120, 1, 1,  6), g6_s);
    play(move_to(120, 1, 1,  7), f6_s);
    play(move_to(120, 1, 1,  8), e6_s);
    play(move_to(120, 1, 1,  9), f6_s, a4);
    play(move_to(120, 1, 1, 10), g6_s);
    play(move_to(120, 1, 1, 11), a6_s);
    play(move_to(120, 1, 1, 12), b6_s);

    play(move_to(121, 1, 1,  1), c7_s, b4, g4_hd);
    play(move_to(121, 1, 1,  2), b6_s);
    play(move_to(121, 1, 1,  3), a6_s);
    play(move_to(121, 1, 1,  4), b6_s);
    play(move_to(121, 1, 1,  5), g6_s, e5);
    play(move_to(121, 1, 1,  6), a6_s);
    play(move_to(121, 1, 1,  7), b6_s);
    play(move_to(121, 1, 1,  8), e6_s);
    play(move_to(121, 1, 1,  9), b6_s, b4);
    play(move_to(121, 1, 1, 10), g6_s);
    play(move_to(121, 1, 1, 11), a6_s);
    play(move_to(121, 1, 1, 12), g6_s);

    play(move_to(122, 1, 1,  1), a6_s, b4, g4_hd);
    play(move_to(122, 1, 1,  2), b6_s);
    play(move_to(122, 1, 1,  3), d7_s);
    play(move_to(122, 1, 1,  4), e6_s);
    play(move_to(122, 1, 1,  5), g6_s, e5);
    play(move_to(122, 1, 1,  6), a6_s);
    play(move_to(122, 1, 1,  7), b6_s);
    play(move_to(122, 1, 1,  8), g6_s);
    play(move_to(122, 1, 1,  9), a6_s, b4);
    play(move_to(122, 1, 1, 10), b6_s);
    play(move_to(122, 1, 1, 11), d7_s);
    play(move_to(122, 1, 1, 12), e6_s);

    play(move_to(123, 1, 1,  1), c7_s, c5, a4_hd);
    play(move_to(123, 1, 1,  2), b6_s);
    play(move_to(123, 1, 1,  3), c7_s);
    play(move_to(123, 1, 1,  4), a6_s);
    play(move_to(123, 1, 1,  5), b6_s, e5);
    play(move_to(123, 1, 1,  6), c7_s);
    play(move_to(123, 1, 1,  7), d7_s);
    play(move_to(123, 1, 1,  8), a6_s);
    play(move_to(123, 1, 1,  9), c7_s, c5);
    play(move_to(123, 1, 1, 10), b6_s);
    play(move_to(123, 1, 1, 11), c7_s);
    play(move_to(123, 1, 1, 12), a6_s);

    play(move_to(124, 1, 1,  1), b6_s, c5, a4_hd);
    play(move_to(124, 1, 1,  2), c7_s);
    play(move_to(124, 1, 1,  3), d7_s);
    play(move_to(124, 1, 1,  4), a6_s);
    play(move_to(124, 1, 1,  5), c7_s, e5);
    play(move_to(124, 1, 1,  6), b6_s);
    play(move_to(124, 1, 1,  7), c7_s);
    play(move_to(124, 1, 1,  8), a6_s);
    play(move_to(124, 1, 1,  9), e6_s, c5);
    play(move_to(124, 1, 1, 10), c7_s);
    play(move_to(124, 1, 1, 11), b6_s);
    play(move_to(124, 1, 1, 12), c7_s);

    play(move_to(125, 1, 1,  1), a6_s, d5, g4_hd);
    play(move_to(125, 1, 1,  2), b6_s);
    play(move_to(125, 1, 1,  3), c7_s);
    play(move_to(125, 1, 1,  4), d7_s);
    play(move_to(125, 1, 1,  5), c7_s, e5);
    play(move_to(125, 1, 1,  6), b6_s);
    play(move_to(125, 1, 1,  7), c7_s);
    play(move_to(125, 1, 1,  8), d7_s);
    play(move_to(125, 1, 1,  9), e7_s, d5);
    play(move_to(125, 1, 1, 10), b6_s);
    play(move_to(125, 1, 1, 11), c7_s);
    play(move_to(125, 1, 1, 12), d7_s);

    play(move_to(126, 1, 1,  1), e7_s, d5, g4_hd);
    play(move_to(126, 1, 1,  2), b6_s);
    play(move_to(126, 1, 1,  3), c7_s);
    play(move_to(126, 1, 1,  4), d7_s);
    play(move_to(126, 1, 1,  5), e7_s, e5);
    play(move_to(126, 1, 1,  6), b6_s);
    play(move_to(126, 1, 1,  7), c7_s);
    play(move_to(126, 1, 1,  8), d7_s);
    play(move_to(126, 1, 1,  9), e7_s, b4);
    play(move_to(126, 1, 1, 10), b6_s);
    play(move_to(126, 1, 1, 11), c7_s);
    play(move_to(126, 1, 1, 12), d7_s);

    // Fade out.
    v = linspace(1.0, 0.5, 6);

    play(move_to(127, 1), e7_hd, e6_hd, e5 * v[0], e4_hd);
    play(move_to(127, 2), e5 * v[1]);
    play(move_to(127, 3), e5 * v[2]);

    play(move_to(128, 1), e5 * v[3]);
    play(move_to(128, 2), e5 * v[4]);
    play(move_to(128, 3), e5 * v[5]);

    vv = 2.0;

    play(move_to(129, 1, 1,  1), a4_s * vv, f2_s);
    play(move_to(129, 1, 1,  2), f4_s     , c3_s);
    play(move_to(129, 1, 1,  3), e4_s     , e3_s);
    play(move_to(129, 1, 1,  4), c4_s     , a3_s);
    play(move_to(129, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(129, 1, 1,  6), c4_s     , c3_s);
    play(move_to(129, 1, 1,  7), e4_s     , f2_s);
    play(move_to(129, 1, 1,  8), f4_s     , c3_s);
    play(move_to(129, 1, 1,  9), a4_s * vv, e3_s);
    play(move_to(129, 1, 1, 10), f4_s     , a3_s);
    play(move_to(129, 1, 1, 11), e4_s     , e3_s);
    play(move_to(129, 1, 1, 12), c4_s     , c3_s);

    play(move_to(130, 1, 1,  1), a4_s * vv, f2_s);
    play(move_to(130, 1, 1,  2), f4_s     , c3_s);
    play(move_to(130, 1, 1,  3), e4_s     , e3_s);
    play(move_to(130, 1, 1,  4), c4_s     , a3_s);
    play(move_to(130, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(130, 1, 1,  6), c4_s     , c3_s);
    play(move_to(130, 1, 1,  7), e4_s     , f2_s);
    play(move_to(130, 1, 1,  8), f4_s     , c3_s);
    play(move_to(130, 1, 1,  9), a4_s * vv, e3_s);
    play(move_to(130, 1, 1, 10), f4_s     , a3_s);
    play(move_to(130, 1, 1, 11), e4_s     , e3_s);
    play(move_to(130, 1, 1, 12), c4_s     , c3_s);

    play(move_to(131, 1, 1,  1), b4_s * vv, g2_s);
    play(move_to(131, 1, 1,  2), g4_s     , d3_s);
    play(move_to(131, 1, 1,  3), e4_s     , e3_s);
    play(move_to(131, 1, 1,  4), d4_s     , b3_s);
    play(move_to(131, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(131, 1, 1,  6), d4_s     , d3_s);
    play(move_to(131, 1, 1,  7), e4_s     , g2_s);
    play(move_to(131, 1, 1,  8), g4_s     , d3_s);
    play(move_to(131, 1, 1,  9), b4_s * vv, e3_s);
    play(move_to(131, 1, 1, 10), g4_s     , b3_s);
    play(move_to(131, 1, 1, 11), e4_s     , e3_s);
    play(move_to(131, 1, 1, 12), d4_s     , d3_s);

    play(move_to(132, 1, 1,  1), b4_s * vv, g2_s);
    play(move_to(132, 1, 1,  2), g4_s     , d3_s);
    play(move_to(132, 1, 1,  3), e4_s     , e3_s);
    play(move_to(132, 1, 1,  4), d4_s     , b3_s);
    play(move_to(132, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(132, 1, 1,  6), d4_s     , d3_s);
    play(move_to(132, 1, 1,  7), e4_s     , g2_s);
    play(move_to(132, 1, 1,  8), g4_s     , d3_s);
    play(move_to(132, 1, 1,  9), b4_s * vv, e3_s);
    play(move_to(132, 1, 1, 10), g4_s     , b3_s);
    play(move_to(132, 1, 1, 11), e4_s     , e3_s);
    play(move_to(132, 1, 1, 12), d4_s     , d3_s);

    play(move_to(133, 1, 1,  1), c5_s * vv, a2_s);
    play(move_to(133, 1, 1,  2), a4_s     , c3_s);
    play(move_to(133, 1, 1,  3), e4_s     , e3_s);
    play(move_to(133, 1, 1,  4), c4_s     , a3_s);
    play(move_to(133, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(133, 1, 1,  6), c4_s     , c3_s);
    play(move_to(133, 1, 1,  7), e4_s     , a2_s);
    play(move_to(133, 1, 1,  8), a4_s     , c3_s);
    play(move_to(133, 1, 1,  9), c5_s * vv, e3_s);
    play(move_to(133, 1, 1, 10), a4_s     , a3_s);
    play(move_to(133, 1, 1, 11), e4_s     , e3_s);
    play(move_to(133, 1, 1, 12), c4_s     , c3_s);

    play(move_to(134, 1, 1,  1), c5_s * vv, a2_s);
    play(move_to(134, 1, 1,  2), a4_s     , c3_s);
    play(move_to(134, 1, 1,  3), e4_s     , e3_s);
    play(move_to(134, 1, 1,  4), c4_s     , a3_s);
    play(move_to(134, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(134, 1, 1,  6), c4_s     , c3_s);
    play(move_to(134, 1, 1,  7), e4_s     , a2_s);
    play(move_to(134, 1, 1,  8), a4_s     , c3_s);
    play(move_to(134, 1, 1,  9), c5_s * vv, e3_s);
    play(move_to(134, 1, 1, 10), a4_s     , a3_s);
    play(move_to(134, 1, 1, 11), e4_s     , e3_s);
    play(move_to(134, 1, 1, 12), c4_s     , c3_s);

    play(move_to(135, 1, 1,  1), d5_s * vv, g2_s);
    play(move_to(135, 1, 1,  2), g4_s     , d3_s);
    play(move_to(135, 1, 1,  3), e4_s     , e3_s);
    play(move_to(135, 1, 1,  4), d4_s     , b3_s);
    play(move_to(135, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(135, 1, 1,  6), d4_s     , d3_s);
    play(move_to(135, 1, 1,  7), e4_s     , g2_s);
    play(move_to(135, 1, 1,  8), g4_s     , d3_s);
    play(move_to(135, 1, 1,  9), d5_s * vv, e3_s);
    play(move_to(135, 1, 1, 10), g4_s     , b3_s);
    play(move_to(135, 1, 1, 11), e4_s     , e3_s);
    play(move_to(135, 1, 1, 12), d4_s     , d3_s);

    play(move_to(136, 1, 1,  1), d5_s * vv, g2_s);
    play(move_to(136, 1, 1,  2), g4_s     , d3_s);
    play(move_to(136, 1, 1,  3), e4_s     , e3_s);
    play(move_to(136, 1, 1,  4), d4_s     , b3_s);
    play(move_to(136, 1, 1,  5), e5_s * vv, e3_s);
    play(move_to(136, 1, 1,  6), d4_s     , d3_s);
    play(move_to(136, 1, 1,  7), e4_s     , g2_s);
    play(move_to(136, 1, 1,  8), g4_s     , d3_s);
    play(move_to(136, 1, 1,  9), b4_s * vv, e3_s);
    play(move_to(136, 1, 1, 10), g4_s     , b3_s);
    play(move_to(136, 1, 1, 11), e4_s     , e3_s);
    play(move_to(136, 1, 1, 12), d4_s     , d3_s);

    play(move_to(137, 1, 1,  1), a5_s * vv, f3_s);
    play(move_to(137, 1, 1,  2), f5_s     , c4_s);
    play(move_to(137, 1, 1,  3), e5_s     , e4_s);
    play(move_to(137, 1, 1,  4), c5_s     , a4_s);
    play(move_to(137, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(137, 1, 1,  6), c5_s     , c4_s);
    play(move_to(137, 1, 1,  7), e5_s     , f3_s);
    play(move_to(137, 1, 1,  8), f5_s     , c4_s);
    play(move_to(137, 1, 1,  9), a5_s * vv, e4_s);
    play(move_to(137, 1, 1, 10), f5_s     , a4_s);
    play(move_to(137, 1, 1, 11), e5_s     , e4_s);
    play(move_to(137, 1, 1, 12), c5_s     , c4_s);

    play(move_to(138, 1, 1,  1), a5_s * vv, f3_s);
    play(move_to(138, 1, 1,  2), f5_s     , c4_s);
    play(move_to(138, 1, 1,  3), e5_s     , e4_s);
    play(move_to(138, 1, 1,  4), c5_s     , a4_s);
    play(move_to(138, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(138, 1, 1,  6), c5_s     , c4_s);
    play(move_to(138, 1, 1,  7), e5_s     , f3_s);
    play(move_to(138, 1, 1,  8), f5_s     , c4_s);
    play(move_to(138, 1, 1,  9), a5_s * vv, e4_s);
    play(move_to(138, 1, 1, 10), f5_s     , a4_s);
    play(move_to(138, 1, 1, 11), e5_s     , e4_s);
    play(move_to(138, 1, 1, 12), c5_s     , c4_s);

    play(move_to(139, 1, 1,  1), b5_s * vv, g3_s);
    play(move_to(139, 1, 1,  2), g5_s     , d4_s);
    play(move_to(139, 1, 1,  3), e5_s     , e4_s);
    play(move_to(139, 1, 1,  4), d5_s     , b4_s);
    play(move_to(139, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(139, 1, 1,  6), d5_s     , d4_s);
    play(move_to(139, 1, 1,  7), e5_s     , g3_s);
    play(move_to(139, 1, 1,  8), g5_s     , d4_s);
    play(move_to(139, 1, 1,  9), b5_s * vv, e4_s);
    play(move_to(139, 1, 1, 10), g5_s     , b4_s);
    play(move_to(139, 1, 1, 11), e5_s     , e4_s);
    play(move_to(139, 1, 1, 12), d5_s     , d4_s);

    play(move_to(140, 1, 1,  1), b5_s * vv, g3_s);
    play(move_to(140, 1, 1,  2), g5_s     , d4_s);
    play(move_to(140, 1, 1,  3), e5_s     , e4_s);
    play(move_to(140, 1, 1,  4), d5_s     , b4_s);
    play(move_to(140, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(140, 1, 1,  6), d5_s     , d4_s);
    play(move_to(140, 1, 1,  7), e5_s     , g3_s);
    play(move_to(140, 1, 1,  8), g5_s     , d4_s);
    play(move_to(140, 1, 1,  9), b5_s * vv, e4_s);
    play(move_to(140, 1, 1, 10), g5_s     , b4_s);
    play(move_to(140, 1, 1, 11), e5_s     , e4_s);
    play(move_to(140, 1, 1, 12), d5_s     , d4_s);

    play(move_to(141, 1, 1,  1), c6_s * vv, a3_s);
    play(move_to(141, 1, 1,  2), a5_s     , c4_s);
    play(move_to(141, 1, 1,  3), e5_s     , e4_s);
    play(move_to(141, 1, 1,  4), c5_s     , a4_s);
    play(move_to(141, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(141, 1, 1,  6), c5_s     , c4_s);
    play(move_to(141, 1, 1,  7), e5_s     , a3_s);
    play(move_to(141, 1, 1,  8), a5_s     , c4_s);
    play(move_to(141, 1, 1,  9), c6_s * vv, e4_s);
    play(move_to(141, 1, 1, 10), a5_s     , a4_s);
    play(move_to(141, 1, 1, 11), e5_s     , e4_s);
    play(move_to(141, 1, 1, 12), c5_s     , c4_s);

    play(move_to(142, 1, 1,  1), c6_s * vv, a3_s);
    play(move_to(142, 1, 1,  2), a5_s     , c4_s);
    play(move_to(142, 1, 1,  3), e5_s     , e4_s);
    play(move_to(142, 1, 1,  4), c5_s     , a4_s);
    play(move_to(142, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(142, 1, 1,  6), c5_s     , c4_s);
    play(move_to(142, 1, 1,  7), e5_s     , a3_s);
    play(move_to(142, 1, 1,  8), a5_s     , c4_s);
    play(move_to(142, 1, 1,  9), c6_s * vv, e4_s);
    play(move_to(142, 1, 1, 10), a5_s     , a4_s);
    play(move_to(142, 1, 1, 11), e5_s     , e4_s);
    play(move_to(142, 1, 1, 12), c5_s     , c4_s);

    play(move_to(143, 1, 1,  1), d6_s * vv, g3_s);
    play(move_to(143, 1, 1,  2), g5_s     , d4_s);
    play(move_to(143, 1, 1,  3), e5_s     , e4_s);
    play(move_to(143, 1, 1,  4), d5_s     , b4_s);
    play(move_to(143, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(143, 1, 1,  6), d5_s     , d4_s);
    play(move_to(143, 1, 1,  7), e5_s     , g3_s);
    play(move_to(143, 1, 1,  8), g5_s     , d4_s);
    play(move_to(143, 1, 1,  9), d6_s * vv, e4_s);
    play(move_to(143, 1, 1, 10), g5_s     , b4_s);
    play(move_to(143, 1, 1, 11), e5_s     , e4_s);
    play(move_to(143, 1, 1, 12), d5_s     , d4_s);

    play(move_to(144, 1, 1,  1), d6_s * vv, g3_s);
    play(move_to(144, 1, 1,  2), g5_s     , d4_s);
    play(move_to(144, 1, 1,  3), e5_s     , e4_s);
    play(move_to(144, 1, 1,  4), d5_s     , b4_s);
    play(move_to(144, 1, 1,  5), e6_s * vv, e4_s);
    play(move_to(144, 1, 1,  6), d5_s     , d4_s);
    play(move_to(144, 1, 1,  7), e5_s     , g3_s);
    play(move_to(144, 1, 1,  8), g5_s     , d4_s);
    play(move_to(144, 1, 1,  9), b5_s * vv, e4_s);
    play(move_to(144, 1, 1, 10), g5_s     , b4_s);
    play(move_to(144, 1, 1, 11), e5_s     , e4_s);
    play(move_to(144, 1, 1, 12), d5_s     , d4_s);

    play(move_to(145, 1, 1,  1), a6_s * vv, f4_s);
    play(move_to(145, 1, 1,  2), f6_s     , c5_s);
    play(move_to(145, 1, 1,  3), e6_s     , e5_s);
    play(move_to(145, 1, 1,  4), c6_s     , a5_s);
    play(move_to(145, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(145, 1, 1,  6), c6_s     , c5_s);
    play(move_to(145, 1, 1,  7), e6_s     , f4_s);
    play(move_to(145, 1, 1,  8), f6_s     , c5_s);
    play(move_to(145, 1, 1,  9), a6_s * vv, e5_s);
    play(move_to(145, 1, 1, 10), f6_s     , a5_s);
    play(move_to(145, 1, 1, 11), e6_s     , e5_s);
    play(move_to(145, 1, 1, 12), c6_s     , c5_s);

    play(move_to(146, 1, 1,  1), a6_s * vv, f4_s);
    play(move_to(146, 1, 1,  2), f6_s     , c5_s);
    play(move_to(146, 1, 1,  3), e6_s     , e5_s);
    play(move_to(146, 1, 1,  4), c6_s     , a5_s);
    play(move_to(146, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(146, 1, 1,  6), c6_s     , c5_s);
    play(move_to(146, 1, 1,  7), e6_s     , f4_s);
    play(move_to(146, 1, 1,  8), f6_s     , c5_s);
    play(move_to(146, 1, 1,  9), a6_s * vv, e5_s);
    play(move_to(146, 1, 1, 10), f6_s     , a5_s);
    play(move_to(146, 1, 1, 11), e6_s     , e5_s);
    play(move_to(146, 1, 1, 12), c6_s     , c5_s);

    play(move_to(147, 1, 1,  1), b6_s * vv, g4_s);
    play(move_to(147, 1, 1,  2), g6_s     , d5_s);
    play(move_to(147, 1, 1,  3), e6_s     , e5_s);
    play(move_to(147, 1, 1,  4), d6_s     , b5_s);
    play(move_to(147, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(147, 1, 1,  6), d6_s     , d5_s);
    play(move_to(147, 1, 1,  7), e6_s     , g4_s);
    play(move_to(147, 1, 1,  8), g6_s     , d5_s);
    play(move_to(147, 1, 1,  9), b6_s * vv, e5_s);
    play(move_to(147, 1, 1, 10), g6_s     , b5_s);
    play(move_to(147, 1, 1, 11), e6_s     , e5_s);
    play(move_to(147, 1, 1, 12), d6_s     , d5_s);

    play(move_to(148, 1, 1,  1), b6_s * vv, g4_s);
    play(move_to(148, 1, 1,  2), g6_s     , d5_s);
    play(move_to(148, 1, 1,  3), e6_s     , e5_s);
    play(move_to(148, 1, 1,  4), d6_s     , b5_s);
    play(move_to(148, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(148, 1, 1,  6), d6_s     , d5_s);
    play(move_to(148, 1, 1,  7), e6_s     , g4_s);
    play(move_to(148, 1, 1,  8), g6_s     , d5_s);
    play(move_to(148, 1, 1,  9), b6_s * vv, e5_s);
    play(move_to(148, 1, 1, 10), g6_s     , b5_s);
    play(move_to(148, 1, 1, 11), e6_s     , e5_s);
    play(move_to(148, 1, 1, 12), d6_s     , d5_s);

    play(move_to(149, 1, 1,  1), c7_s * vv, a4_s);
    play(move_to(149, 1, 1,  2), a6_s     , c5_s);
    play(move_to(149, 1, 1,  3), e6_s     , e5_s);
    play(move_to(149, 1, 1,  4), c6_s     , a5_s);
    play(move_to(149, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(149, 1, 1,  6), c6_s     , c5_s);
    play(move_to(149, 1, 1,  7), e6_s     , a4_s);
    play(move_to(149, 1, 1,  8), a6_s     , c5_s);
    play(move_to(149, 1, 1,  9), c7_s * vv, e5_s);
    play(move_to(149, 1, 1, 10), a6_s     , a5_s);
    play(move_to(149, 1, 1, 11), e6_s     , e5_s);
    play(move_to(149, 1, 1, 12), c6_s     , c5_s);

    play(move_to(150, 1, 1,  1), c7_s * vv, a4_s);
    play(move_to(150, 1, 1,  2), a6_s     , c5_s);
    play(move_to(150, 1, 1,  3), e6_s     , e5_s);
    play(move_to(150, 1, 1,  4), c6_s     , a5_s);
    play(move_to(150, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(150, 1, 1,  6), c6_s     , c5_s);
    play(move_to(150, 1, 1,  7), e6_s     , a4_s);
    play(move_to(150, 1, 1,  8), a6_s     , c5_s);
    play(move_to(150, 1, 1,  9), c7_s * vv, e5_s);
    play(move_to(150, 1, 1, 10), a6_s     , a5_s);
    play(move_to(150, 1, 1, 11), e6_s     , e5_s);
    play(move_to(150, 1, 1, 12), c6_s     , c5_s);

    play(move_to(151, 1, 1,  1), d7_s * vv, g4_s);
    play(move_to(151, 1, 1,  2), g6_s     , d5_s);
    play(move_to(151, 1, 1,  3), e6_s     , e5_s);
    play(move_to(151, 1, 1,  4), d6_s     , b5_s);
    play(move_to(151, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(151, 1, 1,  6), d6_s     , d5_s);
    play(move_to(151, 1, 1,  7), e6_s     , g4_s);
    play(move_to(151, 1, 1,  8), g6_s     , d5_s);
    play(move_to(151, 1, 1,  9), d7_s * vv, e5_s);
    play(move_to(151, 1, 1, 10), g6_s     , b5_s);
    play(move_to(151, 1, 1, 11), e6_s     , e5_s);
    play(move_to(151, 1, 1, 12), d6_s     , d5_s);

    play(move_to(152, 1, 1,  1), e7_s * vv, g4_s);
    play(move_to(152, 1, 1,  2), b6_s     , d5_s);
    play(move_to(152, 1, 1,  3), c7_s     , e5_s);
    play(move_to(152, 1, 1,  4), d7_s     , b5_s);
    play(move_to(152, 1, 1,  5), e7_s * vv, e5_s);
    play(move_to(152, 1, 1,  6), b6_s     , d5_s);
    play(move_to(152, 1, 1,  7), c7_s     , g4_s);
    play(move_to(152, 1, 1,  8), d7_s     , d5_s);
    play(move_to(152, 1, 1,  9), e7_s * vv, e5_s);
    play(move_to(152, 1, 1, 10), b6_s     , b5_s);
    play(move_to(152, 1, 1, 11), c7_s     , e5_s);
    play(move_to(152, 1, 1, 12), d7_s     , d5_s);

    // Fade out.
    v = linspace(1.0, 0.1, 12);

    play(move_to(153, 1), e7_hd, e6_hd * vv, e5, e4_hd);
    play(move_to(153, 2), e5 * v[1]);
    play(move_to(153, 3), e5 * v[2]);

    play(move_to(154, 1), e5 * v[3]);
    play(move_to(154, 2), e5 * v[4]);
    play(move_to(154, 3), e5 * v[5]);

    play(move_to(155, 1), e5 * v[6]);
    play(move_to(155, 2), e5 * v[7]);
    play(move_to(155, 3), e5 * v[8]);

    play(move_to(156, 1), e5 * v[9]);
    play(move_to(156, 2), e5 * v[10]);
    play(move_to(156, 3), e5 * v[11]);

    //-------------------------------------------------------------------------
    // Finish up.

    auto dt = Toc();

    cout << "\nRendering took: " << dt
         << "\nFinishing up." << std::endl;

//~    auto t0 = move_to(92);
//~    auto t1 = move_to(111);

//~    out = out.substream(t0, t1 - t0);
#endif
    //-------------------------------------------------------------------------
    // Pad with silence, filter, save, play.

    out = gen.silence(1.0) << out << gen.silence(3.0);

//~    out = filter.filter(out);
    out = reverb.filter(out);

    out.normalize();
    out *= 0.666;

    out >> (use_cello
        ? "interstellar-theme-cello.wav" : "interstellar-theme.wav");

    AudioPlayback pb(sr, 2, 16);
    out >> pb;

    return 0;
}

