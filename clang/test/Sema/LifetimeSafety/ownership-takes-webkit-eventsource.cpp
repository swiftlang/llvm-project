// REQUIRES: asserts
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -Wlifetime-safety -Wno-dangling \
// RUN:     -Winterop -Wexperimental-lifetime-safety-field-origin-escape \
// RUN:     %t/test.cpp -verify

// Mirrors WebKit's `WTF::Ref<EventSource>::~Ref()`. EventSource multiply-inherits
// RefCounted<EventSource>, EventTarget (which declares virtual ref/deref) and
// others, resolving the ambiguity with `final` ref()/deref() forwarders to
// RefCounted::. The final `delete this` IS header-visible in
// RefCounted<EventSource>::deref(), so no annotation is needed; inference carries
// it through EventSource::deref -> derefIfNotNull -> ~Ref.
//
// NOTE: `RawPtrTraits::exchange` is modeled as in the real tree (by-reference,
// forwarding to `std::exchange`, with no explicit lifetime annotation (TU inference supplies it));
// the ActiveDOMObject/ThreadableLoaderClient bases are reduced to empty stubs.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
#define WTF_MAKE_NONCOPYABLE(Name) \
    Name(const Name&) = delete; \
    Name& operator=(const Name&) = delete;
#define SWIFT_SELF_CONTAINED __attribute__((swift_attr("Escapable")))

//--- utility
#pragma once
namespace std {
template<typename T> struct remove_reference { using type = T; };
//expected-warning@+1 {{type 'remove_reference<WebCore::EventSource *&>' was trivially inferred as 'self-contained'}}
template<typename T> struct remove_reference<T&> { using type = T; };
template<typename T> struct remove_reference<T&&> { using type = T; };
template<typename T>
constexpr typename remove_reference<T>::type&& move(T&& t) noexcept {
    return static_cast<typename remove_reference<T>::type&&>(t);
}
// Real libc++ std::exchange. TU-wide inference marks `obj` lifetimebound from
// this body (the old value read out of `obj` escapes via the return), which then
// propagates to RawPtrTraits::exchange -- so no explicit annotation is needed on
// either; the borrow is followed by inference alone.
template<typename T, typename U = T>
constexpr T exchange(T& obj, U&& newValue) {
    T old = std::move(obj);
    obj = static_cast<U&&>(newValue);
    return old;
}
} // namespace std

//--- wtf/StdLibExtras.h
#pragma once
#include <utility>

//--- wtf/RawPtrTraits.h
#pragma once
#include <wtf/Compiler.h>
#include <wtf/StdLibExtras.h>

namespace WTF {

template<typename T>
struct RawPtrTraits {
// expected-warning@-1 {{type 'RawPtrTraits<WebCore::EventSource>' was trivially inferred as 'self-contained'}}
    using StorageType = T*;
    // Real WebKit form: by-reference, forwarding to std::exchange, with NO
    // explicit annotation. TU-wide inference marks this reference-to-pointer
    // parameter lifetimebound (from std::exchange's inferred lifetimebound), so
    // the borrow in the old pointer value is followed through the call.
    template<typename U>
    static ALWAYS_INLINE T* exchange(StorageType& ptr, U&& newValue) { return std::exchange(ptr, newValue); }
    static ALWAYS_INLINE T* unwrap(const StorageType& ptr) { return ptr; }
};

} // namespace WTF

using WTF::RawPtrTraits;

//--- wtf/RefCounted.h
#pragma once
#include <wtf/Compiler.h>

namespace WTF {

// expected-warning@+1 {{type 'RefCountedBase' was inferred as 'self-contained'}}
class RefCountedBase {
public:
    void ref() const { ++m_refCount; }

protected:
    RefCountedBase() = default;
    ~RefCountedBase() = default;

