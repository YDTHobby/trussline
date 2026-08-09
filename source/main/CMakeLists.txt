####################################################################################################
#  SOURCE FILES
####################################################################################################

set(SOURCE_FILES
        main.cpp
        Application.{h,cpp}
        ForwardDeclarations.h
        AppContext.{h,cpp}
        GameContext.{h,cpp}
        audio/MumbleIntegration.{h,cpp}
        audio/Sound.{h,cpp}
        audio/SoundManager.{h,cpp}
        audio/SoundScriptManager.{h,cpp}
        gameplay/AutoPilot.{h,cpp}
        gameplay/Character.{h,cpp}
        gameplay/CharacterFactory.{h,cpp}
        gameplay/ChatSystem.{h,cpp}
        gameplay/CruiseControl.cpp
        gameplay/Engine.{h,cpp}
        gameplay/Landusemap.{h,cpp}
        gameplay/RaceSystem.{h,cpp}
        gameplay/RepairMode.{h,cpp}
        gameplay/Replay.{h,cpp}
        gameplay/SceneMouse.{h,cpp}
        gameplay/ScriptEvents.h
        gameplay/TorqueCurve.{h,cpp}
        gameplay/TyrePressure.{h,cpp}
        gameplay/VehicleAI.{h,cpp}
        gfx/AdvancedScreen.h
        gfx/ColoredTextAreaOverlayElement.{h,cpp}
        gfx/ColoredTextAreaOverlayElementFactory.h
        gfx/DustPool.{h,cpp}
        gfx/DynamicResolution.{h,cpp}
        gfx/EnvironmentMap.{h,cpp}
        gfx/GfxActor.{h,cpp}
        gfx/GfxData.{h,cpp}
        gfx/GfxQuality.{h,cpp}
        gfx/GfxScene.{h,cpp}
        gfx/IGfxWater.h
        gfx/MovableText.{h,cpp}
        gfx/ShadowManager.{h,cpp}
        gfx/SimBuffers.{h,cpp}
        gfx/Skidmark.{h,cpp}
        gfx/SkyManager.{h,cpp}
        gfx/TonemapSRS.{h,cpp}
        gfx/SkyXManager.{h,cpp}
        gfx/SurveyMapTextureCreator.{h,cpp}
        gfx/GfxWater.{h,cpp}
        gfx/camera/CameraManager.{h,cpp}
        gfx/camera/PerVehicleCameraContext.h
        gfx/particle/ExtinguishableFireAffector.{h,cpp}
        gfx/particle/ExtinguishableFireAffectorFactory.h
        gfx/particle/FireExtinguisherAffector.{h,cpp}
        gfx/particle/FireExtinguisherAffectorFactory.h
        gfx/particle/OgreParticleCustomParam.h
        gfx/particle/OgreShaderParticleRenderer.{h,cpp}
        gfx/skyx/AtmosphereManager.{h,cpp}
        gfx/skyx/BasicController.{h,cpp}
        gfx/skyx/CloudsManager.{h,cpp}
        gfx/skyx/ColorGradient.{h,cpp}
        gfx/skyx/Controller.h
        gfx/skyx/GPUManager.{h,cpp}
        gfx/skyx/MeshManager.{h,cpp}
        gfx/skyx/MoonManager.{h,cpp}
        gfx/skyx/Prerequisites.{h,cpp}
        gfx/skyx/SCfgFileManager.{h,cpp}
        gfx/skyx/SkyX.{h,cpp}
        gfx/skyx/VCloudsManager.{h,cpp}
        gfx/skyx/VClouds/DataManager.{h,cpp}
        gfx/skyx/VClouds/Ellipsoid.{h,cpp}
        gfx/skyx/VClouds/FastFakeRandom.{h,cpp}
        gfx/skyx/VClouds/GeometryBlock.{h,cpp}
        gfx/skyx/VClouds/GeometryManager.{h,cpp}
        gfx/skyx/VClouds/Lightning.{h,cpp}
        gfx/skyx/VClouds/LightningManager.{h,cpp}
        gfx/skyx/VClouds/VClouds.{h,cpp}
        gui/DashBoardManager.{h,cpp}
        gfx/ThermalGovernor.{h,cpp}
        gui/GUIManager.{h,cpp}
        gui/GUIUtils.{h,cpp}
        gui/MobileUi.{h,cpp}
        gui/OverlayWrapper.{h,cpp}
        gui/RTTLayer.{h,cpp}
        gui/imgui/imgui.{h,cpp}
        gui/imgui/imgui_demo.cpp
        gui/imgui/imgui_draw.cpp
        gui/imgui/imgui_widgets.cpp
        gui/imgui/OgreImGuiOverlay.{h,cpp}
        gui/imgui/OgreImGui.{h,cpp}
        gui/imgui/imconfig.h
        gui/imgui/imgui_internal.h
        gui/imgui/imstb_rectpack.h
        gui/imgui/imstb_textedit.h
        gui/imgui/imstb_truetype.h
        gui/panels/GUI_AngelScriptExamples.{h,cpp}
        gui/panels/GUI_CollisionsDebug.{h,cpp}
        gui/panels/GUI_ConsoleView.{h,cpp}
        gui/panels/GUI_ConsoleWindow.{h,cpp}
        gui/panels/GUI_DirectionArrow.{h,cpp}
        gui/panels/GUI_LoadingWindow.{h,cpp}
        gui/panels/GUI_FlexbodyDebug.{h,cpp}
        gui/panels/GUI_FrictionSettings.{h,cpp}
        gui/panels/GUI_TopMenubar.{h,cpp}
        gui/panels/GUI_TextureToolWindow.{h,cpp}
        gui/panels/GUI_RepositorySelector.{h,cpp}
        gui/panels/GUI_GameControls.{h,cpp}
        gui/panels/GUI_MobileControls.{h,cpp}
        gui/panels/GUI_GameAbout.{h,cpp}
        gui/panels/GUI_GameChatBox.{h,cpp}
        gui/panels/GUI_GameMainMenu.{h,cpp}
        gui/panels/GUI_GameSettings.{h,cpp}
        gui/panels/GUI_MobileMenu.{h,cpp}
        gui/panels/GUI_MainSelector.{h,cpp}
        gui/panels/GUI_MessageBox.{h,cpp}
        gui/panels/GUI_MultiplayerSelector.{h,cpp}
        gui/panels/GUI_MultiplayerClientList.{h,cpp}
        gui/panels/GUI_NodeBeamUtils.{h,cpp}
        gui/panels/GUI_VehicleInfoTPanel.{h,cpp}
        gui/panels/GUI_ScriptMonitor.{h,cpp}
        gui/panels/GUI_SimPerfStats.{h,cpp}
        gui/panels/GUI_SurveyMap.{h,cpp}
        network/CurlHelpers.{h,cpp}
        network/DiscordRpc.{h,cpp}
        network/Network.{h,cpp}
        network/OutGauge.{h,cpp}
        network/RoRnet.h
        physics/Actor.{h,cpp}
        physics/ApproxMath.h
        physics/ApproxMathOgre.h
        physics/ActorExport.cpp
        physics/ActorForcesEuler.cpp
        physics/ActorAmbient.{h,cpp}
        physics/ActorManager.{h,cpp}
        physics/ActorNotify.{h,cpp}
        physics/ActorSceneExport.{h,cpp}
        physics/ActorSlideNode.cpp
        physics/ActorSpawner.{h,cpp}
        physics/ActorSpawnerFlow.cpp
        physics/CmdKeyInertia.{h,cpp}
        physics/CmdKeyInertiaConfig.{h,cpp}
        physics/Differentials.{h,cpp}
        physics/DifferentialsMath.cpp
        physics/Savegame.cpp
        physics/SimConstants.h
        physics/SimData.{h,cpp}
        physics/VehicleTypes.h
        physics/SlideNode.{h,cpp}
        physics/SlideNodeMath.{h,cpp}
        physics/air/AeroEngine.h
        physics/air/AirBrake.{h,cpp}
        physics/air/Airfoil.{h,cpp}
        physics/air/TurboJet.{h,cpp}
        physics/air/TurboProp.{h,cpp}
        physics/collision/CartesianToTriangleTransform.h
        physics/collision/Collisions.{h,cpp}
        physics/collision/CollisionWorldStorage.{h,cpp}
        physics/collision/DynamicCollisions.{h,cpp}
        physics/collision/PointColDetector.{h,cpp}
        physics/collision/PrimitiveCollision.cpp
        physics/collision/Triangle.h
        physics/flex/Flexable.h
        physics/flex/FlexAirfoil.{h,cpp}
        physics/flex/FlexBody.{h,cpp}
        physics/flex/FlexFactory.{h,cpp}
        physics/flex/FlexMesh.{h,cpp}
        physics/flex/FlexMeshWheel.{h,cpp}
        physics/flex/FlexObj.{h,cpp}
        physics/flex/Locator_t.h
        physics/water/Buoyance.{h,cpp}
        physics/water/ScrewProp.{h,cpp}
        physics/water/Wavefield.{h,cpp}
        resources/CacheSystem.{h,cpp}
        resources/ContentManager.{h,cpp}
        resources/addonpart_fileformat/AddonPartFileFormat.{h,cpp}
        resources/otc_fileformat/OTCFileFormat.{h,cpp}
        resources/odef_fileformat/ODefFileFormat.{h,cpp}
        resources/rig_def_fileformat/RigDef_File.{h,cpp}
        resources/rig_def_fileformat/RigDef_Node.{h,cpp}
        resources/rig_def_fileformat/RigDef_Parser.{h,cpp}
        resources/rig_def_fileformat/RigDef_Prerequisites.h
        resources/rig_def_fileformat/RigDef_Regexes.h
        resources/rig_def_fileformat/RigDef_SequentialImporter.{h,cpp}
        resources/rig_def_fileformat/RigDef_Serializer.{h,cpp}
        resources/rig_def_fileformat/RigDef_Validator.{h,cpp}
        resources/skin_fileformat/SkinFileFormat.{h,cpp}
        resources/terrn2_fileformat/Terrn2FileFormat.{h,cpp}
        resources/tobj_fileformat/TObjFileFormat.{h,cpp}
        resources/tuneup_fileformat/TuneupFileFormat.{h,cpp}
        system/AppCommandLine.cpp
        system/AppConfig.cpp
        system/Console.{h,cpp}
        system/ConsoleCmd.{h,cpp}
        system/CVar.{h,cpp}
        terrain/ProceduralManager.{h,cpp}
        terrain/ProceduralRoad.{h,cpp}
        terrain/SurveyMapEntity.h
        terrain/TerrainEditor.{h,cpp}
        terrain/TerrainGeometryManager.{h,cpp}
        terrain/Terrain.{h,cpp}
        terrain/TerrainObjectManager.{h,cpp}
        threadpool/ThreadPool.{h,cpp}
        utils/ConfigFile.{h,cpp}
        utils/ErrorUtils.{h,cpp}
        utils/ForceFeedback.{h,cpp}
        utils/GenericFileFormat.{h,cpp}
        utils/ImprovedConfigFile.h
        utils/InputEngine.{h,cpp}
        utils/InputSourceType.h
        utils/InterThreadStoreVector.h
        utils/Language.{h,cpp}
        utils/MeshObject.{h,cpp}
        utils/PlatformUtils.{h,cpp}
        utils/SimReal.h
        utils/SHA1.{h,cpp}
        utils/Utils.{h,cpp}
        utils/SimAxisAlignedBox.h
        utils/SimAxisAlignedBoxOgre.h
        utils/Vec3.h
        utils/Vec3Ogre.h
        utils/WriteTextToTexture.{h,cpp}
        utils/memory/RefCountingObject.{h,cpp}
        utils/memory/RefCountingObjectPtr.h
        utils/bbcode/BBDocument.{h,cpp}
        )

