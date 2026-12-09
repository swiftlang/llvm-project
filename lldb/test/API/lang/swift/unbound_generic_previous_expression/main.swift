class Container<A, B, C> {
  var value = 42

  func touch() {
    print(value) // break in touch
  }

  func update(_ c: C) {
    print(value) // break in update
  }
}

let container = Container<Int, String, Double>()
container.touch()
container.update(1.5)
