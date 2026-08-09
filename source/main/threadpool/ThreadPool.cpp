/*
This source file is part of Rigs of Rods
Copyright 2016 Fabian Killus

For more information, see http://www.rigsofrods.org/

Rigs of Rods is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License version 3, as
published by the Free Software Foundation.

Rigs of Rods is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Rigs of Rods.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "Application.h"
#include "ThreadPool.h"

using namespace RoR;

ThreadPool* ThreadPool::DetectNumWorkersAndCreate()
{
    // Create general-purpose thread pool
    int logical_cores = std::thread::hardware_concurrency();

    int num_threads = App::app_num_workers->getInt();
    if (num_threads < 1 || num_threads > logical_cores)
    {
        num_threads = Ogre::Math::Clamp(logical_cores - 1, 1, 8);
        App::app_num_workers->setVal(num_threads);
    }

    RoR::LogFormat("[RoR|ThreadPool] Found %d logical CPU cores, creating %d worker threads",
              logical_cores, num_threads);

    return new ThreadPool(num_threads);
}