if (ROR_USE_ANGELSCRIPT)
    list(APPEND SOURCE_FILES
            scripting/GameScript.{h,cpp}
            scripting/LocalStorage.{h,cpp}
            scripting/OgreScriptBuilder.{h,cpp}
            scripting/ScriptEngine.{h,cpp}
            scripting/ScriptUtils.h
            scripting/bindings/AngelScriptBindings.h
            scripting/bindings/ActorAngelscript.cpp
            scripting/bindings/AircraftEngineAngelscript.cpp
            scripting/bindings/AutopilotAngelscript.cpp
            scripting/bindings/CacheSystemAngelscript.cpp
            scripting/bindings/ConsoleAngelscript.cpp
            scripting/bindings/DashBoardManagerAngelscript.cpp
            scripting/bindings/EngineAngelscript.cpp
            scripting/bindings/GameScriptAngelscript.cpp
            scripting/bindings/GenericFileFormatAngelscript.cpp
            scripting/bindings/ImGuiAngelscript.cpp
            scripting/bindings/InputEngineAngelscript.cpp
            scripting/bindings/LocalStorageAngelscript.cpp
            scripting/bindings/MsgQueueAngelscript.cpp
            scripting/bindings/OgreAngelscript.cpp
            scripting/bindings/ProceduralRoadAngelscript.cpp
            scripting/bindings/ScrewpropAngelscript.cpp
            scripting/bindings/ScriptEventsAngelscript.cpp
            scripting/bindings/SoundScriptAngelscript.cpp
            scripting/bindings/TerrainAngelscript.cpp
            scripting/bindings/TurbojetAngelscript.cpp
            scripting/bindings/TurbopropAngelscript.cpp
            scripting/bindings/VehicleAiAngelscript.cpp
            utils/memory/RefCountingObjectAngelscript.h
            )
