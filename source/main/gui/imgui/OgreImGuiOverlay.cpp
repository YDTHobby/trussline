// This file is part of the OGRE project.
// It is subject to the license terms in the LICENSE file found in the top-level directory
// of this distribution and at https://www.ogre3d.org/licensing.

#include <imgui.h>
#include <imgui_internal.h>

#include <OgreImGuiOverlay.h>
#include <OgreHardwareBufferManager.h>
#include <OgreHardwarePixelBuffer.h>
#include <OgreRenderSystem.h>
#include <OgreTextureManager.h>
#include <OgreMaterialManager.h>
#include <OgreOverlayManager.h>
#include <OgreFontManager.h>
#include <OgreTechnique.h>
#include <OgreTextureUnitState.h>
#include <OgreFont.h>
#include <OgreRenderQueue.h>
#include <OgreFrameListener.h>
#include <OgreLogManager.h>
#include <OgreRoot.h>
#include <OgreStringConverter.h>

#include "MobileUi.h"

#ifdef __ANDROID__
#    include "AndroidMain.h"
#    include <android/input.h>
#endif

namespace Ogre
{

#ifdef __ANDROID__
namespace
{
bool s_android_text_active = false;
ImGuiID s_android_text_widget = 0;
int s_pending_cursor_bytes = -1;
int s_pending_selection_start_bytes = -1;
bool s_synthetic_backspace = false;

std::string GetActiveTextUtf8(const ImGuiInputTextState& state)
{
    std::string text(static_cast<size_t>(state.CurLenW) * 4 + 1, '\0');
    const int length = ImTextStrToUtf8(&text[0], static_cast<int>(text.size()),
            state.TextW.Data, state.TextW.Data + state.CurLenW);
    text.resize(static_cast<size_t>(length));
    return text;
}

int Utf8ByteOffsetToCharacter(const std::string& text, int byte_offset)
{
    const int clamped = std::max(0, std::min(byte_offset, static_cast<int>(text.size())));
    return ImTextCountCharsFromUtf8(text.c_str(), text.c_str() + clamped);
}

void UpdateAndroidTextInput(ImGuiIO& io)
{
    const int backspace_key = io.KeyMap[ImGuiKey_Backspace];
    if (s_synthetic_backspace && backspace_key >= 0 && backspace_key < IM_ARRAYSIZE(io.KeysDown))
    {
        io.KeysDown[backspace_key] = RoR::AndroidIsKeyDown(AKEYCODE_DEL);
        s_synthetic_backspace = false;
    }

    ImGuiContext* context = ImGui::GetCurrentContext();
    ImGuiInputTextState* state = context != nullptr ? &context->InputTextState : nullptr;
    const bool wants_text = io.WantTextInput && state != nullptr && state->ID != 0;
    if (!wants_text)
    {
        if (s_android_text_active)
        {
            RoR::AndroidTextInputState empty;
            RoR::AndroidSetTextInputActive(false, empty);
        }
        s_android_text_active = false;
        s_android_text_widget = 0;
        s_pending_cursor_bytes = -1;
        s_pending_selection_start_bytes = -1;
        return;
    }

    std::string current_text = GetActiveTextUtf8(*state);
    if (s_pending_cursor_bytes >= 0)
    {
        state->Stb.cursor = Utf8ByteOffsetToCharacter(current_text, s_pending_cursor_bytes);
        state->Stb.select_start = Utf8ByteOffsetToCharacter(
                current_text, s_pending_selection_start_bytes);
        state->Stb.select_end = state->Stb.cursor;
        state->CursorClamp();
        s_pending_cursor_bytes = -1;
        s_pending_selection_start_bytes = -1;
    }

    if (!s_android_text_active || s_android_text_widget != state->ID)
    {
        RoR::AndroidTextInputState initial;
        initial.text = current_text;
        initial.selection_start = ImTextCountUtf8BytesFromStr(
                state->TextW.Data, state->TextW.Data + state->Stb.select_start);
        initial.selection_end = ImTextCountUtf8BytesFromStr(
                state->TextW.Data, state->TextW.Data + state->Stb.cursor);
        RoR::AndroidSetTextInputActive(true, initial);
        s_android_text_active = true;
        s_android_text_widget = state->ID;
    }

    RoR::AndroidTextInputState incoming;
    if (RoR::AndroidConsumeTextInputState(incoming) && incoming.text != current_text)
    {
        // Dear ImGui owns its edit buffer. Replace its current selection through
        // the ordinary character queue so callbacks and capacity filters still
        // run, while Game Text Input remains the composition/selection owner.
        state->SelectAll();
        if (incoming.text.empty())
        {
            if (backspace_key >= 0 && backspace_key < IM_ARRAYSIZE(io.KeysDown))
            {
                io.KeysDown[backspace_key] = true;
                s_synthetic_backspace = true;
            }
        }
        else
        {
            io.AddInputCharactersUTF8(incoming.text.c_str());
        }
        s_pending_selection_start_bytes = incoming.selection_start;
        s_pending_cursor_bytes = incoming.selection_end;
    }
}

void UpdateAndroidKeyboard(ImGuiIO& io)
{
    struct KeyBinding
    {
        ImGuiKey imgui_key;
        int32_t android_key;
    };
    static const KeyBinding bindings[] = {
        { ImGuiKey_Tab, AKEYCODE_TAB },
        { ImGuiKey_LeftArrow, AKEYCODE_DPAD_LEFT },
        { ImGuiKey_RightArrow, AKEYCODE_DPAD_RIGHT },
        { ImGuiKey_UpArrow, AKEYCODE_DPAD_UP },
        { ImGuiKey_DownArrow, AKEYCODE_DPAD_DOWN },
        { ImGuiKey_PageUp, AKEYCODE_PAGE_UP },
        { ImGuiKey_PageDown, AKEYCODE_PAGE_DOWN },
        { ImGuiKey_Home, AKEYCODE_MOVE_HOME },
        { ImGuiKey_End, AKEYCODE_MOVE_END },
        { ImGuiKey_Delete, AKEYCODE_FORWARD_DEL },
        { ImGuiKey_Backspace, AKEYCODE_DEL },
        { ImGuiKey_Enter, AKEYCODE_ENTER },
        { ImGuiKey_Escape, AKEYCODE_ESCAPE },
        { ImGuiKey_A, AKEYCODE_A },
        { ImGuiKey_C, AKEYCODE_C },
        { ImGuiKey_V, AKEYCODE_V },
        { ImGuiKey_X, AKEYCODE_X },
        { ImGuiKey_Y, AKEYCODE_Y },
        { ImGuiKey_Z, AKEYCODE_Z },
        { ImGuiKey_KeyPad0, AKEYCODE_NUMPAD_0 },
        { ImGuiKey_KeyPad1, AKEYCODE_NUMPAD_1 },
        { ImGuiKey_KeyPad2, AKEYCODE_NUMPAD_2 },
        { ImGuiKey_KeyPad3, AKEYCODE_NUMPAD_3 },
        { ImGuiKey_KeyPad4, AKEYCODE_NUMPAD_4 },
        { ImGuiKey_KeyPad5, AKEYCODE_NUMPAD_5 },
        { ImGuiKey_KeyPad6, AKEYCODE_NUMPAD_6 },
        { ImGuiKey_KeyPad7, AKEYCODE_NUMPAD_7 },
        { ImGuiKey_KeyPad8, AKEYCODE_NUMPAD_8 },
        { ImGuiKey_KeyPad9, AKEYCODE_NUMPAD_9 },
        { ImGuiKey_Slash, AKEYCODE_SLASH },
    };
    for (const KeyBinding& binding : bindings)
    {
        const int mapped = io.KeyMap[binding.imgui_key];
        if (mapped >= 0 && mapped < IM_ARRAYSIZE(io.KeysDown))
            io.KeysDown[mapped] = RoR::AndroidIsKeyDown(binding.android_key);
    }
    io.KeyShift = RoR::AndroidIsKeyDown(AKEYCODE_SHIFT_LEFT) ||
        RoR::AndroidIsKeyDown(AKEYCODE_SHIFT_RIGHT);
    io.KeyCtrl = RoR::AndroidIsKeyDown(AKEYCODE_CTRL_LEFT) ||
        RoR::AndroidIsKeyDown(AKEYCODE_CTRL_RIGHT);
    io.KeyAlt = RoR::AndroidIsKeyDown(AKEYCODE_ALT_LEFT) ||
        RoR::AndroidIsKeyDown(AKEYCODE_ALT_RIGHT);
    io.KeySuper = RoR::AndroidIsKeyDown(AKEYCODE_META_LEFT) ||
        RoR::AndroidIsKeyDown(AKEYCODE_META_RIGHT);
}

void UpdateAndroidGamepad(ImGuiIO& io)
{
    RoR::AndroidGamepadUiState gamepad;
    RoR::AndroidGetGamepadUiState(gamepad);
    if (gamepad.connected)
        io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    else
        io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;

    io.NavInputs[ImGuiNavInput_Activate] = gamepad.activate;
    io.NavInputs[ImGuiNavInput_Cancel] = gamepad.cancel;
    io.NavInputs[ImGuiNavInput_Input] = gamepad.input;
    io.NavInputs[ImGuiNavInput_Menu] = gamepad.menu;
    io.NavInputs[ImGuiNavInput_DpadLeft] = gamepad.dpad_left;
    io.NavInputs[ImGuiNavInput_DpadRight] = gamepad.dpad_right;
    io.NavInputs[ImGuiNavInput_DpadUp] = gamepad.dpad_up;
    io.NavInputs[ImGuiNavInput_DpadDown] = gamepad.dpad_down;
    io.NavInputs[ImGuiNavInput_LStickLeft] = gamepad.stick_left;
    io.NavInputs[ImGuiNavInput_LStickRight] = gamepad.stick_right;
    io.NavInputs[ImGuiNavInput_LStickUp] = gamepad.stick_up;
    io.NavInputs[ImGuiNavInput_LStickDown] = gamepad.stick_down;
    io.NavInputs[ImGuiNavInput_FocusPrev] = gamepad.focus_previous;
    io.NavInputs[ImGuiNavInput_FocusNext] = gamepad.focus_next;
    io.NavInputs[ImGuiNavInput_TweakSlow] = gamepad.focus_previous;
    io.NavInputs[ImGuiNavInput_TweakFast] = gamepad.focus_next;
}
} // namespace
#endif

ImGuiOverlay* ImGuiOverlay::s_instance = nullptr;

ImGuiOverlay::ImGuiOverlay() : Overlay("ImGuiOverlay")
{
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();

    io.BackendPlatformName = "OGRE";
    s_instance = this;
}
ImGuiOverlay::~ImGuiOverlay()
{
    if (s_instance == this)
        s_instance = nullptr;
    ImGui::DestroyContext();
}

void ImGuiOverlay::initialise()
{
    if (!mInitialised)
    {
        mRenderable.initialise();
        mCodePointRanges.clear();
    }
    mInitialised = true;
}

//-----------------------------------------------------------------------------------
void ImGuiOverlay::_findVisibleObjects(Camera* cam, RenderQueue* queue, Viewport* vp)
{
    if (!mVisible)
        return;

    mRenderable._update();
    queue->addRenderable(&mRenderable, RENDER_QUEUE_OVERLAY, mZOrder * 100);
}
//-----------------------------------------------------------------------------------
void ImGuiOverlay::ImGUIRenderable::createMaterial()
{
    mMaterial = MaterialManager::getSingleton().create("ImGui/material", RGN_INTERNAL);
    Pass* mPass = mMaterial->getTechnique(0)->getPass(0);
    mPass->setCullingMode(CULL_NONE);
    mPass->setVertexColourTracking(TVC_DIFFUSE);
    mPass->setSceneBlending(SBT_TRANSPARENT_ALPHA);
    mPass->setSeparateSceneBlendingOperation(SBO_ADD, SBO_ADD);
    mPass->setSeparateSceneBlending(SBF_SOURCE_ALPHA, SBF_ONE_MINUS_SOURCE_ALPHA,
                                    SBF_ONE_MINUS_SOURCE_ALPHA, SBF_ZERO);

    TextureUnitState* mTexUnit = mPass->createTextureUnitState();
    mTexUnit->setTexture(mFontTex);
    // Bilinear, not TFO_NONE. Dear ImGui packs each glyph three times wider than
    // it is drawn (ImFontConfig::OversampleH defaults to 3) with a horizontal
    // prefilter, and emits UVs that map that 3x bitmap onto a 1x quad - the
    // design assumes a linear sampler, which is what every upstream ImGui
    // backend uses. Point-sampling it takes one texel in three and delivered the
    // prefilter's softness with none of its benefit, at every size including the
    // ones that were geometrically 1:1. This was the larger half of "the UI
    // looks blurry" (owner report).
    mTexUnit->setTextureFiltering(TFO_BILINEAR);

    mMaterial->load();
    mMaterial->setLightingEnabled(false);
    mMaterial->setDepthCheckEnabled(false);
}

ImFont* ImGuiOverlay::addFont(const String& name, const String& group)
{
    FontPtr font = FontManager::getSingleton().getByName(name, group);
    OgreAssert(font, "font does not exist");
    OgreAssert(font->getType() == FT_TRUETYPE, "font must be of FT_TRUETYPE");
    DataStreamPtr dataStreamPtr =
        ResourceGroupManager::getSingleton().openResource(font->getSource(), font->getGroup());
    MemoryDataStream ttfchunk(dataStreamPtr, false); // transfer ownership to imgui

    // convert codepoint ranges for imgui
    CodePointRange cprange;
    for (const auto& r : font->getCodePointRangeList())
    {
        cprange.push_back(r.first);
        cprange.push_back(r.second);
    }

    ImGuiIO& io = ImGui::GetIO();
    const ImWchar* cprangePtr = io.Fonts->GetGlyphRangesAll();
    if (!cprange.empty())
    {
        cprange.push_back(0); // terminate
        mCodePointRanges.push_back(cprange);
        // ptr must persist until createFontTexture
        cprangePtr = mCodePointRanges.back().data();
    }

    ImFontConfig cfg;
    strncpy(cfg.Name, name.c_str(), 40);
    return io.Fonts->AddFontFromMemoryTTF(ttfchunk.getPtr(), (int)ttfchunk.size(), font->getTrueTypeSize(), &cfg,
                                          cprangePtr);
}

void ImGuiOverlay::ImGUIRenderable::createFontTexture()
{
    // Build texture atlas
    ImGuiIO& io = ImGui::GetIO();
    if (io.Fonts->Fonts.empty())
    {
        // Prefer the real outline face at the design's four sizes. The built-in
        // ProggyClean is a 13px *bitmap*: scaling it up to phone size is both
        // blurry and visually dated, which is the larger half of MOBILE-UI-AUDIT
        // defect X-1. Falls back to the built-in face if `fonts.zip` is not
        // mounted yet, so a missing resource degrades instead of crashing.
        if (!RoR::MobileUi::BuildFontAtlas())
        {
            const float font_pixels = RoR::MobileUi::FontSizePixels();
            if (font_pixels > 13.f)
            {
                ImFontConfig font_cfg;
                font_cfg.SizePixels = font_pixels;
                io.Fonts->AddFontDefault(&font_cfg);
            }
            else
            {
                io.Fonts->AddFontDefault();
            }
        }
    }

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    LogManager::getSingleton().stream()
        << "[RoR|GUI] Font atlas built: " << io.Fonts->Fonts.Size << " face(s), " << width << "x"
        << height << ", mobile canvas scale " << RoR::MobileUi::FontAtlasScale()
        << " (0 = the mobile atlas was not built).";

    mFontTex = TextureManager::getSingleton().createManual("ImGui/FontTex", RGN_INTERNAL, TEX_TYPE_2D,
                                                           width, height, 1, 1, PF_BYTE_RGBA);

    mFontTex->getBuffer()->blitFromMemory(PixelBox(Box(0, 0, width, height), PF_BYTE_RGBA, pixels));
}

void ImGuiOverlay::ImGUIRenderable::rebuildFontTexture()
{
    ImGuiIO& io = ImGui::GetIO();

    // Every ImFont* in the old atlas dies with `Clear()`. Dear ImGui keeps two
    // of its own - the default and the current - and `ImGui::NewFrame` only
    // re-points the current one, so drop the default explicitly first or the
    // next frame reads freed memory.
    io.FontDefault = nullptr;
    io.Fonts->Clear();

    if (!RoR::MobileUi::BuildFontAtlas())
    {
        // Cannot happen in practice - the caller gates on the mobile layer being
        // enabled, and the font resource was reachable for the first build - but
        // an empty atlas would assert inside Dear ImGui, so leave a usable one.
        io.Fonts->AddFontDefault();
    }

    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);

