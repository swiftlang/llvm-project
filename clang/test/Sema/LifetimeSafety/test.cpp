// RUN: %clang_cc1 -fsyntax-only -I %t \
// RUN:     -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis \
// RUN:     -Wexperimental-lifetime-safety-field-origin-escape \
// RUN:     %s -verify -Winterop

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

namespace std {
template<typename T> struct remove_reference { using type = T; };
// expected-warning@+1 {{type 'remove_reference<int *&>' was trivially inferred as 'self-contained'}}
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

template <class T>
void destroy(T *ptr) {
    delete ptr;
}

template <class T>
void someotherfn(T *ptr) {
  destroy(ptr);
}

// expected-warning@+1 {{'B' was inferred as 'view'}}
struct B {
  int *i;
  // expected-note@-1 {{holds unmanaged raw-pointer field 'i'}}
};

// expected-warning@+1 {{type 'MyPtr' was inferred as 'self-contained'}}
struct MyPtr {
  // expected-note@+1{{holds managed raw-pointer field 'm_ptr'}}
  int *m_ptr;
  ~MyPtr() {
    if (auto *e = std::exchange(m_ptr, nullptr)) {
        someotherfn(e);
    }
  }
};

// expected-warning@+2 {{type 'Foo' was inferred as 'view'}}
// expected-note@+1 {{derives from class 'B' that was inferred as 'view'}}
struct Foo : MyPtr, B {
  int data;
};

