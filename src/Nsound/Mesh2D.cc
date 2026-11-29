//-----------------------------------------------------------------------------
//
//  $Id: Mesh2D.cc 904 2015-06-15 03:26:19Z weegreenblobbie $
//
//  Copyright (c) 2008 Nick Hilton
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

#include <Nsound/AudioStream.h>
#include <Nsound/Buffer.h>
#include <Nsound/Generator.h>
#include <Nsound/Mesh2D.h>
#include <Nsound/MeshJunction.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace Nsound;

using std::cout;
using std::cerr;
using std::endl;

//-----------------------------------------------------------------------------
Mesh2D::
Mesh2D(
    const float64 & sample_rate,
    uint32 width,
    uint32 height,
    const float64 & leak_gain,
    const float64 & tau,
    const float64 & delta,
    const float64 & gamma)
    :
    sample_rate_(sample_rate),
    X_(width),
    Y_(height),
    leak_gain_(leak_gain),
    tau_(tau),
    delta_(delta),
    gamma_(gamma)
{
    // Range check
    if(tau_ < 0.0)
    {
        tau_ = 1e-6;
    }
    else if(tau_ > 0.5)
    {
        tau_ = 0.5;
    }

    M_ASSERT_VALUE(X_, >, 0);
    M_ASSERT_VALUE(Y_, >, 0);

    allocMemory();
}

//-----------------------------------------------------------------------------
Mesh2D::
Mesh2D(const Mesh2D & copy)
{
    *this = copy;
}

void
Mesh2D::
allocMemory()
{
    // Sized once, the neighbors point into it.
    mesh_.reserve(X_ * Y_);

    // Allocate new MeshJunctions
    for(uint32 i = 0; i < X_ * Y_; ++i)
    {
        mesh_.emplace_back(leak_gain_, tau_, delta_, gamma_);
    }

    // Set neighbors.
    for(uint32 x = 0; x < X_; ++x)
    {
        for(uint32 y = 0; y < Y_; ++y)
        {
            // Set north neighbor.
            if(y + 1 < Y_)
            {
                mesh(x,y)->setNeighborNorth(mesh(x,y+1));
            }

            // Set south neighbor.
            if(y >= 1)
            {
                mesh(x,y)->setNeighborSouth(mesh(x,y-1));
            }

            // Set east neighbor.
            if(x + 1 < X_)
            {
                mesh(x,y)->setNeighborEast(mesh(x+1,y));
            }

            // Set west neighbor.
            if(x >= 1)
            {
                mesh(x,y)->setNeighborWest(mesh(x-1,y));
            }
        }
    }

    // Set the center pointer.
    center_ = mesh(X_ / 2, Y_ / 2);
}

void
Mesh2D::
clear()
{
    for(uint32 i = 0; i < X_ * Y_; ++i)
    {
        mesh_[i].clear();
    }
}

void
Mesh2D::
freeMemory()
{
    mesh_.clear();
}

float64
Mesh2D::
getEnergy() const
{
    float64 energy = 0.0;

    for(uint32 i = 0; i < X_ * Y_; ++i)
    {
        float64 v = mesh_[i].getVelocity();
        energy +=  v * v;
    }

    return energy / static_cast<float64>(X_ * Y_);
}

//-----------------------------------------------------------------------------
MeshJunction *
Mesh2D::
mesh(uint32 x, uint32 y)
{
    // -----------------
    // || array index ||
    // ||  x, y       ||
    // -----------------

    // -----------------------
    // ||  9  || 10  || 11  ||
    // || 0,3 || 1,3 || 2,3 ||
    // -----------------------
    // ||  6  ||  7  ||  8  ||
    // || 0,2 || 1,2 || 2,2 ||
    // -----------------------
    // ||  3  ||  4  ||  5  ||
    // || 0,1 || 1,1 || 2,1 ||
    // -----------------------
    // ||  0  ||  1  ||  2  ||
    // || 0,0 || 1,0 || 2,0 ||
    // -----------------------

    return &mesh_[y * X_ + x];
}

//-----------------------------------------------------------------------------
Mesh2D &
Mesh2D::
operator=(const Mesh2D & rhs)
{
    if(this == & rhs)
    {
        return *this;
    }

    leak_gain_ = rhs.leak_gain_;
    tau_       = rhs.tau_;
    delta_     = rhs.delta_;
    gamma_     = rhs.gamma_;

    freeMemory();

    X_ = rhs.X_;
    Y_ = rhs.Y_;

    allocMemory();

    // The junctions' state, their neighbors are this mesh's.
    for(uint32 i = 0; i < X_ * Y_; ++i)
    {
        mesh_[i] = rhs.mesh_[i];
    }

    sample_rate_ = rhs.sample_rate_;
    dump_mesh_   = rhs.dump_mesh_;
    dirname_     = rhs.dirname_;
    prefix_      = rhs.prefix_;

    return *this;
}

