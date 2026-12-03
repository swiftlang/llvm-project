// The layout of this type is not derived from its stored properties.
@_alignment(16)
struct Aligned {
  var x: Int8 = 5
}

struct AroundAligned {
  var before: Int8 = 1
  var aligned = Aligned()
  var after: Int8 = 2
}

func use(_ t: AroundAligned) {}

func main() {
  let around = AroundAligned()
  use(around) // break here
}

main()
