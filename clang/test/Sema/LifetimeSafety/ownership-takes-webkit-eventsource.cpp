// REQUIRES: asserts
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -mllvm -debug-only=LifetimeFacts -Wlifetime-safety -Wno-dangling \
// RUN:     %t/test.cpp 2>&1 | FileCheck %t/test.cpp

// Mirrors WebKit's `WTF::Ref<EventSource>::~Ref()`. EventSource multiply-inherits
// RefCounted<EventSource>, EventTarget (which declares virtual ref/deref) and
// others, resolving the ambiguity with `final` ref()/deref() forwarders to
// RefCounted::. The final `delete this` IS header-visible in
// RefCounted<EventSource>::deref(), so no annotation is needed; inference carries
// it through EventSource::deref -> derefIfNotNull -> ~Ref.
//
// NOTE: `RawPtrTraits::exchange` is the self-contained form (not std::exchange);
// the ActiveDOMObject/ThreadableLoaderClient bases are reduced to empty stubs.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
#define WTF_MAKE_NONCOPYABLE(Name) \
    Name(const Name&) = delete; \
    Name& operator=(const Name&) = delete;
#define SWIFT_SELF_CONTAINED __attribute__((swift_attr("Escapable")))

//--- wtf/RawPtrTraits.h
#pragma once
#include <wtf/Compiler.h>

namespace WTF {

template<typename T>
struct RawPtrTraits {
    using StorageType = T*;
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
} SWIFT_SELF_CONTAINED;

} // namespace WTF

using WTF::Ref;

//--- WebCore/dom/EventTarget.h
#pragma once

namespace WebCore {

// EventTarget declares virtual ref()/deref(); derived refcounted types override
// them `final` and forward to their actual refcounting base.
class EventTarget {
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

class ActiveDOMObject { };
class ThreadableLoaderClient { };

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

// CHECK-LABEL: Function: WTF::Ref<WebCore::EventSource>::~Ref

// Placeholder loan for the m_ptr field.
// CHECK: Issue ({{.*}}Path: $this.m_ptr{{.*}})

// The field's loan flows through exchange() into the local `ptr`.
// CHECK: Dest: {{[0-9]+}} (Decl: ptr,{{.*}}) has loans to { $this.m_ptr }

// ptr->deref() (EventSource::deref -> RefCounted::deref -> `delete this`,
// inferred to consume *this) invalidates `ptr`.
// CHECK: InvalidateOrigin
