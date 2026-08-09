/*
    This source file is part of Rigs of Rods

    Rigs of Rods is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License version 3, as
    published by the Free Software Foundation.
*/

#include "RefCountingObject.h"

#include "AppContext.h"
#include "Application.h"

bool RoR::RefCountingObjectIsMainThread()
{
    return RoR::App::GetAppContext()->GetMainThreadID() == std::this_thread::get_id();
}
