/*
    This source file is part of Rigs of Rods
    Copyright 2013-2020 Petr Ohlidal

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

/// @file
/// Standalone-build declarations for the OGRE names that simulation headers
/// hold by pointer or smart pointer. Only meaningful under
/// `TL_SOLVER_STANDALONE`; application builds get the real declarations from
/// OGRE itself and must never include this in a translation unit that also
/// sees real OGRE headers (the declarations would collide).

#pragma once

#ifdef TL_SOLVER_STANDALONE

#include <memory>
#include <string>

namespace Ogre {

class SceneNode;
class BillboardSet;
class Light;
class Entity;
class Material;
class Mesh;
class SubMesh;
class VertexDeclaration;
class HardwareVertexBuffer;
class ParticleSystem;
class Quaternion;
class Timer;

// Vector3 is a typedef in OGRE 14; this matches its shape so pointer and
// by-value *declarations* type-check. No definition exists standalone.
template <int dims, typename T> class Vector;
typedef float Real;
typedef Vector<2, Real> Vector2;
typedef Vector<3, Real> Vector3;

typedef std::string String;
template <typename T> using SharedPtr = std::shared_ptr<T>;
typedef SharedPtr<Material> MaterialPtr;
typedef SharedPtr<Mesh> MeshPtr;
typedef SharedPtr<HardwareVertexBuffer> HardwareVertexBufferSharedPtr;

} // namespace Ogre

#endif // TL_SOLVER_STANDALONE
