//-----------------------------------------------------------------------------
//
//  $Id: Pulse.h 875 2014-09-27 22:25:13Z weegreenblobbie $
//
//  Nsound is a C++ library and Python module for audio synthesis featuring
//  dynamic digital filters. Nsound lets you easily shape waveforms and write
//  to disk or plot them. Nsound aims to be as powerful as Csound but easy to
//  use.
//
//  Copyright (c) 2010-Present Nick Hilton
//
//  weegreenblobbie2_gmail_com (replace '_' with '@' and '.')
//
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//
//  This program is free software; you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation; either version 2 of the License, or
//  (at your option) any later version.
//
//  This program is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//  GNU Library General Public License for more details.
//
//  You should have received a copy of the GNU General Public License
#pragma once

#include <Nsound/Generator.h>

namespace Nsound
{

class Buffer;

//-----------------------------------------------------------------------------
//! A band limited Pulse Generator.
//!
//! Each wavelength is high for the pulse width and low for the rest of it.
//! The pulse is drawn from a limited number of sine harmonics, so its flat
//! parts ripple, and it is centered on zero: for a width of \f$w\f$ wavelengths
//! it is near \f$1 - w\f$ when high and \f$-w\f$ when low.
//!
//! It is the difference of two sawtooth waves, one delayed by the pulse width,
//! \f[ y(t) = \frac{saw(t) - saw(t - w)}{2} \f]
//! so the width can change on every sample.  The harmonics above half the
//! sample rate alias, keep n_harmonics times the frequency below it.
//!
class Pulse : public Generator
{
    public:

    enum PulseUnits
    {
        PULSE_SECONDS,
        PULSE_PERCENT, // fraction of the wavelength, 0 to 1
    };

    //! Creates a new Pulse Generator.
    //
    //! \param sample_rate the number of samples per second to generate
    //! \param pulse_width either a time in seconds or a fraction of the
    //!                    wavelength, a width of nothing or of the whole
    //!                    wavelength or more is silent
    //! \param units the units pulse_width is in, PULSE_SECONDS or
    //!              PULSE_PERCENT
    //! \param n_harmonics the number of sine harmonics the pulse is drawn from
    Pulse(
        const float64 & sample_rate,
        const float64 & pulse_width,
        const PulseUnits & units,
        const int32 n_harmonics);

    //! Sets the units of the pulse widths.
    //
    //! \param units PULSE_SECONDS or PULSE_PERCENT
    void
    setUnits(const PulseUnits & units)
    {units_ = units;};

    using Generator::generate;
    using Generator::generate2;

    //! Returns the next sample, with the pulse width given at creation.
    //
    //! \param frequency \f$\left(f\right)\f$ the frequency in Hz
    float64
    generate(const float64 & frequency) override;

    //! Returns the next sample.
    //
    //! \param frequency \f$\left(f\right)\f$ the frequency in Hz
    //! \param pulse_width \f$\left(pw\right)\f$ the pulse width in PulseUnits
    float64
    generate2(
        const float64 & frequency,
        const float64 & pulse_width) override;

    protected:

    float64    pulse_width_; //! The default pulse width to use.
    PulseUnits units_;       //! The units the pulse width is in.

};

};


// :mode=c++: jEdit modeline
