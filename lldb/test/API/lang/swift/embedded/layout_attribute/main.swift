import Synchronization

// The layout of these types is not derived from their stored properties.
@_alignment(16)
struct Aligned {
  var x: Int8 = 5
}

struct AroundAligned {
  var before: Int8 = 1
  var aligned = Aligned()
  var after: Int8 = 2
}

struct AroundAtomic: ~Copyable {
  var before: Int = 3
  let atomic = Atomic<Int>(9)
  var after: Int = 4
}

func use<T: ~Copyable>(_ t: borrowing T) {}

func main() {
  let around = AroundAligned()
  let atomic = AroundAtomic()
  use(around)
  use(atomic) // break here
}

main()
