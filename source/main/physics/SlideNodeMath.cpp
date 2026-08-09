/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2009 Christopher Ritchey
    Copyright 2018 Petr Ohlidal

    For more information, see http://www.rigsofrods.org/

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.

    Rigs of Rods is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with Rigs of Rods. If not, see <http://www.gnu.org/licenses/>.
*/

#include "SlideNodeMath.h"

#include <algorithm>

RoR::Vec3 RoR::NearestPointOnLine(const Vec3& pt1, const Vec3& pt2, const Vec3& tp)
{
    Vec3 a = tp - pt1;
    Vec3 b = pt2 - pt1;
    float len = b.normalise();

    len = std::max(0.0f, std::min(a.dotProduct(b), len));

    return pt1 + b * len;
}