    // The atlas almost always changes size, so this is a new texture rather than
    // a blit into the old one. Nothing is rendering right now (see the header
    // note), so dropping the old one here is safe. The name carries a counter
    // because a rotation can rebuild more than once and `createManual` throws on
    // a duplicate name - the old texture is still alive at this point, since the
    // material must be re-pointed before it can be released.
    static unsigned int rebuild_count = 0;
    ++rebuild_count;

    TexturePtr old_tex = mFontTex;
    mFontTex = TextureManager::getSingleton().createManual(
        "ImGui/FontTex/Rebuilt/" + StringConverter::toString(rebuild_count), RGN_INTERNAL,
        TEX_TYPE_2D, width, height, 1, 1, PF_BYTE_RGBA);
    mFontTex->getBuffer()->blitFromMemory(PixelBox(Box(0, 0, width, height), PF_BYTE_RGBA, pixels));

    if (mMaterial)
    {
        Pass* pass = mMaterial->getTechnique(0)->getPass(0);
        if (pass->getNumTextureUnitStates() > 0)
            pass->getTextureUnitState(0)->setTexture(mFontTex);
    }

    if (old_tex)
        TextureManager::getSingleton().remove(old_tex);

    Ogre::LogManager::getSingleton().stream()
        << "[RoR|GUI] Mobile font atlas re-baked at canvas scale "
        << RoR::MobileUi::FontAtlasScale() << " (" << width << "x" << height << " atlas).";
}