endif ()

include(SourceFileUtils)

# Expand file extensions (i.e. path/to/file.{h,cpp} becomes path/to/file.h;path/to/file.cpp)
expand_file_extensions(SOURCE_FILES ${SOURCE_FILES})

# Generate source groups for use in IDEs
source_group(TREE ${CMAKE_CURRENT_LIST_DIR} FILES ${SOURCE_FILES})

if (WIN32)
    # clang-cl doesn't support resource files
    if (NOT (CMAKE_CXX_COMPILER_ID MATCHES "Clang"))
        list(APPEND SOURCE_FILES "icon.rc")
    endif ()
endif ()


####################################################################################################
#  EXECUTABLE TARGET
####################################################################################################
set(BINNAME "RoR")

if (ANDROID)
    # Android has no place for an executable. The OS launches an Activity in a
    # Java/Kotlin process and that process dlopen()s our native code, so the
    # game must be a shared library - libRoR.so - with a GameActivity entry
    # point rather than a main().
    #
    # main() itself is kept: it is still the real startup path, and the Android
    # entry point in system/AndroidMain.cpp calls straight into it. Keeping one
    # startup sequence for both platforms is the whole point of the reference
    # build; forking it would quietly let the two drift.
    add_library(${BINNAME} SHARED ${SOURCE_FILES})

    # No _d suffix on Android. AndroidManifest.xml names the library once, via
    # android.app.lib_name, and that value cannot vary by build type - so a
    # debug build producing libRoR_d.so would install an APK whose activity
    # looks for a library that is not in it. The failure is at runtime, in the
    # loader, which is a poor place to discover a naming convention.
    set_target_properties(${BINNAME} PROPERTIES DEBUG_POSTFIX "")
