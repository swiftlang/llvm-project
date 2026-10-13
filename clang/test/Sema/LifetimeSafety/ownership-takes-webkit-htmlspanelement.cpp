// REQUIRES: asserts
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -mllvm -debug-only=LifetimeFacts -Wlifetime-safety -Wno-dangling \
// RUN:     %t/test.cpp 2>&1 | FileCheck %t/test.cpp

// Mirrors WebKit's Node reference-counting for `WTF::Ref<HTMLSpanElement>::~Ref()`
// (inlined as separate headers, in the real dependency order). HTMLSpanElement is
// Node-derived: `ptr->deref()` resolves to the inline `Node::deref()`, whose final
// `delete this` lives in the OUT-OF-LINE `removedLastRef()`. As in the real tree
// that deletion is not header-visible, so `removedLastRef()` is annotated
// `ownership_takes(res, 1)` (it consumes `*this`); the inference then propagates
// that through `Node::deref` -> `derefIfNotNull` -> `~Ref`.
//
// NOTE: `RawPtrTraits::exchange` is the self-contained form (not std::exchange),
// and the deep Node hierarchy is reproduced only structurally (empty bodies,
// out-of-line declared destructors) -- enough to carry the ref/deref semantics.

//--- wtf/Compiler.h
#pragma once
#define ALWAYS_INLINE inline
#define LIFETIME_BOUND [[clang::lifetimebound]]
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

//--- WebCore/dom/Node.h
#pragma once
#include <wtf/Compiler.h>

namespace WebCore {

// EventTarget declares pure-virtual ref()/deref(); Node overrides them (so
// Node::ref/deref are virtual). Its other bases (ScriptWrappable,
// CanMakeWeakPtr...) are omitted as irrelevant here.
class EventTarget {
public:
    virtual void ref() const = 0;
    virtual void deref() const = 0;

protected:
    virtual ~EventTarget() = default;
};

class Node : public EventTarget {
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

class ContainerNode : public Node { };
class Element : public ContainerNode { };
class StyledElement : public Element { };
class HTMLElement : public StyledElement { };

} // namespace WebCore

//--- WebCore/html/HTMLSpanElement.h
#pragma once
#include <WebCore/dom/Node.h>

namespace WebCore {

class HTMLSpanElement final : public HTMLElement {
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

// CHECK-LABEL: Function: WTF::Ref<WebCore::HTMLSpanElement>::~Ref

// Placeholder loan for the m_ptr field.
// CHECK: Issue ({{.*}}Path: $this.m_ptr{{.*}})

// The field's loan flows through exchange() into the local `ptr`.
// CHECK: Dest: {{[0-9]+}} (Decl: ptr,{{.*}}) has loans to { $this.m_ptr }

// ptr->deref() (Node::deref -> removedLastRef, inferred to consume *this)
// invalidates `ptr`.
// CHECK: InvalidateOrigin
