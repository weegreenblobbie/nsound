//-----------------------------------------------------------------------------
//
//  A real-time cello, made from fitted recordings.
//
//-----------------------------------------------------------------------------
#pragma once

#include <Nsound/FFTransform.h>
#include <Nsound/Instrument.h>

#include <random>
#include <string>
#include <vector>

namespace Nsound
{

class AudioStream;
class Buffer;
struct CelloNote;

//-----------------------------------------------------------------------------
//! A real-time, one note, bowed cello: additive synthesis of harmonics and
//! noise fitted to recordings of the University of Iowa's cello, a note for
//! each semitone from C2 to A5.
//!
//! A pitch between two recorded notes plays both, mixed by how near it is to
//! each, one outside them plays the nearest.  A held note plays its recording's
//! attack, then wanders about its steady sound, blending from one random part
//! of it into another, so it keeps changing and never repeats.  noteOff() plays
//! its release.  The same notes played in the same way sound the same.
//!
//! Start a note with noteOn(), read it a chunk at a time with generate() and
//! let it go with noteOff().
//!
class Cello : public Instrument
{
    public:

    Cello(const float64 & sample_rate);

    //! Starts a note.  If one is still sounding, it fades into the new one.
    //
    //! \param frequency in Hz, above 0 and below half the sample rate
    void noteOn(const float64 & frequency);

    //! Lets the note go, into its release.
    void noteOff();

    //! Glides to another frequency over the next generate().
    void setFrequency(const float64 & frequency);

    //! Returns true when no note is sounding.
    bool isSilent() const { return silent_; }

    //! Returns the next n_samples of sound.
    Buffer generate(const uint32 n_samples);

    //! Silences the note at once.
    void reset();

    //! Plays a few notes.
    AudioStream play() override;

    //! Plays a note lasting duration seconds, which starts over any note that
    //! is sounding.  The note is let go in time for its release to end with
    //! it, a release longer than half the duration is faded out early.
    AudioStream play(
        const float64 & duration, const float64 & frequency) override;

    std::string getInfo() const override;

    private:

    //! The sound at a moment.
    struct Frame
    {
        std::vector<float64> volumes;   //!< each harmonic's
        std::vector<float64> noise;     //!< each band's power
        float64 cents = 0.0;            //!< the pitch's from the note's

        //! Moves amount, 0 to 1, of the way from other to here.
        void fade_from(const Frame & other, float64 amount);
    };

    //! The two recorded notes around a frequency, and how far it is from the
    //! lower to the upper, 0 to 1.
    struct Neighbors
    {
        const CelloNote * low;
        const CelloNote * high;
        float64 amount;
    };

    Neighbors _neighbors(const float64 & frequency) const;

    //! Adds weight of a note's sound at position, in frames, to out, its volume
    //! scaled by gain.
    void _add(
        const CelloNote & note, float64 position, float64 weight, float64 gain,
        Frame & out) const;

    //! Fills target_ with the sound now.
    void _find_target();

    //! Draws the next part of the steady sound to blend into, and how long
    //! the blend after it takes.
    void _wander_on();

    //! Adds a held note's sound time frames after noteOn() to out.
    void _add_held(
        const CelloNote & note, float64 time, float64 weight,
        Frame & out) const;

    //! Adds another window of noise to the ring, with target_'s powers.
    void _add_noise();

    //! The volume of each of a byte's values below its level.
    std::vector<float64> volume_scale_;
    std::vector<float64> noise_scale_;

    //! The noise band of each bin of a window's spectrum, -1 above them all.
    std::vector<int32> bands_;

    std::vector<float64> window_;
    std::vector<float64> ring_;         //!< the noise to come
    uint32 ring_position_ = 0;
    std::mt19937 random_;              //!< the noise's

    //! A held note blends from one part of its steady sound into the next:
    //! from wander_time_, in frames after noteOn(), over steps_[1] frames,
    //! from the part places_[0] picks to places_[1]'s.  steps_[0] and [2] are
    //! the blends before and after.
    std::mt19937 wander_;
    float64 wander_time_ = 0.0;
    float64 steps_[3] = {};
    float64 places_[2] = {};            //!< each 0 to 1
    FFTransform transform_;

    bool silent_ = true;
    bool releasing_ = false;
    uint64 time_ = 0;           //!< samples since noteOn()
    uint64 release_time_ = 0;   //!< samples since noteOff()

    float64 frequency_ = 0.0;           //!< where the last sample was
    float64 target_frequency_ = 0.0;    //!< where it is gliding to
    float64 turned_ = 0.0;              //!< the fundamental's angle

    Frame target_;      //!< where this block of samples heads
    Frame current_;     //!< the last sample's
    Frame step_;        //!< current_'s change each sample

    //! A new note, or a release, fades in from the sound before it.
    Frame faded_;
    uint64 fade_time_ = 0;      //!< samples since the fade started
    bool fading_ = false;
    float64 release_level_ = 0.0;   //!< the loudness when let go

    //! Each harmonic's phase's cosine and sine.
    std::vector<float64> phase_cos_;
    std::vector<float64> phase_sin_;
};

}; // Nsound

// :mode=c++: jEdit modeline
