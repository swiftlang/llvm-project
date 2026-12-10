// Lib provides a protocol with a static entry point, similar to SwiftUI's
// `App.main()`. Lib does not (and cannot) import the client module that
// conforms to the protocol.
public protocol Entry {
  init()
}

extension Entry {
  public static func main() {
    let local = 42
    print(local) // break in static method
    Self().run()
  }

  public func run() {
    let local = 23
    let copy = self
    print(local) // break in instance method
    let closure = {
      print(self, copy, local) // break in closure
    }
    closure()
  }
}