else ()
    add_executable(${BINNAME} ${SOURCE_FILES})
    # Keep the long-standing CMake target name for build-script compatibility,
    # but never expose the upstream executable name to desktop users.
    set_target_properties(${BINNAME} PROPERTIES OUTPUT_NAME "Trussline")
    # OUTPUT_NAME does not prune an artifact created by an older configure,
    # and the Windows installer copies every .exe from this directory.
    file(REMOVE "${RUNTIME_OUTPUT_DIRECTORY}/RoR.exe")
endif ()

if (WIN32)
    set_target_properties(${BINNAME} PROPERTIES WIN32_EXECUTABLE YES)
    # disable some annoying VS warnings:
    # warning C4244: 'initializing' : conversion from 'const float' to 'int', possible loss of data
    # warning C4305: 'initializing' : truncation from 'double' to 'const float'
    target_compile_options(${BINNAME} PRIVATE /wd4305 /wd4244)
    # Disable non-standard behavior
    target_compile_options(${BINNAME} PRIVATE /permissive-)
endif ()

if (MSVC)
    # set startup project for Visual Studio Builds
    set_property(
            DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
            PROPERTY
            VS_STARTUP_PROJECT ${BINNAME}
    )
    # set Visual Studio working directory to the Configuration directory
    set_target_properties(
            ${BINNAME}
            PROPERTIES
            VS_DEBUGGER_WORKING_DIRECTORY "${RUNTIME_OUTPUT_DIRECTORY}"
    )
endif ()

####################################################################################################
#  PREPROCESSOR DEFINITIONS
####################################################################################################

target_compile_definitions(${BINNAME} PRIVATE
        #FEAT_DEBUG_MUTEX
        )

# Mumble positional audio: desktop only.
#
# The comment on this used to say it "has no dependencies but requires linking
# against librt on UNIX". That is not true of Android: it shares memory with the
# Mumble client via shm_open, and Bionic deliberately does not implement POSIX
# shared memory - Android uses ashmem/memfd instead. There is also no Mumble
# client on the platform to share with, so the feature has no meaning here.
if (NOT ANDROID)
    target_compile_definitions(${BINNAME} PRIVATE USE_MUMBLE)
endif ()

if (ROR_FEAT_TIMING)
    target_compile_definitions(${BINNAME} PRIVATE FEAT_TIMING)
endif ()

if (ROR_USE_OIS_G27)
    target_compile_definitions(${BINNAME} PRIVATE USE_OIS_G27)
endif ()

