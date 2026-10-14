// REQUIRES: asserts
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -mllvm -debug-only=LifetimeFacts -Wlifetime-safety -Wno-dangling \
// RUN:     %t/test.cpp 2>&1 | FileCheck %t/test.cpp

// Mirrors WebKit's `WTF::Ref<WebKit::RemoteSharedResourceCache>::~Ref()`.
// RemoteSharedResourceCache multiply-inherits ThreadSafeRefCounted<...> and the
// abstract IPC::MessageReceiver, resolving ref()/deref() with `final` forwarders
// to ThreadSafeRefCounted::. The final `delete static_cast<const T*>(this)` IS
// header-visible in ThreadSafeRefCounted<RemoteSharedResourceCache>::deref() (the
// DestructionThread::Any branch), so NO ownership_takes annotation is needed;
// pure inference carries it through RemoteSharedResourceCache::deref ->
// derefIfNotNull -> ~Ref. The BaseToDerived `static_cast<const T*>(this)` is where
// the `delete` consumes the receiver.
//
// NOTE: `RawPtrTraits::exchange` is modeled as in the real tree (by-reference,
// forwarding to `std::exchange`, with no explicit lifetime annotation (TU inference supplies it));
// the DestructionThread::Any branch of deref() is modeled as the plain visible
// `delete` (no `if constexpr`); IPC::MessageReceiver is reduced to an abstract
// base with pure-virtual members and a protected virtual destructor; the
// out-of-line members and data members of RemoteSharedResourceCache are omitted
// as they are irrelevant to the Ref<> destruction path.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
#define WTF_MAKE_NONCOPYABLE(Name) \
    Name(const Name&) = delete; \
    Name& operator=(const Name&) = delete;
#define _SWIFT_STRINGIFY(x) #x
#define SWIFT_SELF_CONTAINED __attribute__((swift_attr("Escapable")))
#define SWIFT_SHARED_REFERENCE(_retain, _release) \
    __attribute__((swift_attr("import_reference"))) \
    __attribute__((swift_attr(_SWIFT_STRINGIFY(retain:_retain)))) \
    __attribute__((swift_attr(_SWIFT_STRINGIFY(release:_release))))
#define BASE_CLASS_SWIFT_SHARED_REFERENCE(_retain, _release) \
    SWIFT_SHARED_REFERENCE(_retain, _release)
#define SWIFT_RETURNED_AS_UNRETAINED_BY_DEFAULT \
    __attribute__((swift_attr("returned_as_unretained_by_default")))

//--- utility
#pragma once
namespace std {
template<typename T> struct remove_reference { using type = T; };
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

//--- wtf/MainThread.h
#pragma once

namespace WTF {

enum class DestructionThread : unsigned char { Any, Main, MainRunLoop };

} // namespace WTF

using WTF::DestructionThread;

//--- wtf/ThreadSafeRefCounted.h
#pragma once
#include <wtf/Compiler.h>
#include <wtf/MainThread.h>

namespace WTF {

class ThreadSafeRefCountedBase {
    WTF_MAKE_NONCOPYABLE(ThreadSafeRefCountedBase);
public:
    void ref() const { ++m_refCount; }
    bool hasOneRef() const { return m_refCount == 1; }
    unsigned refCount() const { return m_refCount; }

protected:
    ThreadSafeRefCountedBase() = default;
    ~ThreadSafeRefCountedBase() = default;

    // Returns true if the pointer should be freed.
    bool derefBase() const
    {
        if (m_refCount == 1)
            return true;
        --m_refCount;
        return false;
    }

private:
    mutable unsigned m_refCount { 1 };
};

template<class T, DestructionThread destructionThread = DestructionThread::Any>
class ThreadSafeRefCounted : public ThreadSafeRefCountedBase {
public:
    // Only the DestructionThread::Any branch is modeled: the `delete` of the
    // BaseToDerived `static_cast<const T*>(this)` is header-visible.
    void deref() const
    {
        if (!derefBase())
            return;

        delete static_cast<const T*>(this);
    }

