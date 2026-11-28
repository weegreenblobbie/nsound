//-----------------------------------------------------------------------------
//
//  $Id: Pulse.cc 874 2014-09-08 02:21:29Z weegreenblobbie $
//
//  Copyright (c) 2004-2006 Nick Hilton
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
//  along with this program; if not, write to the Free Software
//  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
//
//-----------------------------------------------------------------------------


#include <Nsound/Buffer.h>
#include <Nsound/Pulse.h>
#include <Nsound/Sawtooth.h>

#include <algorithm>

using namespace Nsound;

Pulse::
Pulse(
    const float64 & sample_rate,
    const float64 & pulse_width,
    const PulseUnits & units,
    const int32 n_harmonics)
    :
    Generator(sample_rate),
    pulse_width_(pulse_width),
    units_(units)
{
    // The wave table is one wavelength of a sawtooth, which is what a
    // sawtooth plays in a second at 1 Hz.
    Sawtooth sawtooth(sample_rate, n_harmonics);

    ctor(sample_rate, sawtooth.generate(1.0, 1.0));
}

float64
Pulse::
generate(const float64 & frequency)
{
    return generate2(frequency, pulse_width_);
}

float64
Pulse::
generate2(const float64 & frequency, const float64 & pulse_width)
{
    restartIfSynced();

    // The pulse width as a fraction of the wavelength.
    float64 width = pulse_width;

    if(units_ == PULSE_SECONDS)
    {
        width *= frequency;
    }

    width = std::clamp(width, 0.0, 1.0);

    // The nearest samples of the sawtooth, now and a pulse width ago.
    float64 now = position_ + 0.5;
    float64 before = now - width * sample_rate_;

    while(now >= sample_rate_) now -= sample_rate_;
    while(before < 0.0)        before += sample_rate_;
    while(before >= sample_rate_) before -= sample_rate_;

    float64 sample = 0.5 * (
        (*waveform_)[static_cast<uint32>(now)]
        - (*waveform_)[static_cast<uint32>(before)]);

    position_ += frequency;

    while(position_ >= sample_rate_) position_ -= sample_rate_;
    while(position_ <  0)            position_ += sample_rate_;

    advanceSync(frequency);

    return sample;
}


// :mode=c++: jEdit modeline
