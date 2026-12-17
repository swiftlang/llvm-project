#include <stddef.h>

template <class T>
struct MagicWrapper {
  T t;
  int getValuePlusArg(int arg) const { return t + arg; }
};

// Swift names these specializations after the Swift types of their template
// arguments, for example MagicWrapper<CInt>, while the C++ debug info calls
// them MagicWrapper<int>.
typedef MagicWrapper<int> WrappedMagicInt;
typedef MagicWrapper<long> WrappedMagicLong;
typedef MagicWrapper<unsigned char> WrappedMagicUChar;
typedef MagicWrapper<const int *> WrappedMagicIntConstPtr;

template <class M>
struct DoubleWrapper {
  M m;
  int getValuePlusArg(int arg) const { return m.getValuePlusArg(arg); }
};

typedef DoubleWrapper<MagicWrapper<int>> DoubleWrappedInt;

template <class T, size_t Size>
struct MagicArray {
  T t[Size];
};

typedef MagicArray<int, 3> MagicIntTriple;

struct SpecializedIntWrapper {
  int value;
};

// Swift and C++ spell this specialization the same way. Being explicit, it is
// defined in the module's own debug info.
template <>
struct MagicWrapper<SpecializedIntWrapper> {
  SpecializedIntWrapper t;
  int specialized = 1;
  int getValuePlusArg(int arg) const { return t.value + arg + specialized; }
};

typedef MagicWrapper<SpecializedIntWrapper> WrapperWithSpecialization;

// Only the Swift compiler instantiates this specialization, so no debug info
// defines it.
typedef MagicWrapper<short> WrappedMagicShort;

template <class T>
T twice(T x) {
  return x + x;
}

// Defined in impl.cpp, so that the C++ debug info defines the implicit
// specializations.
int instantiate(WrappedMagicInt, WrappedMagicLong, WrappedMagicUChar,
                WrappedMagicIntConstPtr, DoubleWrappedInt, MagicIntTriple);
