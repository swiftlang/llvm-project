func use<T>(_ t: T) {}

final class Provider {
  func enterURLMode(_ url: Int, completion: @escaping (Int?) -> Void) {
    completion(nil)
  }
}

class Step {
  let provider = Provider()
  let url: Int = 42

  func execute(completion: @escaping (Int?) -> Void) {
    let local = 23
    use(local)
    provider.enterURLMode(url) { error in
      completion(error) // break in class closure
    }
  }

  func executeCapturingSelf(completion: @escaping (Int?) -> Void) {
    provider.enterURLMode(url) { error in
      completion(error) // break in capturing closure
      use(self)
    }
  }
}

struct StructStep {
  let provider = Provider()
  let url: Int = 43

  func execute(completion: @escaping (Int?) -> Void) {
    provider.enterURLMode(url) { error in
      completion(error) // break in struct closure
    }
  }
}

class GenericStep<T> {
  let provider = Provider()
  let url: Int = 44
  let payload: T

  init(_ payload: T) { self.payload = payload }

  func execute(completion: @escaping (Int?) -> Void) {
    provider.enterURLMode(url) { error in
      completion(error) // break in generic closure
    }
  }
}

class ConstrainedStep<C: Collection> {
  let provider = Provider()
  let url: Int = 45
  let first: C.Element?

  init(_ c: C) { first = c.first }

  func execute(completion: @escaping (Int?) -> Void) {
    provider.enterURLMode(url) { error in
      completion(error) // break in constrained closure
    }
  }

  func executeUsingC(completion: @escaping (Int?) -> Void) {
    provider.enterURLMode(url) { error in
      use(C.self)
      completion(error) // break in closure using C
    }
  }
}

Step().execute { _ in }
Step().executeCapturingSelf { _ in }
StructStep().execute { _ in }
GenericStep("payload").execute { _ in }
ConstrainedStep([1, 2]).execute { _ in }
ConstrainedStep([1, 2]).executeUsingC { _ in }
