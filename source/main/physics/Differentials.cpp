/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer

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

#include "Differentials.h"
#include "Language.h"

#include <algorithm>

using namespace RoR;

std::string Differential::GetDifferentialTypeName()
{
    if (m_available_diffs.empty())
        return _L("invalid");

    switch (m_available_diffs[0])
    {
    case SPLIT_DIFF:   return _L("Split");
    case OPEN_DIFF:    return _L("Open");
    case VISCOUS_DIFF: return _L("Viscous");
    case LOCKED_DIFF:  return _L("Locked");
    default:           return _L("invalid");
    }
}
