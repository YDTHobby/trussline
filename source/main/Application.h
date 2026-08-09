/*
    This source file is part of Rigs of Rods
    Copyright 2005-2012 Pierre-Michel Ricordel
    Copyright 2007-2012 Thomas Fischer
    Copyright 2013-2023 Petr Ohlidal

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

/// @file   Application.h
/// @author Petr Ohlidal
/// @date   05/2014
/// @brief  Central state/object manager and communications hub.

#pragma once

#include "BitFlags.h"
#include "CVar.h"
#include "ForwardDeclarations.h"
#include "Str.h"
#include "VehicleTypes.h"

#include <fmt/format.h>
#include <OgreStringConverter.h>

#include <assert.h>
#include <string>

#define ROR_ASSERT(_EXPR)  assert(_EXPR)

#define CHARACTER_ANIM_NAME_LEN 10 // Restricted for networking

// OGRE resource group names
#define RGN_TEMP "Temp"
#define RGN_CACHE "Cache"
#define RGN_THUMBNAILS "Thumbnails" // Repository UI - mod previews (one per resource)
#define RGN_REPO_ATTACHMENTS "RepoAttachments" // Repository UI - images in description text (any number per resource)
#define RGN_CONFIG "Config"
#define RGN_CONTENT "Content"
#define RGN_SAVEGAMES "Savegames"
#define RGN_MANAGED_MATS "ManagedMaterials"
#define RGN_SCRIPTS "Scripts"
#define RGN_LOGS "Logs"

// Legacy macros
#define TOSTRING(x)     Ogre::StringConverter::toString(x)
#define PARSEINT(x)     Ogre::StringConverter::parseInt(x)
#define PARSEREAL(x)    Ogre::StringConverter::parseReal(x)
#define HydraxLOG(msg)  Ogre::LogManager::getSingleton().logMessage("[Hydrax] " + Ogre::String(msg));

namespace RoR {

// ------------------------------------------------------------------------------------------------
// Global definitions and enumerations
// ------------------------------------------------------------------------------------------------

/// @addtogroup GameState Game state
/// @{

/// @addtogroup MsgQueue Message queue
/// @{

/// Global gameplay message loop, see `struct Message` in GameContext.h
enum MsgType
{
    // CHECKLIST for adding new message types:
    // * Provide name as string constant - see `MsgTypeToString()` in Application.cpp
    // * Register it with AngelScript - see `RegisterMessageQueue()` in 'scripting/bindings/MsgQueueAngelscript.cpp'
    // * Allow/Deny pushing from AngelScript - see `pushMessage()` in 'scripting/GameScript.cpp'
    // * Document the AngelScript usage - see 'doc/angelscript/Script2Game/globals.h'.
    // * Make it do something useful in 'main.cpp' ;)

    MSG_INVALID,
    // Application
    MSG_APP_SHUTDOWN_REQUESTED,
    MSG_APP_SCREENSHOT_REQUESTED,
    MSG_APP_DISPLAY_FULLSCREEN_REQUESTED,
    MSG_APP_DISPLAY_WINDOWED_REQUESTED,
    MSG_APP_MODCACHE_LOAD_REQUESTED,
    MSG_APP_MODCACHE_UPDATE_REQUESTED,
    MSG_APP_MODCACHE_PURGE_REQUESTED,
    MSG_APP_LOAD_SCRIPT_REQUESTED,         //!< Payload = RoR::LoadScriptRequest* (owner)
    MSG_APP_UNLOAD_SCRIPT_REQUESTED,       //!< Payload = RoR::ScriptUnitId_t* (owner)
    MSG_APP_SCRIPT_THREAD_STATUS,          //!< Payload = RoR::ScriptEventArgs* (owner)
    MSG_APP_REINIT_INPUT_REQUESTED,
    // Networking
    MSG_NET_CONNECT_REQUESTED,
    MSG_NET_CONNECT_STARTED,
    MSG_NET_CONNECT_PROGRESS,
    MSG_NET_CONNECT_SUCCESS,
    MSG_NET_CONNECT_FAILURE,
    MSG_NET_SERVER_KICK,
    MSG_NET_DISCONNECT_REQUESTED,
    MSG_NET_USER_DISCONNECT,
    MSG_NET_RECV_ERROR,
    MSG_NET_REFRESH_SERVERLIST_SUCCESS,    //!< Payload = GUI::MpServerInfoVec* (owner)
    MSG_NET_REFRESH_SERVERLIST_FAILURE,    //!< Payload = RoR::CurlFailInfo* (owner)
    MSG_NET_REFRESH_REPOLIST_SUCCESS,      //!< Payload = GUI::ResourcesCollection* (owner)
    MSG_NET_OPEN_RESOURCE_SUCCESS,         //!< Payload = GUI::ResourcesCollection* (owner)
    MSG_NET_REFRESH_REPOLIST_FAILURE,      //!< Payload = RoR::CurlFailInfo* (owner)
    MSG_NET_FETCH_AI_PRESETS_SUCCESS,      //!< Description = JSON string
    MSG_NET_DOWNLOAD_REPOIMAGE_SUCCESS,    //!< Payload = RoR::RepoImageDownloadRequest* (owner)
    MSG_NET_DOWNLOAD_REPOIMAGE_FAILURE,    //!< Payload = RoR::RepoImageDownloadRequest* (owner)
    MSG_NET_FETCH_AI_PRESETS_FAILURE,      //!< Description = message
    MSG_NET_ADD_PEEROPTIONS_REQUESTED,     //!< Payload = RoR::PeerOptionsRequest* (owner)
    MSG_NET_REMOVE_PEEROPTIONS_REQUESTED,  //!< Payload = RoR::PeerOptionsRequest* (owner)
    MSG_NET_DOWNLOAD_REPOFILE_REQUESTED,   //!< Payload = RoR::RepoFileInstallRequest* (owner)
    MSG_NET_DOWNLOAD_REPOFILE_SUCCESS,     //!< Payload = RoR::RepoFileInstallRequest* (owner)
    MSG_NET_DOWNLOAD_REPOFILE_FAILURE,     //!< Payload = RoR::RepoFileInstallRequest* (owner)
    MSG_NET_DOWNLOAD_REPOFILE_PROGRESS,    //!< Payload = int* (owner)
    // Simulation
    MSG_SIM_PAUSE_REQUESTED,
    MSG_SIM_UNPAUSE_REQUESTED,
    MSG_SIM_LOAD_TERRN_REQUESTED,
    MSG_SIM_LOAD_SAVEGAME_REQUESTED,
    MSG_SIM_UNLOAD_TERRN_REQUESTED,
    MSG_SIM_SPAWN_ACTOR_REQUESTED,         //!< Payload = RoR::ActorSpawnRequest* (owner)
    MSG_SIM_MODIFY_ACTOR_REQUESTED,        //!< Payload = RoR::ActorModifyRequest* (owner)
    MSG_SIM_DELETE_ACTOR_REQUESTED,        //!< Payload = RoR::ActorPtr* (owner)
    MSG_SIM_SEAT_PLAYER_REQUESTED,         //!< Payload = RoR::ActorPtr (owner) | nullptr
    MSG_SIM_TELEPORT_PLAYER_REQUESTED,     //!< Payload = Ogre::Vector3* (owner)
    MSG_SIM_HIDE_NET_ACTOR_REQUESTED,      //!< Payload = ActorPtr* (owner)
    MSG_SIM_UNHIDE_NET_ACTOR_REQUESTED,    //!< Payload = ActorPtr* (owner)
    MSG_SIM_MUTE_NET_ACTOR_REQUESTED,      //!< Payload = ActorPtr* (owner)
    MSG_SIM_UNMUTE_NET_ACTOR_REQUESTED,    //!< Payload = ActorPtr* (owner)
    MSG_SIM_SCRIPT_EVENT_TRIGGERED,        //!< Payload = RoR::ScriptEventArgs* (owner)
    MSG_SIM_SCRIPT_CALLBACK_QUEUED,        //!< Payload = RoR::ScriptCallbackArgs* (owner)
    MSG_SIM_ACTOR_LINKING_REQUESTED,       //!< Payload = RoR::ActorLinkingRequest* (owner)
    MSG_SIM_ADD_FREEFORCE_REQUESTED,       //!< Payload = RoR::FreeForceRequest* (owner)
    MSG_SIM_MODIFY_FREEFORCE_REQUESTED,    //!< Payload = RoR::FreeForceRequest* (owner)
    MSG_SIM_REMOVE_FREEFORCE_REQUESTED,    //!< Payload = RoR::FreeForceID_t* (owner)
    // GUI
    MSG_GUI_OPEN_MENU_REQUESTED,
    MSG_GUI_CLOSE_MENU_REQUESTED,
    MSG_GUI_OPEN_SELECTOR_REQUESTED,       //!< Payload = LoaderType* (owner), Description = GUID | empty
    MSG_GUI_CLOSE_SELECTOR_REQUESTED,
    MSG_GUI_MP_CLIENTS_REFRESH,
    MSG_GUI_SHOW_MESSAGE_BOX_REQUESTED,    //!< Payload = MessageBoxConfig* (owner)
    MSG_GUI_HIDE_MESSAGE_BOX_REQUESTED,
    MSG_GUI_REFRESH_TUNING_MENU_REQUESTED,
    MSG_GUI_SHOW_CHATBOX_REQUESTED,        //!< Description = message or server command to pre-fill in the chatbox (deleting whatever was there previously)
    MSG_GUI_OPEN_MP_SETTINGS_REQUESTED,
    // Editing
    MSG_EDI_MODIFY_GROUNDMODEL_REQUESTED,  //!< Payload = RoR::ground_model_t* (weak)
    MSG_EDI_ENTER_TERRN_EDITOR_REQUESTED,
    MSG_EDI_LEAVE_TERRN_EDITOR_REQUESTED,
    MSG_EDI_SAVE_TERRN_CHANGES_REQUESTED,
    MSG_EDI_LOAD_BUNDLE_REQUESTED,         //!< Payload = RoR::CacheEntryPtr* (owner)
    MSG_EDI_RELOAD_BUNDLE_REQUESTED,       //!< Payload = RoR::CacheEntryPtr* (owner)
    MSG_EDI_UNLOAD_BUNDLE_REQUESTED,       //!< Payload = RoR::CacheEntryPtr* (owner)
    MSG_EDI_DELETE_BUNDLE_REQUESTED,       //!< Description = filename
    MSG_EDI_CREATE_PROJECT_REQUESTED,      //!< Payload = RoR::CreateProjectRequest* (owner)
    MSG_EDI_MODIFY_PROJECT_REQUESTED,      //!< Payload = RoR::UpdateProjectRequest* (owner)
    MSG_EDI_DELETE_PROJECT_REQUESTED,      //!< Payload = RoR::CacheEntryPtr* (owner)
    MSG_EDI_ADD_FREEBEAMGFX_REQUESTED,     //!< Payload = RoR::FreeBeamGfxRequest* (owner)
    MSG_EDI_MODIFY_FREEBEAMGFX_REQUESTED,  //!< Payload = RoR::FreeBeamGfxRequest* (owner)
    MSG_EDI_DELETE_FREEBEAMGFX_REQUESTED,  //!< Payload = RoR::FreeBeamGfxID_t* (owner)
};

const char* MsgTypeToString(MsgType type);

/// @} // addtogroup MsgQueue

} // namespace RoR

namespace RigDef
{
enum class Keyword
{
    // IMPORTANT! If you add a value here, you must also modify `RigDef::Regexes::IDENTIFY_KEYWORD`, it relies on numeric values of this enum.

    INVALID = 0,

    ADD_ANIMATION = 1,
    AIRBRAKES,
    ANIMATORS,
    ANTILOCKBRAKES,
    ASSETPACKS,
    AUTHOR,
    AXLES,
    BACKMESH,
    BEAMS,
    BRAKES,
    CAB,
    CAMERARAIL,
    CAMERAS,
    CINECAM,
    COLLISIONBOXES,
    COMMANDS,
    COMMANDS2,
    COMMENT,
    CONTACTERS,
    CRUISECONTROL,
    CUSTOMDASHBOARDINPUTS,
    DEFAULT_SKIN,
    DESCRIPTION,
    DETACHER_GROUP,
    DISABLEDEFAULTSOUNDS,
    ENABLE_ADVANCED_DEFORMATION,
    END,
    END_COMMENT,
    END_DESCRIPTION,
    END_SECTION,
    ENGINE,
    ENGOPTION,
    ENGTURBO,
    ENVMAP,
    EXHAUSTS,
    EXTCAMERA,
    FILEFORMATVERSION,
    FILEINFO,
    FIXES,
    FLARES,
    FLARES2,
    FLARES3,
    FLAREGROUPS_NO_IMPORT,
    FLEXBODIES,
    FLEXBODY_CAMERA_MODE,
    FLEXBODYWHEELS,
    FORSET,
    FORVERT,
    FORWARDCOMMANDS,
    FUSEDRAG,
    GLOBALS,
    GUID,
    GUISETTINGS,
    HELP,
    HIDEINCHOOSER,
    HOOKGROUP, // obsolete, ignored
    HOOKS,
    HYDROS,
    IMPORTCOMMANDS,
    INTERAXLES,
    LOCKGROUPS,
    LOCKGROUP_DEFAULT_NOLOCK,
    MANAGEDMATERIALS,
    MATERIALFLAREBINDINGS,
    MESHWHEELS,
    MESHWHEELS2,
    MINIMASS,
    NODECOLLISION, // obsolete
    NODES,
    NODES2,
    PARTICLES,
    PISTONPROPS,
    PROP_CAMERA_MODE,
    PROPS,
    RAILGROUPS,
    RESCUER,
    RIGIDIFIERS, // obsolete
    ROLLON,
    ROPABLES,
    ROPES,
    ROTATORS,
    ROTATORS2,
    SCREWPROPS,
    SCRIPTS,
    SECTION,
    SECTIONCONFIG,
    SET_BEAM_DEFAULTS,
    SET_BEAM_DEFAULTS_SCALE,
    SET_COLLISION_RANGE,
    SET_DEFAULT_MINIMASS,
    SET_INERTIA_DEFAULTS,
    SET_MANAGEDMATERIALS_OPTIONS,
    SET_NODE_DEFAULTS,
    SET_SHADOWS,
    SET_SKELETON_SETTINGS,
    SHOCKS,
    SHOCKS2,
    SHOCKS3,
    SLIDENODE_CONNECT_INSTANTLY,
    SLIDENODES,
    SLOPE_BRAKE,
    SOUNDSOURCES,
    SOUNDSOURCES2,
    SPEEDLIMITER,
    SUBMESH,
    SUBMESH_GROUNDMODEL,
    TEXCOORDS,
    TIES,
    TORQUECURVE,
    TRACTIONCONTROL,
    TRANSFERCASE,
    TRIGGERS,
    TURBOJETS,
    TURBOPROPS,
    TURBOPROPS2,
    VIDEOCAMERA,
    WHEELDETACHERS,
    WHEELS,
    WHEELS2,
    WINGS
};

const char* KeywordToString(Keyword keyword);

} // namespace RigDef

namespace RoR
{

enum class AppState
{
    BOOTSTRAP,          //!< Initial state
    MAIN_MENU,
    SIMULATION,
    SHUTDOWN,
    PRINT_HELP_EXIT,
    PRINT_VERSION_EXIT,
};

enum class MpState
{
    DISABLED,  //!< Not connected for whatever reason.
    CONNECTING,
    CONNECTED,
};

enum class SimState
{
    OFF,
    RUNNING,
    PAUSED,
    EDITOR_MODE //!< Hacky, but whatever... added by Ulteq, 2016
};

/// @} // addtogroup GameState

/// @addtogroup Gameplay
/// @{

/// @addtogroup Trucks
/// @{

// `SimGearboxMode` moved (unchanged) to VehicleTypes.h so Engine.h needs no
// application umbrella; its `ToLocalizedString` stays application-side here.
std::string ToLocalizedString(SimGearboxMode e);

/// @}
/// @}

enum class GfxShadowType
{
    NONE,
    PSSM
};
std::string ToLocalizedString(GfxShadowType e);

enum class GfxExtCamMode
{
    NONE,
    STATIC,
    PITCHING,
};
std::string ToLocalizedString(GfxExtCamMode e);

enum class GfxTexFilter
{
    NONE,
    BILINEAR,
    TRILINEAR,
    ANISOTROPIC,
};
std::string ToLocalizedString(GfxTexFilter e);

enum class GfxVegetation
{
    NONE,
    x20PERC,
    x50PERC,
    FULL,
};
std::string ToLocalizedString(GfxVegetation e);

enum class GfxFlaresMode
{
    NONE,                    //!< None (fastest)
    NO_LIGHTSOURCES,         //!< No light sources
    CURR_VEHICLE_HEAD_ONLY,  //!< Only current vehicle, main lights
    ALL_VEHICLES_HEAD_ONLY,  //!< All vehicles, main lights
    ALL_VEHICLES_ALL_LIGHTS, //!< All vehicles, all lights
};
static_assert(static_cast<int>(GfxFlaresMode::NONE) == 0, "Actor's default flare snapshot requires NONE == 0");
std::string ToLocalizedString(GfxFlaresMode e);

// Collapsed from six modes to two (ROADMAP 6.3). Everything between NONE and
// HYDRAX either rendered the scene multiple times into RTTs - unpayable
// bandwidth on a tiler (6.1) - or depended on the last Cg program in the
// repository; Hydrax additionally generated Cg in code. One owned shader
// water replaces the lot on every platform. Legacy config strings still parse
// (AppConfig.cpp maps them all to TRUSSLINE) so existing installs migrate
// silently.
enum class GfxWaterMode
{
    NONE,       //!< None
    TRUSSLINE,  //!< Trussline water - owned unified shader, no RTT, no Cg
};
std::string ToLocalizedString(GfxWaterMode e);

enum class GfxSkyMode
{
    SANDSTORM,  //!< Sandstorm (fastest)
    TRUSSLINE,  //!< Trussline procedural sky
    SKYX,       //!< SkyX (best looking, slower)
};
std::string ToLocalizedString(GfxSkyMode e);

enum class EfxReverbEngine
{
    NONE,
    REVERB,
    EAXREVERB,
};
std::string ToLocalizedString(EfxReverbEngine e);

enum class IoInputGrabMode
{
    NONE,
    ALL,
    DYNAMIC,
};
std::string ToLocalizedString(IoInputGrabMode e);

enum class SimResetMode
{
    HARD = 0, // 'sim_soft_reset=false'
    SOFT = 1  // 'sim_soft_reset=true'
};
std::string ToLocalizedString(SimResetMode e);

/// See `UiPresets[]` list in GUIManager.cpp (declared extern in GUIManager.h)
// Do NOT change numbers - used for indexing `RoR::UiPresetEntry::uip_values`
enum class UiPreset
{
    NOVICE,
    REGULAR,
    EXPERT,
    MINIMALLIST,
    Count
};
std::string ToLocalizedString(UiPreset e);

enum VisibilityMasks
{
    DEPTHMAP_ENABLED  = BITMASK(1),
    DEPTHMAP_DISABLED = BITMASK(2),
    HIDE_MIRROR       = BITMASK(3),
};

enum LoaderType //!< Search mode for `ModCache::Query()` & Operation mode for `GUI::MainSelector`
{
    LT_None,
    LT_Terrain,   // Invocable from GUI; No script alias, used in main menu
    LT_Vehicle,   // Script "vehicle",   ext: truck car
    LT_Truck,     // Script "truck",     ext: truck car
    LT_Car,       // Script "car",       ext: car
    LT_Boat,      // Script "boat",      ext: boat
    LT_Airplane,  // Script "airplane",  ext: airplane
    LT_Trailer,   // Script "trailer",   ext: trailer
    LT_Train,     // Script "train",     ext: train
    LT_Load,      // Script "load",      ext: load
    LT_Extension, // Script "extension", ext: trailer load
    LT_Skin,      // No script alias, invoked automatically
    LT_AllBeam,   // Invocable from GUI; Script "all",  ext: truck car boat airplane train load
    LT_AddonPart, // No script alias, invoked manually, ext: addonpart
    LT_Tuneup,    // No script alias, invoked manually, ext: tuneup
    LT_AssetPack, // No script alias, invoked manually, ext: assetpack
    LT_DashBoard, // No script alias, invoked manually, ext: dashboard
    LT_Gadget,    // No script alias, invoked manually, ext: gadget
};

enum CacheCategoryId
{
    CID_None = 0,

    CID_DashboardsGeneric = 200,
    CID_DashboardsTruck = 201,
    CID_DashboardsBoat = 202,
    CID_DashboardsRtt = 203,

    CID_GadgetsGeneric = 300,
    CID_GadgetsActor = 301,
    CID_GadgetsTerrain = 302,

    CID_Projects = 8000, //!< For truck files under 'projects/' directory, to allow listing from editors.
    CID_Tuneups = 8001, //!< For unsorted tuneup files.

    CID_Max = 9000, //!< SPECIAL VALUE - Maximum allowed to be present in any mod files.
    CID_Unsorted = 9990,
    CID_All = 9991,
    CID_Fresh = 9992,
    CID_Hidden = 9993,
    CID_SearchResults = 9994,
};

// Dynamic visibility control (value 0 and higher is cinecam index) - common to 'props' and 'flexbodies'
// DO NOT MODIFY NUMBERS - de/serialized from/to truck definition file, see RigDef_File.h and 'ActorExport.cpp'
typedef int CameraMode_t;
static CameraMode_t CAMERA_MODE_ALWAYS_HIDDEN = -3;
static CameraMode_t CAMERA_MODE_ALWAYS_VISIBLE = -2;
static CameraMode_t CAMERA_MODE_3RDPERSON_ONLY = -1;

enum class TObjSpecialObject
{
    // Exported to AngelScript:
    NONE,
    TRUCK,
    LOAD,
    MACHINE,
    BOAT,
    TRUCK2, //!< Free position (not auto-adjusted to fit terrain or water surface)

    // Not exported to AngelScript:
    GRID,
    // Road types
    ROAD,
    ROAD_BORDER_LEFT,
    ROAD_BORDER_RIGHT,
    ROAD_BORDER_BOTH,
    ROAD_BRIDGE_NO_PILLARS,
    ROAD_BRIDGE,
};
const char* TObjSpecialObjectToString(TObjSpecialObject val);

enum VideoCamRole
{
    // DO NOT CHANGE NUMBERS, they match 'videocamera/camera_role' parameter in the .truck file

    VCAM_ROLE_VIDEOCAM = -1,
    VCAM_ROLE_TRACKING_VIDEOCAM = 0,
    VCAM_ROLE_MIRROR = 1, //!< Flips the video output and when not in driver cam, acts like a natural mirror, not a screen.
    VCAM_ROLE_MIRROR_NOFLIP = 2, //!< Same as VCAM_ROLE_MIRROR, but without flipping the texture horizontally (expects texcoords to be already flipped in the mesh)

    // Internal types
    VCAM_ROLE_TRACKING_MIRROR = -1001, //!< A MIRROR(1) with tracking node set
    VCAM_ROLE_TRACKING_MIRROR_NOFLIP = -1002, //!< A MIRROR_NOFLIP(2) with tracking node set

    VCAM_ROLE_MIRROR_PROP_LEFT = -2001, //!< The classic 'special prop/rear view mirror'
    VCAM_ROLE_MIRROR_PROP_RIGHT = -2002, //!< The classic 'special prop/rear view mirror'

    VCAM_ROLE_INVALID = -9999,
};

// ------------------------------------------------------------------------------------------------
// Global variables
// ------------------------------------------------------------------------------------------------

namespace App {

// App
extern CVar* app_state;
extern CVar* app_language;
extern CVar* app_country;
extern CVar* app_skip_main_menu;
extern CVar* app_async_physics;
extern CVar* app_num_workers;
extern CVar* app_screenshot_format;
extern CVar* app_rendersys_override;
extern CVar* app_extra_mod_path;
extern CVar* app_force_cache_purge;
extern CVar* app_force_cache_update;
extern CVar* app_disable_online_api;
extern CVar* app_config_long_names;
extern CVar* app_custom_scripts;
extern CVar* app_recent_scripts;

// Simulation
extern CVar* sim_state;
extern CVar* sim_terrain_name;
extern CVar* sim_terrain_gui_name;
extern CVar* sim_spawn_running;
extern CVar* sim_replay_enabled;
extern CVar* sim_replay_length;
extern CVar* sim_replay_stepping;
extern CVar* sim_realistic_commands;
extern CVar* sim_races_enabled;
extern CVar* sim_no_collisions;
extern CVar* sim_no_self_collisions;
extern CVar* sim_gearbox_mode;
extern CVar* sim_soft_reset_mode;
extern CVar* sim_quickload_dialog;
extern CVar* sim_live_repair_interval; //!< Hold EV_COMMON_REPAIR_TRUCK to enter LiveRepair mode. 0 or negative interval disables.
extern CVar* sim_tuning_enabled;

// Multiplayer
extern CVar* mp_state;
extern CVar* mp_join_on_startup;
extern CVar* mp_chat_auto_hide;
extern CVar* mp_hide_net_labels;
extern CVar* mp_hide_own_net_label;
extern CVar* mp_pseudo_collisions;
extern CVar* mp_server_host;
extern CVar* mp_server_port;
extern CVar* mp_server_password;
extern CVar* mp_player_name;
extern CVar* mp_player_token;
extern CVar* mp_api_url;
extern CVar* mp_cyclethru_net_actors; //!< Include remote actors when cycling through with CTRL + [ and CTRL + ]

// New remote API
extern CVar* remote_query_url;

// Diagnostic
extern CVar* diag_auto_spawner_report;
extern CVar* diag_camera;
extern CVar* diag_trace_globals;
extern CVar* diag_rig_log_node_import;
extern CVar* diag_rig_log_node_stats;
extern CVar* diag_truck_mass;
extern CVar* diag_envmap;
extern CVar* diag_videocameras;
extern CVar* diag_export_actor_scene; //!< Path prefix; if set, each spawned actor's node/beam arrays are dumped for the solver harness
extern CVar* diag_preset_terrain;
extern CVar* diag_preset_spawn_pos;
extern CVar* diag_preset_spawn_rot;
extern CVar* diag_preset_vehicle;
extern CVar* diag_preset_vehicle_count; //!< int 1-4; repeats the preselected vehicle for short scaling benchmarks
extern CVar* diag_preset_veh_config;
extern CVar* diag_preset_veh_enter;
extern CVar* diag_preset_materials;
extern CVar* diag_camera_auto_orbit; //!< float degrees/second; deterministic vehicle visual-inspection aid
extern CVar* diag_sky_time; //!< float day fraction (0=midnight, 0.5=noon) applied at terrain load; negative disables
extern CVar* diag_shadow_debug_overlay; //!< bool; shows the live shadow maps on screen to verify caster depth
extern CVar* diag_shadow_debug_pssm;    //!< bool; tints shadow receivers per cascade, to prove the receiver runs at all
extern CVar* diag_shadow_cascade_stats; //!< bool; logs per-cascade caster counts and split ranges, without sampling the maps
extern CVar* diag_material_probe;       //!< string material name; reports how it resolves under the shadergen scheme (mod triage)
extern CVar* diag_overdraw_stats;       //!< bool; logs viewport batch/tri counts and fps for the 6.1 front-to-back A/B
extern CVar* diag_auto_screenshot_delay; //!< float seconds after entering simulation; zero disables
extern CVar* diag_auto_unload_terrain_delay; //!< float seconds after entering simulation; zero disables
extern CVar* diag_vehicle_auto_drive; //!< float powered-motion duration in seconds; zero disables
extern CVar* diag_vehicle_auto_drive_delay; //!< float seconds of manual control before auto-drive; zero preserves immediate start
extern CVar* diag_vehicle_auto_drive_settle_delay; //!< float idle seconds after manual window before sampling route origin
extern CVar* diag_vehicle_auto_drive_cycle; //!< float seconds per repeated steering cycle; zero preserves one-shot phases
extern CVar* diag_vehicle_auto_drive_route_radius; //!< float circular route radius in metres; zero preserves timed steering
extern CVar* diag_log_console_echo;
extern CVar* diag_log_beam_break;
extern CVar* diag_log_beam_deform;
extern CVar* diag_log_beam_trigger;
extern CVar* diag_simple_materials;
extern CVar* diag_warning_texture;
extern CVar* diag_hide_broken_beams;
extern CVar* diag_hide_beam_stress;
extern CVar* diag_hide_wheel_info;
extern CVar* diag_hide_wheels;
extern CVar* diag_hide_nodes;
extern CVar* diag_terrn_log_roads;
extern CVar* diag_actor_dump;
extern CVar* diag_allow_window_resize;
extern CVar* diag_use_mygui_logfile;
extern CVar* diag_load_devel_scripts;
extern CVar* diag_profiler_enabled;
extern CVar* diag_profiler_rate;

// System
extern CVar* sys_process_dir;
extern CVar* sys_user_dir;
extern CVar* sys_config_dir;
extern CVar* sys_cache_dir;
extern CVar* sys_thumbnails_dir;
extern CVar* sys_logs_dir;
extern CVar* sys_resources_dir;
extern CVar* sys_profiler_dir;
extern CVar* sys_savegames_dir;
extern CVar* sys_screenshot_dir;
extern CVar* sys_scripts_dir;
extern CVar* sys_projects_dir;
extern CVar* sys_repo_attachments_dir;

// OS command line
extern CVar* cli_server_host;
extern CVar* cli_server_port;
extern CVar* cli_preset_vehicle;
extern CVar* cli_preset_veh_config;
extern CVar* cli_preset_terrain;
extern CVar* cli_preset_spawn_pos;
extern CVar* cli_preset_spawn_rot;
extern CVar* cli_preset_veh_enter;
extern CVar* cli_force_cache_update;
extern CVar* cli_resume_autosave;
extern CVar* cli_custom_scripts;

// Input - Output
extern CVar* io_analog_smoothing;
extern CVar* io_analog_sensitivity;
extern CVar* io_blink_lock_range;
extern CVar* io_ffb_enabled;
extern CVar* io_ffb_camera_gain;
extern CVar* io_ffb_center_gain;
extern CVar* io_ffb_master_gain;
extern CVar* io_ffb_stress_gain;
extern CVar* io_input_grab_mode;
extern CVar* io_arcade_controls;
extern CVar* io_hydro_coupling;
extern CVar* io_outgauge_mode;
extern CVar* io_outgauge_ip;
extern CVar* io_outgauge_port;
extern CVar* io_outgauge_delay;
extern CVar* io_outgauge_id;
extern CVar* io_discord_rpc;
extern CVar* io_invert_orbitcam;

// Audio
extern CVar* audio_master_volume;
extern CVar* audio_enable_creak;
extern CVar* audio_enable_obstruction;
extern CVar* audio_force_obstruction_inside_vehicles;
extern CVar* audio_enable_occlusion;
extern CVar* audio_enable_directed_sounds;
extern CVar* audio_enable_reflection_panning;
extern CVar* audio_enable_efx;
extern CVar* audio_engine_controls_environmental_audio;
extern CVar* audio_efx_reverb_engine;
extern CVar* audio_default_efx_preset;
extern CVar* audio_force_listener_efx_preset;
extern CVar* audio_device_name;
extern CVar* audio_doppler_factor;
extern CVar* audio_menu_music;
extern CVar* audio_sim_pause_disables_doppler_effect;

// Graphics
extern CVar* gfx_flares_mode;
extern CVar* gfx_polygon_mode;
extern CVar* gfx_shadow_type;
extern CVar* gfx_extcam_mode;
extern CVar* gfx_sky_mode;
extern CVar* gfx_sky_time_cycle;
extern CVar* gfx_sky_time_speed;
extern CVar* gfx_texture_filter;
extern CVar* gfx_vegetation_mode;
extern CVar* gfx_water_mode;
extern CVar* gfx_anisotropy;
extern CVar* gfx_water_waves;
extern CVar* gfx_particles_mode;
extern CVar* gfx_particle_budget;     //!< int percent; bounds shared dust/splash/ripple pools without disabling particle features
extern CVar* gfx_enable_videocams;
extern CVar* gfx_window_videocams;
extern CVar* gfx_videocam_fps;        //!< int per-camera target refresh rate; render work is phase-staggered across cameras
extern CVar* gfx_videocam_scale;      //!< float; creation-time scale for vehicle camera render-target dimensions
extern CVar* gfx_auxiliary_shadow_updates; //!< bool; regenerate PSSM for each auxiliary RTT instead of reusing the last main-camera maps
extern CVar* gfx_surveymap_icons;
extern CVar* gfx_surveymap_resolution;
extern CVar* gfx_declutter_map;
extern CVar* gfx_envmap_enabled;
extern CVar* gfx_sort_front_to_back; //!< bool; render solids front-to-back (overdraw) instead of pass-grouped (batching)
extern CVar* gfx_sky_late;          //!< bool; draw the sky after opaque geometry and depth-test it, instead of first and unconditionally
extern CVar* diag_ab_cvar;          //!< string; name of a bool CVar the overdraw probe alternates every ~30s, to A/B it inside one thermal state
extern CVar* gfx_envmap_lazy;       //!< bool; skip the reflection cubemap render entirely while no loaded material samples it
extern CVar* diag_hide_touch_hud;   //!< bool; skip drawing the touch HUD, to measure what its blended overlay costs
extern CVar* diag_render_scale_ab;  //!< bool; force render scale 0.70 vs 1.0, to split pixel-proportional cost from fixed cost
extern CVar* diag_hud_small_ab;     //!< bool; shrink the touch HUD to 0.70 linear, to split its blended fill from its draw submission
extern CVar* gfx_bloom;              //!< bool; full-screen bloom chain - costs an offscreen target, measure before enabling
extern CVar* gfx_tonemap;            //!< bool; ACES-approx tonemapping injected per-material (no full-screen pass)
extern CVar* gfx_tonemap_exposure;   //!< float; linear exposure multiplier applied before the curve
extern CVar* gfx_tonemap_grade;      //!< float 0..1; strength of the mild colour grade
extern CVar* gfx_tonemap_saturation; //!< float; 1.0 is neutral
extern CVar* gfx_envmap_rate;
extern CVar* gfx_envmap_interval;      //!< int frames between reflection-cubemap update batches; each batch still advances gfx_envmap_rate faces
extern CVar* gfx_shadow_quality;
extern CVar* gfx_shadow_cascades;         //!< int; PSSM cascade count, 0 = platform default (2 mobile / 3 desktop). The working shadow-cost lever on Android, where gfx_shadow_quality is inert (V-160).
extern CVar* gfx_skidmarks_mode;
extern CVar* gfx_skidmark_length;     //!< int vertices retained per skidmark segment
extern CVar* gfx_skidmark_segments;   //!< int segment objects retained per wheel
extern CVar* gfx_sight_range;
extern CVar* gfx_camera_height;
extern CVar* gfx_fov_external;
extern CVar* gfx_fov_external_default;
extern CVar* gfx_fov_internal;
extern CVar* gfx_fov_internal_default;
extern CVar* gfx_static_cam_fov_exp;
extern CVar* gfx_fixed_cam_tracking;
extern CVar* gfx_fps_limit;
extern CVar* gfx_speedo_imperial;
extern CVar* gfx_flexbody_cache;
extern CVar* gfx_reduce_shadows;
extern CVar* gfx_enable_rtshaders;
extern CVar* gfx_alt_actor_materials;
extern CVar* gfx_auto_lod;

// Flexbodies
extern CVar* flexbody_defrag_enabled;
extern CVar* flexbody_defrag_const_penalty;
extern CVar* flexbody_defrag_prog_up_penalty;
extern CVar* flexbody_defrag_prog_down_penalty;
extern CVar* flexbody_defrag_reorder_indices;
extern CVar* flexbody_defrag_reorder_texcoords;
extern CVar* flexbody_defrag_invert_lookup;

// GUI
extern CVar* ui_show_live_repair_controls; //!< bool
extern CVar* ui_show_vehicle_buttons;
extern CVar* ui_preset;                    //!< enum `RoR::UiPreset`
extern CVar* ui_hide_gui;                  //!< bool; The 'hide GUI' hotkey state
extern CVar* ui_default_truck_dash;        //!< string; name of the '.dashboard' file in modcache.
extern CVar* ui_legacy_truck_renderdash;   //!< string; name of the '.dashboard' file in modcache.
extern CVar* ui_default_boat_dash;         //!< string; name of the '.dashboard' file in modcache.
extern CVar* ui_always_show_fullsize;
extern CVar* ui_dashboard_cinecam;
extern CVar* ui_keep_search;
extern CVar* ui_mobile_layout;             //!< bool; phone layout adaptation (Android)
extern CVar* ui_mobile_ui_scale;           //!< float; phone layout/font multiplier
extern CVar* gfx_thermal_governor;         //!< bool; auto quality step-down on thermal pressure
extern CVar* gfx_dynamic_resolution;       //!< bool; scale the surface buffer to hold the frame budget (V-157)
extern CVar* gfx_dynamic_resolution_min;   //!< float; lowest render scale DRS may pick, 0.4..1.0
extern CVar* diag_thermal_force_level;     //!< int; 0=use platform status, 1-7 force AndroidThermalLevel

// ------------------------------------------------------------------------------------------------
// Global objects
// ------------------------------------------------------------------------------------------------

// Getters
AppContext*          GetAppContext();
ContentManager*      GetContentManager();
OverlayWrapper*      GetOverlayWrapper();
GUIManager*          GetGuiManager();
Console*             GetConsole();
InputEngine*         GetInputEngine();
CacheSystem*         GetCacheSystem();
MumbleIntegration*   GetMumble();
ThreadPool*          GetThreadPool();
CameraManager*       GetCameraManager();
GfxScene*            GetGfxScene();
SoundScriptManager*  GetSoundScriptManager();
LanguageEngine*      GetLanguageEngine();
ScriptEngine*        GetScriptEngine();
Network*             GetNetwork();
GameContext*         GetGameContext();
OutGauge*            GetOutGauge();
DiscordRpc*          GetDiscordRpc();

// Factories
void CreateOverlayWrapper();
void CreateGuiManager();
void CreateInputEngine();
void CreateMumble();
void CreateThreadPool();
void CreateCameraManager();
void CreateGfxScene();
void CreateSoundScriptManager();
void CreateScriptEngine();

// Cleanups
void DestroyOverlayWrapper();
void DestroyInputEngine();

} // namespace App

// ------------------------------------------------------------------------------------------------
// Exception handling
// ------------------------------------------------------------------------------------------------

enum HandleGenericExceptionFlags //!< Flags for `HandleGenericException()`
{
    HANDLEGENERICEXCEPTION_LOGFILE      = BITMASK(1), // Log to 'RoR.log'; Note OGRE exceptions are logged by OGRE but we still want the 'from' argument.
    HANDLEGENERICEXCEPTION_SCRIPTEVENT  = BITMASK(2), // Forward to script engine as game event `SE_GENERIC_EXCEPTION_CAUGHT`.
    HANDLEGENERICEXCEPTION_CONSOLE      = BITMASK(3), // Print to console, which auto-logs to RoR.log.

    HANDLEGENERICEXCEPTION_DEFAULT = HANDLEGENERICEXCEPTION_LOGFILE | HANDLEGENERICEXCEPTION_SCRIPTEVENT,
};

void HandleGenericException(const std::string& from, BitMask_t flags = HANDLEGENERICEXCEPTION_DEFAULT);

void HandleMsgQueueException(MsgType from);

// ------------------------------------------------------------------------------------------------
// Logging
// ------------------------------------------------------------------------------------------------

void          Log(const char* msg);               //!< The ultimate, application-wide logging function. Adds a line (any length) in 'RoR.log' file.
void          LogFormat(const char* format, ...); //!< Improved logging utility. Uses fixed 2Kb buffer.

} // namespace RoR

inline void   LOG(const char* msg)           { RoR::Log(msg); }         //!< Legacy alias - formerly a macro
inline void   LOG(std::string const & msg)   { RoR::Log(msg.c_str()); } //!< Legacy alias - formerly a macro