void ImGuiOverlay::NewFrame(const FrameEvent& evt)
{
    ImGuiIO& io = ImGui::GetIO();
    io.DeltaTime = std::max<float>(
        evt.timeSinceLastFrame,
        1e-4f); // see https://github.com/ocornut/imgui/commit/3c07ec6a6126fb6b98523a9685d1f0f78ca3c40c

    // Read keyboard modifiers inputs
    io.KeyAlt = false;
    io.KeySuper = false;

#ifdef __ANDROID__
    // GameActivity reports every pointer. Dear ImGui is mouse-shaped, so its
    // adapter follows the primary pointer while AndroidMain retains the full
    // multi-touch snapshot for the contextual driving controls.
    RoR::AndroidTouchState touch;
    RoR::AndroidGetTouchState(touch);
    if (touch.has_position)
        io.MousePos = ImVec2(touch.primary_x, touch.primary_y);
    // `io.WantCaptureMouse` still holds last frame's verdict here, before
    // ImGui::NewFrame() recomputes it. Honouring it directly means the gate opens
    // as soon as Dear ImGui claims the pointer, instead of waiting for the touch
    // overlay to notice and clear its own flag a frame later - that extra frame
    // was enough to drop very short taps on the in-sim menubar entirely.
    const bool overlay_capturing = RoR::AndroidIsTouchOverlayCapturing() && !io.WantCaptureMouse;
    static bool previous_touch_down = false;
    static float previous_touch_y = 0.0f;
    if (!overlay_capturing && touch.primary_down && previous_touch_down)
        io.MouseWheel += (touch.primary_y - previous_touch_y) / 48.0f;

    bool mouse_down = !overlay_capturing && (touch.primary_down || touch.primary_pressed);
    // Establishing hover costs one frame, so a press arriving while the gate is
    // still shut would otherwise be lost entirely - and Dear ImGui needs a
    // press *and* a release to report a click. Carry such a press forward until
    // the gate opens, so a quick tap still activates the widget under it. The
    // latch self-expires, so a gate that never opens cannot inject a phantom
    // click. Mirrors the same allowance in GUI_MobileControls.
    static int deferred_press_frames = 0;
    if (overlay_capturing && (touch.primary_pressed || touch.primary_down))
    {
        deferred_press_frames = 2;
    }
    else if (deferred_press_frames > 0)
    {
        mouse_down = true;
        deferred_press_frames--;
    }
    io.MouseDown[0] = mouse_down;
    previous_touch_down = !overlay_capturing && touch.primary_down;
    previous_touch_y = touch.primary_y;
    UpdateAndroidKeyboard(io);
    UpdateAndroidGamepad(io);
    UpdateAndroidTextInput(io);
#endif

    OverlayManager& oMgr = OverlayManager::getSingleton();

    // Setup display size (every frame to accommodate for window resizing)
    io.DisplaySize = ImVec2(oMgr.getViewportWidth(), oMgr.getViewportHeight());

    // The first atlas was baked before any display size existed, so this is the
    // earliest point it can be baked correctly - and the same check re-bakes
    // after a rotation or resize. It must land before `ImGui::NewFrame()`, which
    // is where the current font pointer is re-resolved, and after `DisplaySize`,
    // which is what the new bake measures against.
    if (s_instance != nullptr && RoR::MobileUi::FontAtlasNeedsRebuild())
    {
        s_instance->mRenderable.rebuildFontTexture();
    }

    // Start the frame
    ImGui::NewFrame();
}

