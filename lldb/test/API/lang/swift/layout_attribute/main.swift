class C {}

// The layout of these types is dictated by an attribute, not derived from
// their stored properties.
@_alignment(16)
struct Aligned {
  var x: Int8 = 5
}

@_alignment(16)
struct AlignedRef {
  var x: Int8 = 6
  var obj = C()
}

@_rawLayout(size: 8, alignment: 8)
struct RawSized: ~Copyable {}

@_alignment(16)
struct AlignedObj {
  var obj = C()
}

// The case is stored in the spare bits of the payload's pointer.
enum AlignedMPE {
  case a(AlignedObj)
  case b(AlignedObj)
}

struct AroundAligned {
  var before: Int8 = 1
  var aligned = Aligned()
  var after: Int8 = 2
}

class AroundRaw {
  var before: Int = 3
  let sized = RawSized()
  var after: Int = 4
}

func use<T>(_ t: T) {}

func main() {
  let around = AroundAligned()
  let some: AlignedRef? = AlignedRef()
  let none: AlignedRef? = nil
  let raw = AroundRaw()
  let mpe = AlignedMPE.b(AlignedObj())
  use(around)
  use(some)
  use(none)
  use(raw)
  use(mpe) // break here
}

main()
