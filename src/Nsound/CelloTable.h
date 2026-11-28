//-----------------------------------------------------------------------------
//
//  The layout of Nsound::Cello's table of fitted notes, CelloTable.cc, which
//  src/examples/make_cello_table.py makes.
//
//-----------------------------------------------------------------------------
#pragma once

#include <Nsound/Nsound.h>

namespace Nsound
{

//! A fitted note: its values at frames a fixed time apart.  The frames before
//! sustain_start are its attack, those from there to release_start its steady
//! sound, to be played in any order while it is held, and the rest are its
//! release, the last one silent.
struct CelloNote
{
    float64 frequency;          //!< Hz
    uint32  n_harmonics;
    uint32  n_frames;
    uint32  sustain_start;
    uint32  release_start;
    float64 level;              //!< the volume of byte 255
    float64 noise_level;        //!< the noise power of byte 255

    //! Each frame's harmonics' volumes below level, 0 silent.
    const uint8 * volumes;
    //! Each frame's noise powers below noise_level, by band, 0 silent.
    const uint8 * noise;
    //! Each frame's pitch, in cents from frequency.
    const int8 * cents;
    //! Each harmonic's phase, 256 a turn.
    const uint8 * phases;
};

struct CelloTable
{
    const CelloNote * notes;    //!< from the lowest
    uint32  n_notes;
    float64 frame_seconds;
    float64 volume_step_db;     //!< between a volume's bytes
    float64 noise_step_db;      //!< between a noise power's

    //! The frequencies each noise band starts at, then the last one ends at.
    const float64 * band_edges;
    uint32  n_bands;

    //! The noise's powers are the mean ones of the spectra of noise_window
    //! samples at sample_rate, in a Hann window.
    float64 sample_rate;
    uint32  noise_window;
};

extern const CelloTable cello_table;

}; // Nsound

// :mode=c++: jEdit modeline
