import Foundation

class ObjCSubclass: NSObject {
  var x = 1
}

class Indirect: ObjCSubclass {
  var y = 2
}

class Generic<T>: NSObject {
  var t: T
  init(_ t: T) { self.t = t }
}

class Native {
  var z = 3
}

// Inherits from NSObject, but is natively reference counted.
@objc actor ObjCActor {
  let w = 5
}

protocol P {}
extension ObjCSubclass: P {}

struct References {
  let strong: ObjCSubclass
  let maybe: ObjCSubclass?
  unowned let unowned: ObjCSubclass
  weak var weak: ObjCSubclass?
  let indirect: Indirect
  let generic: Generic<Int>
  let native: Native
  let actor: ObjCActor
  // A superclass constraint makes the existential a class reference, counted
  // like the superclass.
  let constrained: any ObjCSubclass & P
}

func use<T>(_ t: T) {}

func f() {
  let object = ObjCSubclass()
  let references = References(
    strong: object, maybe: object, unowned: object, weak: object,
    indirect: Indirect(), generic: Generic(4), native: Native(),
    actor: ObjCActor(), constrained: object)
  print("break here")
  use(references)
}

f()
