
// Intrusive smart pointer used by RefCountingObject-derived classes.
// Copyright (c) 2022 Petr Ohlidal
// https://github.com/only-a-ptr/RefCountingObject-AngelScript
// See license (MIT) at the bottom of this file.

// The AngelScript registration adapter lives in
// RefCountingObjectPtrAngelscript.h so ordinary C++ users do not import the
// scripting SDK.

#pragma once

#include <cstddef>

#if !defined(RefCoutingObjectPtr_DEBUGTRACE)
#   define RefCoutingObjectPtr_DEBUGTRACE(_Expr)
#endif

#if !defined(RefCountingObjectPtr_ASSERT)
#   include <cassert>
#   define RefCountingObjectPtr_ASSERT(_Expr_) assert(_Expr_)
#endif

template<class T>
class RefCountingObjectPtr
{
public:
    // Constructors
    RefCountingObjectPtr(T* ref);
    RefCountingObjectPtr();
    RefCountingObjectPtr(const RefCountingObjectPtr<T> &other);
    ~RefCountingObjectPtr();

    // Assignments
    RefCountingObjectPtr &operator=(const RefCountingObjectPtr<T> &other);
    // Intentionally omitting raw-pointer assignment, for simplicity - see raw pointer constructor.

    // Compare smart ptr
    bool operator==(const RefCountingObjectPtr<T> &o) const { return m_ref == o.m_ref; }
    bool operator!=(const RefCountingObjectPtr<T> &o) const { return m_ref != o.m_ref; }

    // Compare pointer
    bool operator==(const T* o) const { return m_ref == o; }
    bool operator!=(const T* o) const { return m_ref != o; }

    // Compare nullptr
    bool operator==(const std::nullptr_t) const { return m_ref == nullptr; }
    bool operator!=(const std::nullptr_t) const { return m_ref != nullptr; }

    // Get the reference
    T *GetRef() { return m_ref; } // To be invoked from C++ only!!
    T *GetRef() const { return m_ref; } // To be invoked from C++ only!!
    T* operator->() { return m_ref; }
    T* operator->() const { return m_ref; }

    // Identity conversion (classic `if (foo) {}` pointer check... and also `std::map<>` identity comparsion)
    operator long long() const { return reinterpret_cast<long long>(m_ref); }

protected:

    void Set(T* ref);
    void ReleaseHandle();
    void AddRefHandle();

    T *m_ref;
};

template<class T>
inline RefCountingObjectPtr<T>::RefCountingObjectPtr(T* ref)
    : m_ref(nullptr)
{
    RefCoutingObjectPtr_DEBUGTRACE((T*)nullptr);
    this->Set(ref);
}

template<class T>
inline RefCountingObjectPtr<T>::RefCountingObjectPtr()
    : m_ref(nullptr)
{
    RefCoutingObjectPtr_DEBUGTRACE((T*)nullptr);
}

template<class T>
inline RefCountingObjectPtr<T>::RefCountingObjectPtr(const RefCountingObjectPtr<T> &other)
{
    RefCoutingObjectPtr_DEBUGTRACE(other.m_ref);
    m_ref = other.m_ref;
    AddRefHandle();
}

template<class T>
inline RefCountingObjectPtr<T>::~RefCountingObjectPtr()
{
    RefCoutingObjectPtr_DEBUGTRACE((T*)nullptr);
    ReleaseHandle();
}

template<class T>
inline void RefCountingObjectPtr<T>::ReleaseHandle()
{
    RefCoutingObjectPtr_DEBUGTRACE((T*)nullptr);

    if( m_ref )
    {
        m_ref->Release();
        m_ref = nullptr;
    }
}

template<class T>
inline void RefCountingObjectPtr<T>::AddRefHandle()
{
    RefCoutingObjectPtr_DEBUGTRACE((T*)nullptr);

    if( m_ref )
    {
        m_ref->AddRef();
    }
}

template<class T>
inline RefCountingObjectPtr<T> &RefCountingObjectPtr<T>::operator =(const RefCountingObjectPtr<T> &other)
{
    RefCoutingObjectPtr_DEBUGTRACE(other.m_ref);
    Set(other.m_ref);
    return *this;
}

template<class T>
inline void RefCountingObjectPtr<T>::Set(T* ref)
{
    if( m_ref == ref )
        return;

    ReleaseHandle();
    m_ref  = ref;
    AddRefHandle();
}

/*
MIT License

Copyright (c) 2022 Petr Ohlídal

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
