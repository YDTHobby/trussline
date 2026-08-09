// AngelScript adapter for RefCountingObjectPtr
// Copyright (c) 2022 Petr Ohlidal
// https://github.com/only-a-ptr/RefCountingObject-AngelScript
// See license (MIT) at the bottom of this file.

// Adopted from "scripthandle" AngelScript addon, distributed with AngelScript SDK.

#pragma once

#include "RefCountingObjectAngelscript.h"
#include "RefCountingObjectPtr.h"

#include <angelscript.h>
#include <cstdio>
#include <new>

template<class Ptr>
class RefCountingObjectPtrAngelscriptAdapter;

template<class T>
class RefCountingObjectPtrAngelscriptAdapter<RefCountingObjectPtr<T>>
{
public:
    typedef RefCountingObjectPtr<T> Ptr;
    typedef AS_NAMESPACE_QUALIFIER asIScriptEngine ScriptEngine;

    static void Register(ScriptEngine* engine, const char* handle_name, const char* obj_name)
    {
        int r;
        const size_t DECLBUF_MAX = 300;
        char decl_buf[DECLBUF_MAX];

#if defined(AS_USE_NAMESPACE)
        using namespace AngelScript;
#endif

        r = engine->RegisterObjectType(handle_name, sizeof(Ptr), asOBJ_VALUE | asOBJ_ASHANDLE | asOBJ_GC | asGetTypeTraits<Ptr>()); RefCountingObjectPtr_ASSERT(r >= 0);

        r = engine->RegisterObjectBehaviour(handle_name, asBEHAVE_CONSTRUCT, "void f()", asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::ConstructDefault), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
        std::snprintf(decl_buf, DECLBUF_MAX, "void f(%s @&in)", obj_name);
        r = engine->RegisterObjectBehaviour(handle_name, asBEHAVE_CONSTRUCT, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::ConstructRef), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
        std::snprintf(decl_buf, DECLBUF_MAX, "void f(const %s &in)", handle_name);
        r = engine->RegisterObjectBehaviour(handle_name, asBEHAVE_CONSTRUCT, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::ConstructCopy), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
        r = engine->RegisterObjectBehaviour(handle_name, asBEHAVE_DESTRUCT, "void f()", asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::Destruct), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);

        r = engine->RegisterObjectBehaviour(handle_name, asBEHAVE_ENUMREFS, "void f(int&in)", asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::EnumReferences), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
        r = engine->RegisterObjectBehaviour(handle_name, asBEHAVE_RELEASEREFS, "void f(int&in)", asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::ReleaseReferences), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);

        std::snprintf(decl_buf, DECLBUF_MAX, "%s @ opImplCast()", obj_name);
        r = engine->RegisterObjectMethod(handle_name, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::OpImplCast), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);

        std::snprintf(decl_buf, DECLBUF_MAX, "%s @ getHandle()", obj_name);
        r = engine->RegisterObjectMethod(handle_name, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::OpImplCast), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);

        std::snprintf(decl_buf, DECLBUF_MAX, "%s &opHndlAssign(const %s &in)", handle_name, handle_name);
        r = engine->RegisterObjectMethod(handle_name, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::OpPtrAssign), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
        std::snprintf(decl_buf, DECLBUF_MAX, "%s &opHndlAssign(const %s @&in)", handle_name, obj_name);
        r = engine->RegisterObjectMethod(handle_name, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::OpAssign), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);

        std::snprintf(decl_buf, DECLBUF_MAX, "bool opEquals(const %s &in) const", handle_name);
        r = engine->RegisterObjectMethod(handle_name, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::OpPtrEquals), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
        std::snprintf(decl_buf, DECLBUF_MAX, "bool opEquals(const %s @&in) const", obj_name);
        r = engine->RegisterObjectMethod(handle_name, decl_buf, asFUNCTION(RefCountingObjectPtrAngelscriptAdapter::OpEquals), asCALL_CDECL_OBJFIRST); RefCountingObjectPtr_ASSERT(r >= 0);
    }

private:
    static T* DereferenceHandle(void** objhandle)
    {
        return static_cast<T*>(*objhandle);
    }

    static void ConstructDefault(Ptr* self) { new(self) Ptr(); }
    static void ConstructCopy(Ptr* self, const Ptr& other) { new(self) Ptr(other); }

    static void ConstructRef(Ptr* self, void** objhandle)
    {
        T* ref = DereferenceHandle(objhandle);
        new(self) Ptr(ref);

        // The C++ constructor owns one reference; AngelScript's incoming
        // handle requires the same extra reference as the original adapter.
        if (ref)
            ref->AddRef();
    }

    static void Destruct(Ptr* self) { self->~Ptr(); }

    static T* OpImplCast(Ptr* self)
    {
        T* ref = self->GetRef();
        if (ref)
            ref->AddRef();
        return ref;
    }

    static Ptr& OpPtrAssign(Ptr* self, const Ptr& other)
    {
        return (*self = other);
    }

    static Ptr& OpAssign(Ptr* self, void** objhandle)
    {
        // Assignment through a temporary has the same net AddRef/Release
        // sequence as the original protected Set(ref) call.
        Ptr replacement(DereferenceHandle(objhandle));
        *self = replacement;
        return *self;
    }

    static bool OpPtrEquals(Ptr* self, const Ptr& other)
    {
        return *self == other;
    }

    static bool OpEquals(Ptr* self, void** objhandle)
    {
        return self->GetRef() == DereferenceHandle(objhandle);
    }

    static void EnumReferences(Ptr* self, ScriptEngine* engine)
    {
        if (self->GetRef())
            engine->GCEnumCallback(self->GetRef());
    }

    static void ReleaseReferences(Ptr* self, ScriptEngine*)
    {
        *self = Ptr();
    }
};

template<class Ptr>
void RegisterRefCountingObjectPtr(AS_NAMESPACE_QUALIFIER asIScriptEngine* engine, const char* handle_name, const char* obj_name)
{
    RefCountingObjectPtrAngelscriptAdapter<Ptr>::Register(engine, handle_name, obj_name);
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