if (WIN32)
    target_compile_definitions(${BINNAME} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif ()

####################################################################################################
#  INCLUDE DIRECTORIES
####################################################################################################

target_include_directories(${BINNAME} PRIVATE
        ${CMAKE_SOURCE_DIR}/external/header_only
        .
        audio
        datatypes
        gameplay
        gfx
        gfx/camera
        gfx/hydrax
        gfx/particle
        gfx/skyx
        gui
        gui/imgui
        gui/mygui
        gui/panels
        network
        physics
        physics/air
        physics/collision
        physics/flex
        physics/utils
        physics/water
        resources
        resources/addonpart_fileformat
        resources/odef_fileformat/
        resources/otc_fileformat/
        resources/rig_def_fileformat
        resources/skin_fileformat
        resources/terrn2_fileformat
        resources/tobj_fileformat
        resources/tuneup_fileformat
        system
        scripting
        scripting/bindings
        terrain
        terrain/map
        threadpool
        utils
        utils/memory
        utils/bbcode
        )


####################################################################################################
# EXTERNAL DEPENDENCIES
#
# In CMake searching for external dependencies is done with the help of FindModule scripts. These
# are run by calling the find_package() command.
# CMake already ships with many ready-made FindModules (e.g. for OpenAL). Additional FindModule
# scripts that can be used are placed in the CMakeModule directory `<ror_root>/cmake`. These
# scripts typically define a set of variables, such as
#
#   <dependency_name>_FOUND           # indicates if the dependecy was found
#   <dependency_name>_INCLUDE_DIRS    # directories with headers to include
#   <dependency_name>_LIBRARIES       # libraries to link against
#
# Instead of directly using these variables, in modern CMake it is common to use additionally
# provided 'imported targets' for the sought dependency. This greatly facilitates dealing with
# dependencies. Adding a dependency to  an executable target is now simply a matter of specifying
# the imported target of the dependency in the target_link_libraries() command.
#
####################################################################################################


#  REQUIRED DEPENDENCIES
# -----------------------

if (WIN32)
    set(OS_LIBS "Ws2_32")
elseif (ANDROID)
    # Android is not "generic UNIX". There is no X11, librt was folded into
    # libc long ago, and dlopen lives in libc too. What it does need is the
    # NDK's own logging and native-window libraries.
    set(OS_LIBS "log" "android")
else ()
    #  include_directories(${GTK_INCLUDE_DIRS})
    set(OS_LIBS "X11 -l${CMAKE_DL_LIBS} -lrt")
endif ()
target_link_libraries(${BINNAME} PRIVATE ${OS_LIBS} version_info)



# On Android, link the OGRE components we actually use rather than the
# ${OGRE_LIBRARIES} blob. Spike A recorded this and it holds: the blob drags in
# optional components, and here it pulled OgreGLSupportStatic - a private
# dependency of the GL render systems, which this build does not have, since it
# is Vulkan-only. The result is 'unable to find library -lOgreGLSupportStatic'
# for something nothing asked for.
#
# Desktop keeps the blob. It works there, and narrowing it is a change with no
# benefit and real risk of dropping something the reference build depends on.
if (ANDROID)
    # cpufeatures: NDK *source*, not a prebuilt library. OGRE calls
    # android_getCpuFamily() and android_getCpuFeatures() for ARM CPU detection.
    # Spike A hit this too, and its note is worth repeating: the failure appears
    # only on arm64 and is silently unnecessary on x86_64 - so it breaks the
    # SHIPPING ABI while the emulator build stays green. A good argument for
    # always building both.
    # OIS link stub. See the file header: the headers are installed so shared
    # code compiles, the library is never built, and this supplies exactly the
    # symbols the linker still wants - loudly, so a build that silently accepts
    # no input is impossible to mistake for a working one.
    target_sources(${BINNAME} PRIVATE
            system/OISStub_Android.cpp
            system/AndroidFramePacing.cpp
            system/AndroidMain.cpp
            system/AndroidPerformanceHints.cpp)

    # GameActivity, delivered as a Prefab package by the games-activity AAR.
    # Only available when Gradle drives the build, since Gradle is what unpacks
    # the AAR - a bare CMake configure (which is how the tree is developed and
    # tested) has no AAR to unpack. Degrade rather than fail, so the plain
    # cmake path keeps working for compile/link verification.
    find_package(game-activity QUIET CONFIG)
    if (TARGET game-activity::game-activity_static)
        # --whole-archive is mandatory here, not an optimisation choice.
        #
        # GameActivity's Java class reaches the native side through JNI methods
        # (Java_com_google_androidgamesdk_GameActivity_*) that *our* code never
        # calls. A static archive only contributes the objects something
        # references, so without this the linker discards every one of them:
        # libRoR.so exports android_main and none of the JNI entry points, and
        # the app dies at startup with UnsatisfiedLinkError.
        #
        # Verified by checking the exported symbols with llvm-nm rather than by
        # assuming - that failure only shows up on a device, and we have none
        # to test on.
        target_link_libraries(${BINNAME} PRIVATE
                -Wl,--whole-archive
                game-activity::game-activity_static
                -Wl,--no-whole-archive)
        target_compile_definitions(${BINNAME} PRIVATE ROR_HAVE_GAME_ACTIVITY)
        message(STATUS "GameActivity found - Android entry point enabled")
    else ()
        message(STATUS
                "GameActivity NOT found (expected outside a Gradle build). "
                "AndroidMain.cpp will be compiled out; the library still links "
                "but has no entry point and cannot be packaged into an APK.")
    endif ()

    # AGDK Game Controller (Paddleboat) is another Gradle/Prefab dependency.
    # The raw GameActivity keyboard/touch path remains available in bare CMake
    # builds; packaged builds gain normalized controllers and hotplug state.
    find_package(games-controller QUIET CONFIG)
    if (TARGET games-controller::paddleboat_static)
        target_link_libraries(${BINNAME} PRIVATE
                games-controller::paddleboat_static)
        target_compile_definitions(${BINNAME} PRIVATE ROR_HAVE_PADDLEBOAT)
        message(STATUS "AGDK Game Controller found - Paddleboat enabled")
    else ()
        message(STATUS
                "AGDK Game Controller NOT found (expected outside a Gradle build). "
                "GameActivity keyboard/touch input remains available.")
    endif ()

    # AGDK Frame Pacing (Swappy) is supplied by Gradle as a Prefab package.
    # AndroidFramePacing.cpp always provides the narrow renderer callbacks: in
    # a Gradle/APK build they route to Swappy; in a bare CMake verification
    # build they retain OGRE's direct vkQueuePresentKHR behaviour.
    find_package(games-frame-pacing QUIET CONFIG)
    if (TARGET games-frame-pacing::swappy_static)
        target_link_libraries(${BINNAME} PRIVATE
                games-frame-pacing::swappy_static)
        target_compile_definitions(${BINNAME} PRIVATE ROR_HAVE_SWAPPY)
        message(STATUS "AGDK Frame Pacing found - Vulkan Swappy enabled")
    else ()
        message(STATUS
                "AGDK Frame Pacing NOT found (expected outside a Gradle build). "
                "Vulkan presentation will use OGRE's direct fallback.")
    endif ()

    if (NOT TARGET cpufeatures)
        add_library(cpufeatures STATIC
                ${ANDROID_NDK}/sources/android/cpufeatures/cpu-features.c)
        target_include_directories(cpufeatures PUBLIC
                ${ANDROID_NDK}/sources/android/cpufeatures)
    endif ()

    # Link the leaf libraries explicitly rather than relying on OGRE to drag
    # them in. With OGRE_BUILD_DEPENDENCIES=OFF (which the superbuild sets so
    # the two ABIs cannot diverge) OGRE no longer references PNG or zlib, and
    # MyGUI's image loader then fails the final link with undefined png_*
    # symbols. Static libraries defer that resolution to the executable, so the
    # executable has to name them.
    set(ROR_ANDROID_LEAF_LIBS "")
    foreach (_leaf Freetype::Freetype PNG::PNG ZLIB::ZLIB)
        if (TARGET ${_leaf})
            list(APPEND ROR_ANDROID_LEAF_LIBS ${_leaf})
        endif ()
    endforeach ()

    # The render system and plugins have to be named too, and this is easy to
    # miss: on desktop they are shared objects discovered at runtime through
    # plugins.cfg, so nothing links them and the game still renders. On Android
    # they are static archives. Omitting them produces a library that builds and
    # links perfectly and then has no render system at all - Root::getRenderSystem
    # returns nothing and startup fails somewhere far from the cause.
    #
    # Only what is actually needed:
    #   RenderSystem_Vulkan            the only backend (D-002/D-003)
    #   Plugin_GLSLangProgramManager   compiles RTSS's GLSL to SPIR-V; without it
    #                                  Vulkan has no way to consume our shaders
    #   Codec_STBI                     PNG/JPG decoding. OgreMain has the
    #                                  compressed formats (DDS/ETC/ASTC/PVRTC)
    #                                  built in but not these, and the failure is
    #                                  silent: untextured geometry, not an error
    #   Plugin_ParticleFX              RoR uses particles throughout
    #
    # Deliberately absent: Plugin_OctreeSceneManager (GfxScene calls
    # createSceneManager() with no arguments, so the default is used) and
    # RenderSystem_GLES2 (there is no GLES path).
    set(ROR_ANDROID_OGRE_PLUGINS "")
    foreach (_plug RenderSystem_Vulkan Plugin_GLSLangProgramManager Codec_STBI Plugin_ParticleFX)
        if (TARGET ${_plug})
            list(APPEND ROR_ANDROID_OGRE_PLUGINS ${_plug})
        else ()
            message(WARNING "OGRE plugin target ${_plug} not found - the Android "
                            "build will be missing it at runtime.")
        endif ()
    endforeach ()

    set(ROR_OGRE_LINK_LIBS
            cpufeatures
            OgreMain
            OgreOverlay
            OgrePaging
            OgreRTShaderSystem
            OgreMeshLodGenerator
            OgreTerrain
            ${ROR_ANDROID_OGRE_PLUGINS}
            ${ROR_ANDROID_LEAF_LIBS})
else ()
    set(ROR_OGRE_LINK_LIBS ${OGRE_LIBRARIES})
endif ()

target_link_libraries(${BINNAME} PRIVATE
        Threads::Threads
        ${ROR_OGRE_LINK_LIBS}
        fmt::fmt
        )

# OIS is desktop-only and removed on Android (D-006) - see DependenciesConfig.
# On Android we take the headers and nothing else: the types are needed to
# compile, the library is never linked.
if (ROR_USE_OIS)
    target_link_libraries(${BINNAME} PRIVATE ois::ois)
    target_compile_definitions(${BINNAME} PRIVATE USE_OIS)
else ()
    target_include_directories(${BINNAME} PRIVATE ${ROR_OIS_INCLUDE_DIR})
endif ()

# MyGUI is REQUIRED on desktop but optional on Android while the touch-UI
# replacement (Phase 5) is undecided.
if (ROR_USE_MYGUI)
    target_link_libraries(${BINNAME} PRIVATE MyGUI::MyGUI)
    target_compile_definitions(${BINNAME} PRIVATE USE_MYGUI)
    if (TARGET MyGUI::OgrePlatform)
        target_link_libraries(${BINNAME} PRIVATE MyGUI::OgrePlatform)
    endif ()
endif ()
target_include_directories(${BINNAME} PRIVATE ${OGRE_INCLUDE_DIRS} ${RapidJSON_INCLUDE_DIRS})
target_compile_definitions(${BINNAME} PRIVATE $<$<PLATFORM_ID:WINDOWS>:MYGUI_STATIC>)

#  OPTIONAL DEPENDENCIES
# -----------------------

if (ROR_USE_OPENAL)
    target_link_libraries(${BINNAME} PRIVATE ${OPENAL_LIBRARY})
    target_include_directories(${BINNAME} PRIVATE ${OPENAL_INCLUDE_DIR})
    target_compile_definitions(${BINNAME} PRIVATE USE_OPENAL)
endif ()

if (ROR_USE_DISCORD_RPC)
    target_link_libraries(${BINNAME} PRIVATE discord-rpc::discord-rpc)
    target_compile_definitions(${BINNAME} PRIVATE USE_DISCORD_RPC)
endif ()

if (ROR_USE_SOCKETW)
    target_link_libraries(${BINNAME} PRIVATE SocketW::SocketW)
    target_compile_definitions(${BINNAME} PRIVATE USE_SOCKETW)
endif ()

if (ROR_USE_ANGELSCRIPT)
    target_link_libraries(${BINNAME} PRIVATE Angelscript::angelscript angelscript_addons)
    target_include_directories(${BINNAME} PRIVATE ${CMAKE_SOURCE_DIR}/external/angelscript_addons)
    target_compile_definitions(${BINNAME} PRIVATE USE_ANGELSCRIPT AS_USE_NAMESPACE)
endif ()

if (ROR_USE_CURL)
    target_link_libraries(${BINNAME} PRIVATE CURL::libcurl)
    target_compile_definitions(${BINNAME} PRIVATE USE_CURL)

    if (WIN32)
        target_compile_definitions(${BINNAME} PRIVATE WIN32_LEAN_AND_MEAN)
    endif ()
endif ()

if (ROR_USE_PAGED)
    target_link_libraries(${BINNAME} PRIVATE PagedGeometry::PagedGeometry)
    target_compile_definitions(${BINNAME} PRIVATE USE_PAGED)
endif ()

####################################################################################################
#  POST-BUILD STEPS
####################################################################################################

if (ROR_USE_PCH)
    target_precompile_headers(${BINNAME} PRIVATE pch.h)
endif ()

extract_pot("${SOURCE_FILES}")

# Configure plugins.cfg
# -----------------------
if (NOT WIN32)
    set(CFG_COMMENT_RENDERSYSTEM_D3D9 "# ")
endif ()

if (WIN32)
    set(CFG_COMMENT_RENDERSYSTEM_GL "# ")
endif ()

set(CFG_COMMENT_RENDERSYSTEM_D3D11 "# ")
set(CFG_COMMENT_RENDERSYSTEM_GL3PLUS "# ")

if (DEFINED OGRE_PLUGIN_DIR AND NOT WIN32)
    set(PLUGINS_FOLDER "${OGRE_PLUGIN_DIR}")
else ()
    set(PLUGINS_FOLDER ".")
endif ()

# Caelum was an OGRE *plugin*, loaded via plugins.cfg. With the library gone
# (Phase 6.3) the entries must be empty, or OGRE fails startup looking for a
# plugin that is no longer built.
set(CFG_OGRE_PLUGIN_CAELUM "")
set(CFG_OGRE_PLUGIN_CAELUM_D "")

configure_file(plugins.cfg.in ${RUNTIME_OUTPUT_DIRECTORY}/plugins.cfg)
configure_file(plugins_d.cfg.in ${RUNTIME_OUTPUT_DIRECTORY}/plugins_d.cfg)

# Copy resources to bin directory
# -----------------------
recursive_zip_folder("${CMAKE_SOURCE_DIR}/resources" "${RUNTIME_OUTPUT_DIRECTORY}/resources")
if (ROR_CREATE_CONTENT_FOLDER)
    recursive_zip_folder("${CMAKE_SOURCE_DIR}/content" "${RUNTIME_OUTPUT_DIRECTORY}/content")
endif ()

mirror_copy("${CMAKE_SOURCE_DIR}/resources/managed_materials" "${RUNTIME_OUTPUT_DIRECTORY}/resources/managed_materials")
# Android bundles both the packed archives and this loose material tree. Keep
# the mirror coupled to the resource-pack target so a shader deletion cannot be
# omitted by an otherwise-successful resource-only rebuild.
add_dependencies(zip_folder_resources mirror_copy_managed_materials)
fast_copy("${CMAKE_SOURCE_DIR}/resources/fonts" "${RUNTIME_OUTPUT_DIRECTORY}/languages")
fast_copy("${CMAKE_SOURCE_DIR}/languages" "${RUNTIME_OUTPUT_DIRECTORY}/languages")

# TODO: Run fixup_bundle instead
if (IS_DIRECTORY "${CMAKE_BINARY_DIR}/conan/bin")
    file(COPY "${CMAKE_BINARY_DIR}/conan/bin/" DESTINATION "${CMAKE_BINARY_DIR}/bin/")
endif ()


#  Install targets
# -----------------------
install(TARGETS ${BINNAME} DESTINATION . COMPONENT "Base_Game")

install(DIRECTORY ${CMAKE_SOURCE_DIR}/resources/fonts/ DESTINATION languages COMPONENT "Base_Game")
install(DIRECTORY ${CMAKE_SOURCE_DIR}/languages/ DESTINATION languages COMPONENT "Base_Game" FILES_MATCHING PATTERN "*.mo" )
install(DIRECTORY ${RUNTIME_OUTPUT_DIRECTORY}/resources/ DESTINATION resources COMPONENT "Base_Game")
install(DIRECTORY ${RUNTIME_OUTPUT_DIRECTORY}/content/ DESTINATION content COMPONENT "Base_Content")

if (WIN32)
    install(FILES ${RUNTIME_OUTPUT_DIRECTORY}/plugins.cfg DESTINATION . COMPONENT "Base_Game")
    install(FILES ${CMAKE_SOURCE_DIR}/tools/windows/.itch.toml DESTINATION . COMPONENT "Base_Game")
    install(CODE "file(GLOB files ${RUNTIME_OUTPUT_DIRECTORY}/*.dll)
            file(INSTALL \${files} DESTINATION \${CMAKE_INSTALL_PREFIX})" COMPONENT "Base_Game")
    install(CODE "file(GLOB files ${RUNTIME_OUTPUT_DIRECTORY}/*.exe)
            file(INSTALL \${files} DESTINATION \${CMAKE_INSTALL_PREFIX})" COMPONENT "Base_Game")
else ()
    set(PLUGINS_FOLDER "lib")
    configure_file(plugins.cfg.in ${CMAKE_CURRENT_BINARY_DIR}/plugins-install.cfg)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/plugins-install.cfg DESTINATION . RENAME plugins.cfg)
    install(PROGRAMS ${CMAKE_SOURCE_DIR}/tools/linux/RunTrussline DESTINATION .)
    install(FILES ${CMAKE_SOURCE_DIR}/tools/linux/.itch.toml DESTINATION .)
    install(CODE "file(GLOB_RECURSE files ${RUNTIME_OUTPUT_DIRECTORY}/*.so)
            file(INSTALL \${files} DESTINATION \${CMAKE_INSTALL_PREFIX}/lib FOLLOW_SYMLINK_CHAIN)")
endif ()


#  CPack
# -----------------------
set(CPACK_PACKAGE_NAME "Trussline")
set(CPACK_PACKAGE_FILE_NAME "trussline-${CMAKE_PROJECT_VERSION}-${ROR_BUILD_INSTALLER}")
set(CPACK_PACKAGE_DESCRIPTION "Trussline soft-body vehicle simulator")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Trussline is a GPLv3 soft-body vehicle simulator for desktop and Android.")
set(CPACK_PACKAGE_CONTACT "YDTHobby")
set(CPACK_PACKAGE_VENDOR "YDTHobby")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/tools/windows/license.rtf")
set(CPACK_PACKAGE_EXECUTABLES "Trussline" "Trussline")


if (WIN32 AND NOT ROR_BUILD_INSTALLER STREQUAL "Off")
    set(CPACK_GENERATOR INNOSETUP)
    set(CPACK_ADD_REMOVE TRUE)
    set(CPACK_RESOURCE_FILE_README "${CMAKE_SOURCE_DIR}/tools/windows/AfterInstall.txt")
    set(CPACK_CREATE_DESKTOP_LINKS "Trussline")

    set(CPACK_INNOSETUP_ALLOW_CUSTOM_DIRECTORY ON)
    set(CPACK_INNOSETUP_USE_MODERN_WIZARD ON)
    set(CPACK_INNOSETUP_SETUP_AppId "{{A0D80F43-DCBD-45B0-94C9-492C413B084A}")

    set(CPACK_PACKAGE_INSTALL_DIRECTORY "${CPACK_PACKAGE_NAME}")

    cpack_add_component("Base_Game"     DISPLAY_NAME "Game" GROUP "Main" REQUIRED TRUE)
    cpack_add_component("Base_Content"  DISPLAY_NAME "Starter content" GROUP "Main")
    
    file(DOWNLOAD "https://download.microsoft.com/download/1/7/1/1718CCC4-6315-4D8E-9543-8E28A4E18C4C/dxwebsetup.exe" "${CMAKE_BINARY_DIR}/dxwebsetup.exe")
    file(DOWNLOAD "https://aka.ms/vs/17/release/vc_redist.x86.exe" "${CMAKE_BINARY_DIR}/vc_redist.x86.exe")
    file(DOWNLOAD "https://aka.ms/vs/17/release/vc_redist.x64.exe" "${CMAKE_BINARY_DIR}/vc_redist.x64.exe")
    configure_file("${CMAKE_SOURCE_DIR}/tools/windows/dependencies.iss" "${CMAKE_BINARY_DIR}/dependencies.iss" @ONLY)
    set(CPACK_INNOSETUP_EXTRA_SCRIPTS "${CMAKE_BINARY_DIR}/dependencies.iss")

else ()
    set(CPACK_GENERATOR ZIP)
endif ()

include(CPack)
