// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -Wexperimental-lifetime-safety-field-origin-escape \
// RUN:     %t/test.cpp -verify -Winterop

// Mirrors WebKit's Node reference-counting for `WTF::Ref<HTMLSpanElement>::~Ref()`
// (inlined as separate headers, in the real dependency order). HTMLSpanElement is
// Node-derived: `ptr->deref()` resolves to the inline `Node::deref()`, whose final
// `delete this` lives in the OUT-OF-LINE `removedLastRef()`. As in the real tree
// that deletion is not header-visible, so `removedLastRef()` is annotated
// `ownership_takes(res, 1)` (it consumes `*this`); the inference then propagates
// that through `Node::deref` -> `derefIfNotNull` -> `~Ref`.
//
// NOTE: `RawPtrTraits::exchange` is modeled as in the real tree (by-reference,
// forwarding to `std::exchange`, with no explicit lifetime annotation (TU inference supplies it)),
// and the deep Node hierarchy is reproduced only structurally (empty bodies,
// out-of-line declared destructors) -- enough to carry the ref/deref semantics.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
#define SWIFT_SELF_CONTAINED __attribute__((swift_attr("Escapable")))

//--- utility
#pragma once
namespace std {
template<typename T> struct remove_reference { using type = T; };
//expected-warning@+1 {{type 'remove_reference<WebCore::HTMLSpanElement *&>' was trivially inferred as 'self-contained'}}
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
// expected-warning@-1 {{type 'RawPtrTraits<WebCore::HTMLSpanElement>' was trivially inferred as 'self-contained'}}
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

// expected-warning@+1 {{type 'DefaultRefDerefTraits<WebCore::HTMLSpanElement>' was trivially inferred as 'self-contained'}}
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
// expected-warning@-1 {{type 'Ref<WebCore::HTMLSpanElement>' was inferred as 'self-contained'}}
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
// Node::ref/deref are virtual). Its other bases (ScriptWrappable,
// CanMakeWeakPtr...) are omitted as irrelevant here.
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

    // Out-of-line in Node.cpp; this is where `delete this` actually happens, so
    // it is annotated as consuming `*this`.
    void removedLastRef() __attribute__((ownership_takes(res, 1)));

protected:
    ~Node() = default;

private:
    static constexpr unsigned s_refCountIncrement = 2;
    mutable unsigned m_refCountAndParentBit { s_refCountIncrement };
};

// expected-warning@+1 {{type 'ContainerNode' was inferred as 'self-contained'}}
class ContainerNode : public Node { };
// expected-warning@+1 {{type 'Element' was inferred as 'self-contained'}}
class Element : public ContainerNode { };
// expected-warning@+1 {{type 'StyledElement' was inferred as 'self-contained'}}
class StyledElement : public Element { };
// expected-warning@+1 {{type 'HTMLElement' was inferred as 'self-contained'}}
class HTMLElement : public StyledElement { };

} // namespace WebCore

//--- WebCore/html/HTMLSpanElement.h
#pragma once
#include <WebCore/dom/Node.h>

namespace WebCore {

class HTMLSpanElement final : public HTMLElement {
// expected-warning@-1 {{type 'HTMLSpanElement' was inferred as 'self-contained'}}
public:
    ~HTMLSpanElement();
};

} // namespace WebCore

//--- test.cpp
#include <WebCore/html/HTMLSpanElement.h>
#include <wtf/Ref.h>

using namespace WebCore;

// Force instantiation of Ref<HTMLSpanElement>::~Ref().
void force_instantiate(Ref<HTMLSpanElement> element)
{
    element.~Ref<HTMLSpanElement>();
}
