#include "templates.h"

int instantiate(WrappedMagicInt a, WrappedMagicLong b, WrappedMagicUChar c,
                WrappedMagicIntConstPtr d, DoubleWrappedInt e,
                MagicIntTriple f) {
  return a.t + b.t + c.t + *d.t + e.m.t + f.t[0];
}