Buffer
Mesh2D::
strike(
    const Buffer & x_pos,
    const Buffer & y_pos,
    const Buffer & velocity)
{
    Buffer output;

    uint32 x_size = x_pos.getLength();
    uint32 y_size = y_pos.getLength();

    for(uint32 i = 0; i < velocity.getLength(); ++i)
    {
        output << tick(x_pos[i % x_size], y_pos[i % y_size], velocity[i]);
    }

    return output;
}

void
Mesh2D::
writeMeshMap()
{
    if(!dump_mesh_)
    {
        return;
    }

    std::stringstream ss;

    ss << dirname_ << "/" << prefix_ << "_map.txt";

    FILE * f_out = fopen(ss.str().c_str(), "w");

    if(!f_out)
    {
        M_THROW("Unable to open '" << ss.str().c_str() << "' for writing.");
        return;
    }

    for(int32 y = Y_ - 1; y >= 0; --y)
    {
        for(uint32 x = 0; x < X_; ++x)
        {
            if(mesh(x,y) != nullptr)
            {
                fprintf(f_out, " %5d", x + y * X_);
            }
            else
            {
                fprintf(f_out, " -1");
            }
        }
        fprintf(f_out, "\n");
    }
    fclose(f_out);
}


std::ofstream
Mesh2D::
openMeshFile() const
{
    std::ofstream out;

    if(!dump_mesh_)
    {
        return out;
    }

    std::stringstream ss;

    ss << dirname_ << "/" << prefix_ << ".txt";

    out.open(ss.str());

    if(!out)
    {
        M_THROW("Unable to open '" << ss.str().c_str() << "' for writing.");
    }

    return out;
}

void
Mesh2D::
writeMeshLine(std::ostream & out)
{
    if(!dump_mesh_)
    {
        return;
    }

    out << std::fixed << std::setprecision(3);

    for(int32 y = Y_ - 1; y >= 0; --y)
    {
        for(uint32 x = 0; x < X_; ++x)
        {
            out << std::setw(6) << mesh(x,y)->getVelocity() << " ";
        }
    }
    out << "\n";
}

void
Mesh2D::
setMeshDumping(
    boolean flag,
    const std::string & dirname,
    const std::string & prefix)
{
    dump_mesh_ = flag;
    dirname_ = dirname;
    prefix_ = prefix;
}

Buffer
Mesh2D::
strike(
    const float64 & x_pos,
    const float64 & y_pos,
    const float64 & velocity)
{
    Buffer output;

    clear();

    output << tick(x_pos, y_pos, velocity);

    writeMeshMap();

    // Open for the whole strike: opening it for each line is slow.
    std::ofstream mesh_file = openMeshFile();

    writeMeshLine(mesh_file);

    for(uint32 i = 0; i < 44100; ++i)
    {
        output << tick(x_pos, y_pos, 0.0);

        writeMeshLine(mesh_file);

        center_->getVelocity();
    }

    // Shape the attack
    Generator gen(sample_rate_);

    Buffer attack = gen.drawLine(0.0025, 0.0, 1.0);

    return output * attack;
}

float64
Mesh2D::
tick(
    const float64 & x_pos,
    const float64 & y_pos,
    const float64 & velocity)
{

    // The mesh spans 0 to 0.5 (see dx below).
    float64 x_strike = x_pos * 0.5;
    float64 y_strike = y_pos * 0.5;

    if(velocity > 0.0)
    {
        float64 dx = 0.5 / (X_ - 1);


        for(uint32 x = 2; x < X_; ++x)
        {
            for(uint32 y = 2; y < Y_; ++y)
            {
                float64 x_pos = (static_cast<float64>(x) - 1.0) * dx;
                float64 y_pos = (static_cast<float64>(y) - 1.0) * dx;

                float64 xx = x_pos - x_strike;
                xx *= xx;

                float64 yy = y_pos - y_strike;
                yy *= yy;

                float64 power = velocity * std::exp(-200.0 * (xx + yy));

                mesh(x, y)->strike(power);
            }
        }
    }

    for(uint32 i = 0; i < X_ * Y_; ++i)
    {
        mesh_[i].saveState();
    }

    for(uint32 i = 0; i < X_ * Y_; ++i)
    {
        mesh_[i].updateVelocity();
    }

    return center_->getVelocity();
}


