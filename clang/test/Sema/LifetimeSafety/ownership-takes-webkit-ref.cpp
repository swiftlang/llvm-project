// REQUIRES: asserts
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -mllvm -debug-only=LifetimeFacts -Wlifetime-safety -Wno-dangling \
// RUN:     %t/test.cpp 2>&1 | FileCheck %t/test.cpp

// This mirrors the WebKit WTF reference-counting machinery (inlined here as
// separate headers, in the same dependency order as the real tree) to show the
// lifetime-safety analysis can follow `WTF::Ref<DOMParser>::~Ref()` end to end:
// the `m_ptr` field flows through `RawPtrTraits::exchange` into the local `ptr`,
// and `ptr` is deleted by `ptr->deref()` (via `derefIfNotNull`).
//
// NOTE: `RawPtrTraits::exchange` is the self-contained form (it does not forward
// to `std::exchange`); the real `std::exchange` loses the borrow across its
// `T*&` parameter, which this analysis cannot yet follow.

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

//--- wtf/RawPtrTraits.h
#pragma once
#include <wtf/Compiler.h>

namespace WTF {

template<typename T>
struct RawPtrTraits {
    template<typename U> using RebindTraits = RawPtrTraits<U>;

    using StorageType = T*;

    // Self-contained (does not forward to std::exchange) so the borrow in the
    // pointer value is followed through the call.
    static ALWAYS_INLINE StorageType exchange(StorageType ptr, StorageType newValue)
    {
        StorageType oldValue = ptr;
        ptr = newValue;
        return oldValue;
    }

    static ALWAYS_INLINE T* unwrap(const StorageType& ptr) { return ptr; }
};

} // namespace WTF

using WTF::RawPtrTraits;

//--- wtf/RefCounted.h
#pragma once
#include <wtf/Compiler.h>

namespace WTF {

class RefCountedBase {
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
public:
    using PtrTraits = _PtrTraits;
    static constexpr bool isRef = true;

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

// CHECK-LABEL: Function: WTF::Ref<WebCore::DOMParser>::~Ref

// A placeholder loan is issued for the m_ptr field: `$this.m_ptr`.
// CHECK: Issue ({{.*}}Path: $this.m_ptr{{.*}})

// The field's loan flows through RawPtrTraits::exchange() into the local `ptr`.
// CHECK: Dest: {{[0-9]+}} (Decl: ptr,{{.*}}) has loans to { $this.m_ptr }

// `ptr->deref()` (via derefIfNotNull, inferred to delete its argument) then
// invalidates `ptr` -- i.e. the object `m_ptr` referred to is deleted here.
// CHECK: InvalidateOrigin
