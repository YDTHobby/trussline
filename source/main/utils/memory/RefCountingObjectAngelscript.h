// AngelScript registration adapter for RefCountingObject.
// Kept separate so ordinary C++ users do not import the scripting SDK.
// Copyright (c) 2022 Petr Ohlidal
// Distributed under the MIT License; see RefCountingObject.h for the full
// copyright and permission notice retained with this implementation.

#pragma once

#include "RefCountingObject.h"

#include <angelscript.h>

template<class T>
void RegisterRefCountingObject(AS_NAMESPACE_QUALIFIER asIScriptEngine* engine, const char* name)
{
#if defined(AS_USE_NAMESPACE)
    using namespace AngelScript;
#endif

    int result = engine->RegisterObjectType(name, 0, asOBJ_REF);
    RefCountingObject_ASSERT(result >= 0);
    result = engine->RegisterObjectBehaviour(name, asBEHAVE_ADDREF, "void f()", asMETHOD(T, AddRef), asCALL_THISCALL);
    RefCountingObject_ASSERT(result >= 0);
    result = engine->RegisterObjectBehaviour(name, asBEHAVE_RELEASE, "void f()", asMETHOD(T, Release), asCALL_THISCALL);
    RefCountingObject_ASSERT(result >= 0);
}

/*
MIT License

Copyright (c) 2022 Petr Ohlidal

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/