void ImGuiOverlay::ImGUIRenderable::_update()
{
    if (mMaterial->getSupportedTechniques().empty())
    {
        mMaterial->load(); // Support for adding lights run time
    }

    RenderSystem* rSys = Root::getSingleton().getRenderSystem();
    OverlayManager& oMgr = OverlayManager::getSingleton();

    // Construct projection matrix, taking texel offset corrections in account (important for DirectX9)
    // See also:
    //     - OGRE-API specific hint: http://www.ogre3d.org/forums/viewtopic.php?f=5&p=536881#p536881
    //     - IMGUI Dx9 demo solution:
    //     https://github.com/ocornut/imgui/blob/master/examples/directx9_example/imgui_impl_dx9.cpp#L127-L138
    float texelOffsetX = rSys->getHorizontalTexelOffset();
    float texelOffsetY = rSys->getVerticalTexelOffset();
    float L = texelOffsetX;
    float R = oMgr.getViewportWidth() + texelOffsetX;
    float T = texelOffsetY;
    float B = oMgr.getViewportHeight() + texelOffsetY;

    mXform = Matrix4(2.0f / (R - L), 0.0f, 0.0f, (L + R) / (L - R), 0.0f, -2.0f / (B - T), 0.0f,
                     (T + B) / (B - T), 0.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f);
}

