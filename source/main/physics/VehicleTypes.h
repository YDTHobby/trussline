/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#pragma once

namespace RoR {

enum class FlareType: char
{
    // DO NOT MODIFY LETTERS - serialized in truck definitions.
    NONE          = 0,
    HEADLIGHT     = 'f',
    HIGH_BEAM     = 'h',
    FOG_LIGHT     = 'g',
    TAIL_LIGHT    = 't',
    BRAKE_LIGHT   = 'b',
    REVERSE_LIGHT = 'R',
    SIDELIGHT     = 's',
    BLINKER_LEFT  = 'l',
    BLINKER_RIGHT = 'r',
    USER          = 'u',
    DASHBOARD     = 'd'
};

enum class SimGearboxMode //!< Moved unchanged from Application.h (V-68); `ToLocalizedString` stays application-side
{
    AUTO,          //!< Automatic shift
    SEMI_AUTO,     //!< Manual shift with auto clutch
    MANUAL,        //!< Fully manual: sequential shift
    MANUAL_STICK,  //!< Fully manual: stick shift
    MANUAL_RANGES, //!< Fully manual: stick shift with ranges
};

enum class ExtCameraMode: int
{
    // DO NOT MODIFY NUMBERS - serialized in truck definitions.
    INVALID = -1,
    CLASSIC = 0,
    CINECAM = 1,
    NODE    = 2,
};

enum class WheelBraking: int
{
    // DO NOT MODIFY NUMBERS - serialized in truck definitions.
    NONE                 = 0,
    FOOT_HAND            = 1,
    FOOT_HAND_SKID_LEFT  = 2,
    FOOT_HAND_SKID_RIGHT = 3,
    FOOT_ONLY            = 4,
};

enum class WheelPropulsion: int
{
    // DO NOT MODIFY NUMBERS - serialized in truck definitions.
    NONE     = 0,
    FORWARD  = 1,
    BACKWARD = 2,
};

enum class WheelSide: char
{
    // DO NOT MODIFY LETTERS - serialized in truck definitions.
    INVALID = 'n',
    RIGHT   = 'r',
    LEFT    = 'l'
};

} // namespace RoR
