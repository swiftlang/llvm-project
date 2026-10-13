// REQUIRES: asserts
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -mllvm -debug-only=LifetimeFacts -Wlifetime-safety -Wno-dangling \
// RUN:     %t/test.cpp 2>&1 | FileCheck %t/test.cpp

// Mirrors WebKit's `RenderPtr<RenderEmbeddedObject>::~RenderPtr()`. RenderPtr is
// `std::unique_ptr<T, RenderObjectDeleter>`: its destructor (via reset()) invokes
// the deleter on the owned pointer, and the deleter calls RenderObject::destroy().
// Both `RenderObjectDeleter::operator()` and `RenderObject::destroy()` are
// out-of-line in the real tree, so they are annotated `ownership_takes`:
//   - operator()(RenderObject*): index 2 (index 1 is the deleter's own `this`)
//   - RenderObject::destroy(): index 1 (consumes `*this`)
// ~unique_ptr() delegates to reset() (exactly as libc++ does), which loads the
// owned pointer into a local and passes it to the (ownership_takes) deleter; the
// analysis sees that as deleting it. The deleter call therefore surfaces in
// reset(), so that is where the CHECKs are anchored.
//
// NOTE: `<memory>` is reduced to a minimal std::unique_ptr; RenderWidget's
// RefCounted<> base (an orthogonal destruction path inside the out-of-line
// destroy()) is omitted since destroy() is opaque+annotated here.

//--- memory
#pragma once
namespace std {

// Models libc++'s std::unique_ptr call chain exactly: ~unique_ptr() delegates to
// reset(), which loads the owned pointer into a local and invokes the deleter on
// it. (The __compressed_pair storage is simplified to two members; it does not
// affect the dataflow.)
template <class _Tp, class _Dp> class unique_ptr {
public:
    typedef _Tp element_type;
    typedef _Dp deleter_type;
    typedef _Tp* pointer;

private:
    pointer __ptr_;
    deleter_type __deleter_;

public:
    constexpr unique_ptr() noexcept : __ptr_(), __deleter_() { }
    explicit unique_ptr(pointer __p) noexcept : __ptr_(__p), __deleter_() { }

    ~unique_ptr() { reset(); }

    pointer operator->() const noexcept { return __ptr_; }
    pointer get() const noexcept { return __ptr_; }
    deleter_type& get_deleter() noexcept { return __deleter_; }

    pointer release() noexcept
    {
        pointer __t = __ptr_;
        __ptr_ = pointer();
        return __t;
    }

    void reset(pointer __p = pointer()) noexcept
    {
        pointer __tmp = __ptr_;
        __ptr_ = __p;
        if (__tmp)
            __deleter_(__tmp);
    }
};

} // namespace std

//--- wtf/Compiler.h
#pragma once

//--- WebCore/rendering/RenderObject.h
#pragma once

namespace WebCore {

class RenderObject {
public:
    // Out-of-line in RenderObject.cpp; consumes `*this` (it deletes the object).
    void destroy() __attribute__((ownership_takes(res, 1)));
};

class RenderElement : public RenderObject { };
class RenderLayerModelObject : public RenderElement { };
class RenderBoxModelObject : public RenderLayerModelObject { };
class RenderBox : public RenderBoxModelObject { };
class RenderReplaced : public RenderBox { };
class RenderWidget : public RenderReplaced { };

} // namespace WebCore

//--- WebCore/rendering/RenderPtr.h
#pragma once
#include <memory>

namespace WebCore {

class RenderObject;

struct RenderObjectDeleter {
    // Out-of-line in RenderObject.cpp; its body is `renderer->destroy();`, so it
    // consumes its RenderObject* argument (source index 2; index 1 is the
    // deleter object's own `this`).
    void operator()(RenderObject*) const __attribute__((ownership_takes(res, 2)));
};

template<typename T> using RenderPtr = std::unique_ptr<T, RenderObjectDeleter>;

} // namespace WebCore

//--- WebCore/rendering/RenderEmbeddedObject.h
#pragma once
#include <WebCore/rendering/RenderObject.h>

namespace WebCore {

class RenderEmbeddedObject final : public RenderWidget { };

} // namespace WebCore

//--- test.cpp
#include <WebCore/rendering/RenderEmbeddedObject.h>
#include <WebCore/rendering/RenderPtr.h>

using namespace WebCore;

// Force instantiation of RenderPtr<RenderEmbeddedObject>::~RenderPtr().
void force_instantiate(RenderPtr<RenderEmbeddedObject> renderer)
{
    renderer.~RenderPtr<RenderEmbeddedObject>();
}

// ~RenderPtr() == ~unique_ptr(), which calls reset(); the deleter is invoked
// there.
// CHECK-LABEL: Function: std::unique_ptr<WebCore::RenderEmbeddedObject, WebCore::RenderObjectDeleter>::reset

// Placeholder loan for the owned-pointer field.
// CHECK: Issue ({{.*}}Path: $this.__ptr_{{.*}})

// The field's loan is loaded into the local `__tmp`.
// CHECK: Dest: {{[0-9]+}} (Decl: __tmp,{{.*}}) has loans to { $this.__ptr_ }

// The deleter (ownership_takes its RenderObject* argument) invalidates `__tmp`.
// CHECK: InvalidateOrigin