bool ImGuiOverlay::ImGUIRenderable::preRender(SceneManager* sm, RenderSystem* rsys)
{
    Viewport* vp = rsys->_getViewport();

    // Instruct ImGui to Render() and process the resulting CmdList-s
    // Adopted from https://bitbucket.org/ChaosCreator/imgui-ogre2.1-binding
    // ... Commentary on OGRE forums: http://www.ogre3d.org/forums/viewtopic.php?f=5&t=89081#p531059
    ImGui::Render();
    ImDrawData* draw_data = ImGui::GetDrawData();
    int vpWidth = vp->getActualWidth();
    int vpHeight = vp->getActualHeight();

    TextureUnitState* tu = mMaterial->getBestTechnique()->getPass(0)->getTextureUnitState(0);

    for (int i = 0; i < draw_data->CmdListsCount; ++i)
    {
        const ImDrawList* draw_list = draw_data->CmdLists[i];
        updateVertexData(draw_list->VtxBuffer, draw_list->IdxBuffer);

        unsigned int startIdx = 0;

        for (int j = 0; j < draw_list->CmdBuffer.Size; ++j)
        {
            // Create a renderable and fill it's buffers
            const ImDrawCmd* drawCmd = &draw_list->CmdBuffer[j];

            // Set scissoring
            Rect scissor(drawCmd->ClipRect.x, drawCmd->ClipRect.y, drawCmd->ClipRect.z,
                          drawCmd->ClipRect.w);

            // Clamp bounds to viewport dimensions
            scissor = scissor.intersect(Rect(0, 0, vpWidth, vpHeight));

            if (drawCmd->TextureId)
            {
                auto handle = (ResourceHandle)drawCmd->TextureId;
                auto tex = static_pointer_cast<Texture>(TextureManager::getSingleton().getByHandle(handle));
                if (tex)
                {
                    rsys->_setTexture(0, true, tex);
                    rsys->_setSampler(0, *TextureManager::getSingleton().getDefaultSampler());
                }
            }

            rsys->setScissorTest(true, scissor.left, scissor.top, scissor.right, scissor.bottom);

            // Render!
            mRenderOp.indexData->indexStart = startIdx;
            mRenderOp.indexData->indexCount = drawCmd->ElemCount;

            rsys->_render(mRenderOp);

            if (drawCmd->TextureId)
            {
                // reset to pass state
                rsys->_setTexture(0, true, mFontTex);
                rsys->_setSampler(0, *tu->getSampler());
            }

            // Update counts
            startIdx += drawCmd->ElemCount;
        }
    }
    rsys->setScissorTest(false);
    return false;
}

