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

#include "TonemapSRS.h"

#include "Application.h"

// The RTSS umbrella header does not pull these in: FFP_POST_PROCESS lives in
// the FFP render-state header, and Program/ProgramSet are only forward-declared
// until the shader-program headers are included.
#include <RTShaderSystem/OgreShaderFFPRenderState.h>
#include <RTShaderSystem/OgreShaderProgram.h>
#include <RTShaderSystem/OgreShaderProgramSet.h>
#include <RTShaderSystem/OgreShaderFunction.h>

using namespace Ogre;
using namespace Ogre::RTShader;

namespace RoR {

const String TonemapSRS::Type = "Trussline/Tonemap";

static const char* TONEMAP_LIB  = "TrusslineLib_Tonemap";
static const char* TONEMAP_FUNC = "TL_Tonemap";

// Fog (FFP_PS_FOG, 400) is part of the scene radiance and must be tonemapped
// with it; FFPColour writes its sRGB `COLOUR_TRANSFER` into stage 500. Sitting
// between the two is the only correct place, and picking it by *stage* rather
// than by execution order is what makes the ordering robust - FFPColour emits
// into stage 500 from execution order 200, so an execution-order-based choice
// would land on the wrong side of it.
static const int TONEMAP_STAGE = 450;

int TonemapSRS::getExecutionOrder() const
{
    return FFP_POST_PROCESS;
}

void TonemapSRS::copyFrom(const SubRenderState& rhs)
{
    // Stateless apart from resolved parameters, which are per-program.
}

bool TonemapSRS::preAddToRenderState(const RenderState* renderState, Pass* srcPass, Pass* dstPass)
{
    if (!App::gfx_tonemap->getBool())
        return false;

    // Passes with lighting off are overlays, emissive layers and UI-ish
    // surfaces that are authored at their final value - tonemapping them would
    // darken exactly the things meant to read as bright.
    return srcPass->getLightingEnabled();
}

bool TonemapSRS::resolveParameters(ProgramSet* programSet)
{
    Program* psProgram = programSet->getCpuProgram(GPT_FRAGMENT_PROGRAM);
    Function* psMain = psProgram->getEntryPointFunction();

    m_params = psProgram->resolveParameter(GCT_FLOAT4, "tl_tonemap_params");
    m_out_diffuse = psMain->resolveOutputParameter(Parameter::SPC_COLOR_DIFFUSE);

    return m_params && m_out_diffuse;
}

bool TonemapSRS::resolveDependencies(ProgramSet* programSet)
{
    Program* psProgram = programSet->getCpuProgram(GPT_FRAGMENT_PROGRAM);
    psProgram->addDependency(TONEMAP_LIB);
    return true;
}

bool TonemapSRS::addFunctionInvocations(ProgramSet* programSet)
{
    Program* psProgram = programSet->getCpuProgram(GPT_FRAGMENT_PROGRAM);
    Function* psMain = psProgram->getEntryPointFunction();

    psMain->getStage(TONEMAP_STAGE)
        .callFunction(TONEMAP_FUNC, {In(m_params), InOut(m_out_diffuse)});

    return true;
}

void TonemapSRS::updateGpuProgramsParams(Renderable* rend, const Pass* pass,
                                         const AutoParamDataSource* source,
                                         const LightList* pLightList)
{
    if (!m_params)
        return;

    // Read live so the settings sliders take effect without a scheme rebuild.
    m_params->setGpuParameter(Ogre::Vector4(
        App::gfx_tonemap_exposure->getFloat(),
        App::gfx_tonemap_grade->getFloat(),
        App::gfx_tonemap_saturation->getFloat(),
        0.f));
}

} // namespace RoR
