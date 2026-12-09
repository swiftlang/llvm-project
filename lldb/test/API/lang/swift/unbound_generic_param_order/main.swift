class Container<A, B, C> {
  var value = 42

  func touch() {
    print(value) // break in touch
  }

  // The compiler emits the metadata of a method's generic parameters in the
  // order it materializes them, which here puts C's metadata first.
  func update(_ c: C) {
    print(value) // break in update
  }
}

struct Pair<A, B, C> {
  var value = 23

  mutating func update(_ c: C) {
    print(value) // break in struct update
  }
}

let container = Container<Int, String, Double>()
container.touch()
container.update(1.5)
var pair = Pair<Int, String, Double>()
pair.update(2.5)