const LightList& ImGuiOverlay::ImGUIRenderable::getLights() const
{
    // Overlayelements should not be lit by the scene, this will not get called
    static LightList ll;
    return ll;
}

ImGuiOverlay::ImGUIRenderable::ImGUIRenderable()
{
    // default overlays to preserve their own detail level
    mPolygonModeOverrideable = false;

    // use identity projection and view matrices
    mUseIdentityProjection = true;
    mUseIdentityView = true;

    mConvertToBGR = false;
}
//-----------------------------------------------------------------------------------
void ImGuiOverlay::ImGUIRenderable::initialise(void)
{
    createFontTexture();
    createMaterial();

    mRenderOp.vertexData = OGRE_NEW VertexData();
    mRenderOp.indexData = OGRE_NEW IndexData();

    mRenderOp.vertexData->vertexCount = 0;
    mRenderOp.vertexData->vertexStart = 0;

    mRenderOp.indexData->indexCount = 0;
    mRenderOp.indexData->indexStart = 0;
    mRenderOp.operationType = RenderOperation::OT_TRIANGLE_LIST;
    mRenderOp.useIndexes = true;
    // (RenderOperation::useGlobalInstancingVertexBufferIsAvailable was removed in
    // OGRE 14 along with the global instancing buffer it gated.)

    VertexDeclaration* decl = mRenderOp.vertexData->vertexDeclaration;

    // vertex declaration
    size_t offset = 0;
    decl->addElement(0, offset, VET_FLOAT2, VES_POSITION);
    offset += VertexElement::getTypeSize(VET_FLOAT2);
    decl->addElement(0, offset, VET_FLOAT2, VES_TEXTURE_COORDINATES, 0);
    offset += VertexElement::getTypeSize(VET_FLOAT2);
    decl->addElement(0, offset, VET_COLOUR, VES_DIFFUSE);

    if (Root::getSingleton().getRenderSystem()->getName().find("Direct3D9") != String::npos)
        mConvertToBGR = true;
}
//-----------------------------------------------------------------------------------
ImGuiOverlay::ImGUIRenderable::~ImGUIRenderable()
{
    OGRE_DELETE mRenderOp.vertexData;
    OGRE_DELETE mRenderOp.indexData;
}
//-----------------------------------------------------------------------------------
void ImGuiOverlay::ImGUIRenderable::updateVertexData(const ImVector<ImDrawVert>& vtxBuf,
                                                     const ImVector<ImDrawIdx>& idxBuf)
{
    VertexBufferBinding* bind = mRenderOp.vertexData->vertexBufferBinding;

    // HBU_CPU_TO_GPU, not HBU_WRITE_ONLY. These buffers are rewritten by the CPU
    // every single frame, which is exactly what HBU_CPU_TO_GPU describes
    // ("Resources written frequently by host") and what OGRE 14's own
    // ImGuiOverlay uses.
    //
    // HBU_WRITE_ONLY is a legacy alias that OGRE 14 redefined: it is now bare
    // HBU_DETAIL_WRITE_ONLY (4), carrying no memory-location bits at all, rather
    // than the host-visible allocation it implied under OGRE 1.x. Direct3D and
    // OpenGL let the lock succeed anyway; Vulkan hands back a device-local
    // allocation and the per-frame lock fails with
    //
    //   RenderingAPIException: vmaMapMemory failed with VK_ERROR_MEMORY_MAP_FAILED
    //
    // on the first frame the UI is drawn - i.e. immediately, since the main menu
    // is ImGui. R-22 again: this file is a vendored copy of upstream's overlay
    // that did not follow the enum's redefinition.
    if (bind->getBindings().empty() || bind->getBuffer(0)->getNumVertices() != size_t(vtxBuf.size()))
    {
        bind->setBinding(0, HardwareBufferManager::getSingleton().createVertexBuffer(
                                sizeof(ImDrawVert), vtxBuf.size(), HBU_CPU_TO_GPU));
    }
    if (!mRenderOp.indexData->indexBuffer ||
        mRenderOp.indexData->indexBuffer->getNumIndexes() != size_t(idxBuf.size()))
    {
        mRenderOp.indexData->indexBuffer = HardwareBufferManager::getSingleton().createIndexBuffer(
            HardwareIndexBuffer::IT_32BIT, idxBuf.size(), HBU_CPU_TO_GPU);
    }

    if (mConvertToBGR)
    {
        // convert RGBA > BGRA
        PixelBox src(1, vtxBuf.size(), 1, PF_A8B8G8R8, (char*)vtxBuf.Data + offsetof(ImDrawVert, col));
        src.rowPitch = sizeof(ImDrawVert) / sizeof(ImU32);
        PixelBox dst = src;
        dst.format = PF_A8R8G8B8;
        PixelUtil::bulkPixelConversion(src, dst);
    }

    // Copy all vertices
    bind->getBuffer(0)->writeData(0, vtxBuf.size_in_bytes(), vtxBuf.Data, true);
    mRenderOp.indexData->indexBuffer->writeData(0, idxBuf.size_in_bytes(), idxBuf.Data, true);

    mRenderOp.vertexData->vertexStart = 0;
    mRenderOp.vertexData->vertexCount = vtxBuf.size();
}
} // namespace Ogre
