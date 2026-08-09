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

#pragma once

#include <RTShaderSystem/OgreRTShaderSystem.h>

namespace RoR {

/// @addtogroup Gfx
/// @{

/// ACES-approximate tonemapping and mild colour grading, injected into every
/// material generated under the RTSS shadergen scheme (ROADMAP 6.4).
///
/// Deliberately *not* a full-screen post pass. A conventional tonemap/bloom
/// chain needs an offscreen render target and a blit back, and that extra
/// bandwidth pass is what ROADMAP 6.1's TBDR rules rule out on a tiler - the
/// same reasoning that deferred dynamic resolution scaling in V-129. Done here
/// it is a few ALU ops inside a pass that was already running, and reads no
/// additional memory.
class TonemapSRS : public Ogre::RTShader::SubRenderState
{
public:

    static const Ogre::String Type;

    const Ogre::String&  getType() const override { return Type; }
    int                  getExecutionOrder() const override;
    void                 copyFrom(const Ogre::RTShader::SubRenderState& rhs) override;
    bool                 preAddToRenderState(const Ogre::RTShader::RenderState* renderState,
                                             Ogre::Pass* srcPass, Ogre::Pass* dstPass) override;
    void                 updateGpuProgramsParams(Ogre::Renderable* rend, const Ogre::Pass* pass,
                                                 const Ogre::AutoParamDataSource* source,
                                                 const Ogre::LightList* pLightList) override;

protected:

    bool                 resolveParameters(Ogre::RTShader::ProgramSet* programSet) override;
    bool                 resolveDependencies(Ogre::RTShader::ProgramSet* programSet) override;
    bool                 addFunctionInvocations(Ogre::RTShader::ProgramSet* programSet) override;

private:

    Ogre::RTShader::UniformParameterPtr  m_params;      //!< x=exposure, y=grade, z=saturation
    Ogre::RTShader::ParameterPtr         m_out_diffuse;
};

/// Factory so the scheme can create the state; no script syntax is exposed,
/// because this is applied wholesale to the scheme rather than per material.
class TonemapSRSFactory : public Ogre::RTShader::SubRenderStateFactory
{
public:
    const Ogre::String& getType() const override { return TonemapSRS::Type; }

protected:
    Ogre::RTShader::SubRenderState* createInstanceImpl() override { return OGRE_NEW TonemapSRS; }
};

/// @} // addtogroup Gfx

} // namespace RoR
