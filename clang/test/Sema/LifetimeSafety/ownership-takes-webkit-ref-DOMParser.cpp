// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -Wexperimental-lifetime-safety-field-origin-escape \
// RUN:     %t/test.cpp -verify -Winterop

// This mirrors the WebKit WTF reference-counting machinery (inlined here as
// separate headers, in the same dependency order as the real tree) to show the
// lifetime-safety analysis can follow `WTF::Ref<DOMParser>::~Ref()` end to end:
// the `m_ptr` field flows through `RawPtrTraits::exchange` into the local `ptr`,
// and `ptr` is deleted by `ptr->deref()` (via `derefIfNotNull`).
//
// NOTE: `RawPtrTraits::exchange` is modeled exactly as in the real tree
// (by-reference `StorageType&`, forwarding to `std::exchange`), with NO explicit
// lifetime annotation anywhere -- exactly as WebCore ships it. TU-wide inference
// marks `std::exchange`'s (and hence `RawPtrTraits::exchange`'s) reference
// parameter lifetimebound, so the borrow is followed through the call with no
// source changes.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
#define WTF_MAKE_NONCOPYABLE(Name) \
    Name(const Name&) = delete; \
    Name& operator=(const Name&) = delete;
#define _SWIFT_STRINGIFY(x) #x
#define SWIFT_SELF_CONTAINED __attribute__((swift_attr("Escapable")))
#define SWIFT_RETURNED_AS_UNRETAINED_BY_DEFAULT \
    __attribute__((swift_attr("returned_as_unretained_by_default")))
#define SWIFT_SHARED_REFERENCE(_retain, _release) \
    __attribute__((swift_attr("import_reference"))) \
    __attribute__((swift_attr(_SWIFT_STRINGIFY(retain:_retain)))) \
    __attribute__((swift_attr(_SWIFT_STRINGIFY(release:_release))))
#define BASE_CLASS_SWIFT_SHARED_REFERENCE(_retain, _release) \
    SWIFT_SHARED_REFERENCE(_retain, _release)

//--- utility
#pragma once
namespace std {
template<typename T> struct remove_reference { using type = T; };
//expected-warning@+1 {{type 'remove_reference<WebCore::DOMParser *&>' was trivially inferred as 'self-contained'}}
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
// expected-warning@-1 {{type 'RawPtrTraits<WebCore::DOMParser>' was trivially inferred as 'self-contained'}}
// expected-warning@-2 {{type 'RawPtrTraits<const WebCore::Settings>' was trivially inferred as 'self-contained'}}
    template<typename U> using RebindTraits = RawPtrTraits<U>;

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

class RefCountedBase {
// expected-warning@-1 {{type 'RefCountedBase' was inferred as 'self-contained'}}
public:
    void ref() const { ++m_refCount; }
    bool hasOneRef() const { return m_refCount == 1; }
    unsigned refCount() const { return m_refCount; }

protected:
    RefCountedBase() = default;
    ~RefCountedBase() = default;

    // Returns true if the pointer should be deleted.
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

template<typename T> class RefCounted : public RefCountedBase {
// expected-warning@-1 {{type 'RefCounted<WebCore::DOMParser>' was inferred as 'self-contained'}}
    WTF_MAKE_NONCOPYABLE(RefCounted);
public:
    void deref() const
    {
        if (derefBase())
            delete const_cast<T*>(static_cast<const T*>(this));
    }

    void swiftRef() const { ref(); }

protected:
    RefCounted() = default;
    ~RefCounted() = default;
} SWIFT_RETURNED_AS_UNRETAINED_BY_DEFAULT BASE_CLASS_SWIFT_SHARED_REFERENCE(.swiftRef, .deref);

} // namespace WTF

using WTF::RefCounted;

//--- wtf/Ref.h
#pragma once
#include <wtf/Compiler.h>
#include <wtf/RawPtrTraits.h>

namespace WTF {

// expected-warning@+1 {{type 'DefaultRefDerefTraits<WebCore::DOMParser>' was trivially inferred as 'self-contained'}}
template<typename T> struct DefaultRefDerefTraits {
    static constexpr bool isDefaultImplementation = true;

    static ALWAYS_INLINE T* refIfNotNull(T* ptr)
    {
        if (ptr)
            ptr->ref();
        return ptr;
    }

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
// expected-warning@-1 {{type 'Ref<WebCore::DOMParser>' was inferred as 'self-contained'}}
// expected-warning@-2 {{type 'Ref<const WebCore::Settings>' failed to infer}}
public:
    using PtrTraits = _PtrTraits;
    static constexpr bool isRef = true;

    // 'Ref<const Settings>' is never destroyed, so its inline destructor is not
    // instantiated for that specialization and its effect on 'm_ptr' is unknown.
    // expected-note@+1 {{destructor was not instantiated for this specialization}}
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

//--- WebCore/xml/DOMParser.h
#pragma once
#include <wtf/Ref.h>
#include <wtf/RefCounted.h>

namespace WebCore {

class Document;
class Settings;

// Non-essential members of the real DOMParser (the WeakPtr context-document
// field and parseFromString) are omitted; they are irrelevant to the
// Ref<DOMParser> destructor. ~DOMParser(), create(), and the constructor are
// declared but not defined, exactly as in the real header (bodies live in the
// .cpp), so the analysis does not see their bodies.
class DOMParser : public RefCounted<DOMParser> {
// expected-warning@-1 {{type 'DOMParser' was inferred as 'self-contained'}}
public:
    static Ref<DOMParser> create(Document&);
    ~DOMParser();

private:
    explicit DOMParser(Document&);

    const Ref<const Settings> m_settings;
};

}

//--- test.cpp
#include <WebCore/xml/DOMParser.h>

using namespace WebCore;

// Force instantiation of Ref<DOMParser>::~Ref() so the analysis runs on it.
void force_instantiate(Ref<DOMParser> dom)
{
    dom.~Ref<DOMParser>();
}