    void swiftRef() const { ref(); }

protected:
    ThreadSafeRefCounted() = default;
    ~ThreadSafeRefCounted() = default;
} SWIFT_RETURNED_AS_UNRETAINED_BY_DEFAULT BASE_CLASS_SWIFT_SHARED_REFERENCE(.swiftRef, .deref);

} // namespace WTF

using WTF::ThreadSafeRefCounted;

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

//--- wtf/AbstractRefCountedAndCanMakeWeakPtr.h
#pragma once

namespace WTF {

// Provides the abstract virtual ref()/deref() that derived refcounted types
// override `final` and forward to their actual refcounting base.
template<typename T>
class AbstractRefCountedAndCanMakeWeakPtr {
public:
    virtual void ref() const = 0;
    virtual void deref() const = 0;

protected:
    virtual ~AbstractRefCountedAndCanMakeWeakPtr() = default;
};

} // namespace WTF

using WTF::AbstractRefCountedAndCanMakeWeakPtr;

//--- WebKit/Platform/IPC/MessageReceiver.h
#pragma once
#include <wtf/AbstractRefCountedAndCanMakeWeakPtr.h>

namespace IPC {

class Connection;
class Decoder;

// Abstract base: pure-virtual message handler + protected virtual destructor;
// the abstract virtual ref()/deref() come from the AbstractRefCounted base.
class MessageReceiver : public AbstractRefCountedAndCanMakeWeakPtr<MessageReceiver> {
public:
    virtual void didReceiveMessage(Connection&, Decoder&) = 0;

protected:
    virtual ~MessageReceiver() = default;
};

} // namespace IPC

//--- WebKit/GPUProcess/RemoteSharedResourceCache.h
#pragma once
#include <WebKit/Platform/IPC/MessageReceiver.h>
#include <wtf/Ref.h>
#include <wtf/ThreadSafeRefCounted.h>

namespace WebKit {

class GPUConnectionToWebProcess;

// Class holding GPU process resources per Web Content process. Thread-safe.
// Data members and out-of-line members are omitted; only the ref/deref/dtor
// chain is needed for the Ref<> destruction path.
class RemoteSharedResourceCache final : public ThreadSafeRefCounted<RemoteSharedResourceCache>, IPC::MessageReceiver {
public:
    static Ref<RemoteSharedResourceCache> create(GPUConnectionToWebProcess&);
    virtual ~RemoteSharedResourceCache();

    void ref() const final { ThreadSafeRefCounted::ref(); }
    void deref() const final { ThreadSafeRefCounted::deref(); }

    // IPC::MessageReceiver
    void didReceiveMessage(IPC::Connection&, IPC::Decoder&) final;
};

} // namespace WebKit

//--- test.cpp
#include <WebKit/GPUProcess/RemoteSharedResourceCache.h>
#include <wtf/Ref.h>

using namespace WebKit;

// Force instantiation of Ref<RemoteSharedResourceCache>::~Ref().
void force_instantiate(Ref<RemoteSharedResourceCache> cache)
{
    cache.~Ref<RemoteSharedResourceCache>();
}

// The visible `delete static_cast<const T*>(this)` lives here; inference records
// that it consumes the receiver. (The default DestructionThread template
// argument is not printed in the specialization name.)
// CHECK-LABEL: Function: WTF::ThreadSafeRefCounted<WebKit::RemoteSharedResourceCache>::deref

// The BaseToDerived `static_cast<const T*>(this)` carries the receiver origin,
// and the `delete` invalidates that origin.
// CHECK: Dest: {{[0-9]+}} (Expr: CXXStaticCastExpr,{{.*}}) has loans to { $this }
// CHECK: InvalidateOrigin ({{[0-9]+}} (Expr: CXXStaticCastExpr,

// ~Ref() loads the m_ptr field into `ptr`, which `ptr->deref()` then deletes.
// CHECK-LABEL: Function: WTF::Ref<WebKit::RemoteSharedResourceCache>::~Ref

// Placeholder loan for the m_ptr field.
// CHECK: Issue ({{.*}}Path: $this.m_ptr{{.*}})

// The field's loan flows through exchange() into the local `ptr`.
// CHECK: Dest: {{[0-9]+}} (Decl: ptr,{{.*}}) has loans to { $this.m_ptr }

// ptr->deref() (RemoteSharedResourceCache::deref -> ThreadSafeRefCounted::deref ->
// `delete static_cast<const T*>(this)`, inferred to consume *this) invalidates
// the `$this.m_ptr`-carrying origin.
// CHECK: InvalidateOrigin ({{[0-9]+}} (Expr: ImplicitCastExpr, Type : class WebKit::RemoteSharedResourceCache *))