    bool derefBase() const
    {
        auto tempRefCount = m_refCount - 1;
        if (!tempRefCount)
            return true;
        m_refCount = tempRefCount;
        return false;
    }

private:
    mutable unsigned m_refCount { 1 };
};

// expected-warning@+1 {{type 'RefCounted<WebCore::EventSource>' was inferred as 'self-contained'}}
template<typename T> class RefCounted : public RefCountedBase {
    WTF_MAKE_NONCOPYABLE(RefCounted);
public:
    void deref() const
    {
        if (derefBase())
            delete const_cast<T*>(static_cast<const T*>(this));
    }

protected:
    RefCounted() = default;
    ~RefCounted() = default;
};

} // namespace WTF

using WTF::RefCounted;

//--- wtf/Ref.h
#pragma once
#include <wtf/Compiler.h>
#include <wtf/RawPtrTraits.h>

namespace WTF {

// expected-warning@+1 {{type 'DefaultRefDerefTraits<WebCore::EventSource>' was trivially inferred as 'self-contained'}}
template<typename T> struct DefaultRefDerefTraits {
    static ALWAYS_INLINE T& ref(T& ref)
    {
        ref.ref();
        return ref;
    }
    static ALWAYS_INLINE void derefIfNotNull(T* ptr)
    {
        if (ptr)
            ptr->deref();
    }
};

template<typename T, typename _PtrTraits = RawPtrTraits<T>, typename RefDerefTraits = DefaultRefDerefTraits<T>>
class Ref {
// expected-warning@-1 {{type 'Ref<WebCore::EventSource>' was inferred as 'self-contained'}}
public:
    using PtrTraits = _PtrTraits;

    ~Ref()
    {
        if (auto* ptr = PtrTraits::exchange(m_ptr, nullptr))
            RefDerefTraits::derefIfNotNull(ptr);
    }

    Ref(T& object) : m_ptr(&RefDerefTraits::ref(object)) { }
    Ref(const Ref& other) : m_ptr(&RefDerefTraits::ref(other.get())) { }

    T* operator->() const LIFETIME_BOUND { return PtrTraits::unwrap(m_ptr); }
    T& get() const LIFETIME_BOUND { return *PtrTraits::unwrap(m_ptr); }

private:
    typename PtrTraits::StorageType m_ptr;
    // expected-note@-1 {{holds managed raw-pointer field 'm_ptr'}}
} SWIFT_SELF_CONTAINED;

} // namespace WTF

using WTF::Ref;

//--- WebCore/dom/EventTarget.h
#pragma once

namespace WebCore {

// EventTarget declares virtual ref()/deref(); derived refcounted types override
// them `final` and forward to their actual refcounting base.
class EventTarget {
// expected-warning@-1 {{type 'EventTarget' was trivially inferred as 'self-contained'}}
public:
    virtual void ref() const = 0;
    virtual void deref() const = 0;

protected:
    virtual ~EventTarget() = default;
};

} // namespace WebCore

//--- WebCore/page/EventSource.h
#pragma once
#include <WebCore/dom/EventTarget.h>
#include <wtf/RefCounted.h>

namespace WebCore {

// expected-warning@+1 {{type 'ActiveDOMObject' was trivially inferred as 'self-contained'}}
class ActiveDOMObject { };
// expected-warning@+1 {{type 'ThreadableLoaderClient' was trivially inferred as 'self-contained'}}
class ThreadableLoaderClient { };

// expected-warning@+1 {{type 'EventSource' was inferred as 'self-contained'}}
class EventSource final : public RefCounted<EventSource>, public EventTarget, private ThreadableLoaderClient, public ActiveDOMObject {
public:
    virtual ~EventSource();

    void ref() const final { RefCounted::ref(); }
    void deref() const final { RefCounted::deref(); }
};

} // namespace WebCore

//--- test.cpp
#include <WebCore/page/EventSource.h>
#include <wtf/Ref.h>

using namespace WebCore;

// Force instantiation of Ref<EventSource>::~Ref().
void force_instantiate(Ref<EventSource> source)
{
    source.~Ref<EventSource>();
}
