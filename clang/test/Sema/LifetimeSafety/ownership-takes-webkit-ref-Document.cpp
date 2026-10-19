// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -Wexperimental-lifetime-safety-field-origin-escape \
// RUN:     %t/test.cpp -verify -Winterop

// Mirrors WebKit's Node reference-counting for `WTF::Ref<Document>::~Ref()`.
// Document is ContainerNode-derived and re-declares ref()/deref() as `final`
// forwarders to ContainerNode:: (== Node::). As with every Node, the final
// `delete this` is in the OUT-OF-LINE `removedLastRef()`, annotated
// `ownership_takes(res, 1)`; the inference propagates it through
// Node::deref -> Document::deref -> derefIfNotNull -> ~Ref.
//
// NOTE: `RawPtrTraits::exchange` is modeled as in the real tree (by-reference,
// forwarding to `std::exchange`, with no explicit lifetime annotation (TU inference supplies it)).
// Document's many non-Node mixin bases (TreeScope, ScriptExecutionContext, ...)
// are omitted as irrelevant to the Ref<Document> destructor.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
#define SWIFT_SELF_CONTAINED __attribute__((swift_attr("Escapable")))

//--- utility
#pragma once
namespace std {
template<typename T> struct remove_reference { using type = T; };
//expected-warning@+1 {{type 'remove_reference<WebCore::Document *&>' was trivially inferred as 'self-contained'}}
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
// expected-warning@-1 {{type 'RawPtrTraits<WebCore::Document>' was trivially inferred as 'self-contained'}}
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

//--- wtf/Ref.h
#pragma once
#include <wtf/Compiler.h>
#include <wtf/RawPtrTraits.h>

namespace WTF {

// expected-warning@+1 {{type 'DefaultRefDerefTraits<WebCore::Document>' was trivially inferred as 'self-contained'}}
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
// expected-warning@-1 {{type 'Ref<WebCore::Document>' was inferred as 'self-contained'}}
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

//--- WebCore/dom/Node.h
#pragma once
#include <wtf/Compiler.h>

namespace WebCore {

// EventTarget declares pure-virtual ref()/deref(); Node overrides them (so
// Node::ref/deref are virtual and Document can mark its forwarders `final`).
// EventTarget's other bases are omitted as irrelevant here.
class EventTarget {
// expected-warning@-1 {{type 'EventTarget' was trivially inferred as 'self-contained'}}
public:
    virtual void ref() const = 0;
    virtual void deref() const = 0;

protected:
    virtual ~EventTarget() = default;
};

class Node : public EventTarget {
// expected-warning@-1 {{type 'Node' was inferred as 'self-contained'}}
public:
    ALWAYS_INLINE void ref() const { m_refCountAndParentBit += s_refCountIncrement; }

    ALWAYS_INLINE void deref() const
    {
        auto updatedRefCount = m_refCountAndParentBit - s_refCountIncrement;
        if (!updatedRefCount) {
            const_cast<Node&>(*this).removedLastRef();
            return;
        }
        m_refCountAndParentBit = updatedRefCount;
    }

    // Out-of-line in Node.cpp; where `delete this` actually happens.
    void removedLastRef() __attribute__((ownership_takes(res, 1)));

protected:
    ~Node() = default;

private:
    static constexpr unsigned s_refCountIncrement = 2;
    mutable unsigned m_refCountAndParentBit { s_refCountIncrement };
};

// expected-warning@+1 {{type 'ContainerNode' was inferred as 'self-contained'}}
class ContainerNode : public Node { };

} // namespace WebCore

//--- WebCore/dom/Document.h
#pragma once
#include <WebCore/dom/Node.h>

namespace WebCore {

class Document : public ContainerNode {
// expected-warning@-1 {{type 'Document' was inferred as 'self-contained'}}
public:
    void ref() const final { ContainerNode::ref(); }
    void deref() const final { ContainerNode::deref(); }

    virtual ~Document();

    // Out-of-line in Document.cpp.
    void removedLastRef() __attribute__((ownership_takes(res, 1)));
};

} // namespace WebCore

//--- test.cpp
#include <WebCore/dom/Document.h>
#include <wtf/Ref.h>

using namespace WebCore;

// Force instantiation of Ref<Document>::~Ref().
void force_instantiate(Ref<Document> document)
{
    document.~Ref<Document>();
}
