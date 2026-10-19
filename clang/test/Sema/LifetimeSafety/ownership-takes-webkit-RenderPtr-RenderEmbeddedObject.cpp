// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2b -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -Wexperimental-lifetime-safety-field-origin-escape \
// RUN:     %t/test.cpp -verify -Winterop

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
// expected-warning@-1 {{type 'unique_ptr<WebCore::RenderEmbeddedObject, WebCore::RenderObjectDeleter>' was inferred as 'view'}}
public:
    typedef _Tp element_type;
    typedef _Dp deleter_type;
    typedef _Tp* pointer;

private:
    pointer __ptr_;
    // expected-note@-1 {{holds unmanaged raw-pointer field '__ptr_'}}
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
// expected-warning@-1 {{type 'RenderObject' was trivially inferred as 'self-contained'}}
public:
    // Out-of-line in RenderObject.cpp; consumes `*this` (it deletes the object).
    void destroy() __attribute__((ownership_takes(res, 1)));
};

// expected-warning@+1 {{type 'RenderElement' was trivially inferred as 'self-contained'}}
class RenderElement : public RenderObject { };
// expected-warning@+1 {{type 'RenderLayerModelObject' was trivially inferred as 'self-contained'}}
class RenderLayerModelObject : public RenderElement { };
// expected-warning@+1 {{type 'RenderBoxModelObject' was trivially inferred as 'self-contained'}}
class RenderBoxModelObject : public RenderLayerModelObject { };
// expected-warning@+1 {{type 'RenderBox' was trivially inferred as 'self-contained'}}
class RenderBox : public RenderBoxModelObject { };
// expected-warning@+1 {{type 'RenderReplaced' was trivially inferred as 'self-contained'}}
class RenderReplaced : public RenderBox { };
// expected-warning@+1 {{type 'RenderWidget' was trivially inferred as 'self-contained'}}
class RenderWidget : public RenderReplaced { };

} // namespace WebCore

//--- WebCore/rendering/RenderPtr.h
#pragma once
#include <memory>

namespace WebCore {

class RenderObject;

struct RenderObjectDeleter {
// expected-warning@-1 {{type 'RenderObjectDeleter' was trivially inferred as 'self-contained'}}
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

// expected-warning@+1 {{type 'RenderEmbeddedObject' was trivially inferred as 'self-contained'}}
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
