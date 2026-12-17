import Templates

struct SwiftHolder {
  let wrapped: WrappedMagicInt
  let double: DoubleWrappedInt
  let number = 50
}

func use<T>(_ t: T) {}

func generic<T>(_ t: T) {
  print("break in generic")
}

func onlySwiftInstantiates() {
  let wrappedShort = WrappedMagicShort(t: 49)
  print("break in onlySwiftInstantiates")
  use(wrappedShort)
}

func main() {
  let pointee = UnsafeMutablePointer<CInt>.allocate(capacity: 1)
  pointee.initialize(to: 7)
  let wrappedInt = WrappedMagicInt(t: 42)
  let wrappedLong = WrappedMagicLong(t: 43)
  let wrappedUChar = WrappedMagicUChar(t: 44)
  let wrappedPtr = WrappedMagicIntConstPtr(t: UnsafePointer(pointee))
  let doubleWrapped = DoubleWrappedInt(m: WrappedMagicInt(t: 45))
  let triple = MagicIntTriple(t: (1, 2, 3))
  let specialized = WrapperWithSpecialization(
    t: SpecializedIntWrapper(value: 46), specialized: 1)
  let holder = SwiftHolder(
    wrapped: WrappedMagicInt(t: 47),
    double: DoubleWrappedInt(m: WrappedMagicInt(t: 48)))
  let twiceInt = twice(CInt(5))
  print("break here")
  generic(wrappedInt)
  onlySwiftInstantiates()
  use(wrappedInt)
  use(wrappedLong)
  use(wrappedUChar)
  use(wrappedPtr)
  use(doubleWrapped)
  use(triple)
  use(specialized)
  use(holder)
  use(twiceInt)
}

main()
