@_marker protocol M1 {}
@_marker protocol M2 {}
@_marker protocol M3 {}
@_marker protocol ClassBoundMarker: AnyObject {}
protocol P {}
protocol ClassBound: AnyObject {}

struct S: M1, M2, M3, P, Sendable {
  var x = 1
}

class Base {
  var b = 5
}

final class C: Base, M1, M2, ClassBoundMarker, P, ClassBound {
  var y = 2
}

enum Payload {
  case markers(any M1 & M2)
  case none
}

// Marker protocols don't exist at runtime, so each field has the layout of its
// type with the marker protocols removed: Any, Any, AnyObject, AnyObject,
// Optional<Any>, AnyObject, ClassBound, Base, P, Any, P, Payload with an Any
// payload, a function of Any, and Any.Type.
struct Fields {
  var twoMarkers: any M1 & M2
  var threeMarkers: any M1 & M2 & M3
  var classBound: any M1 & AnyObject
  var classBoundTwo: any M1 & M2 & AnyObject
  var optional: (any M1 & M2)?
  var classBoundMarker: any ClassBoundMarker
  var classBoundMarkerAndClassBound: any ClassBoundMarker & ClassBound
  var superclassAndMarker: any Base & M1
  var markerAndProtocol: any M1 & P
  var sendable: any Sendable
  var sendableAndProtocol: any P & Sendable
  var payload: Payload
  var function: (any M1 & M2) -> Int
  var metatype: any (M1 & M2).Type
}

struct Box<T> {
  var payload: T
  var tag = 3
}

func use<T>(_ t: T) {}

func f() {
  let twoMarkers: any M1 & M2 = S()
  let threeMarkers: any M1 & M2 & M3 = S()
  let classBound: any M1 & AnyObject = C()
  let classBoundMarker: any ClassBoundMarker = C()
  // Reflection metadata names this type P, dropping its class constraint, so a
  // field of this type would make the two sides disagree.
  let classBoundMarkerAndProtocol: any ClassBoundMarker & P = C()
  let superclassAndMarker: any Base & M1 = C()
  let fields = Fields(
    twoMarkers: S(), threeMarkers: S(), classBound: C(), classBoundTwo: C(),
    optional: S(), classBoundMarker: C(), classBoundMarkerAndClassBound: C(),
    superclassAndMarker: C(), markerAndProtocol: S(), sendable: S(),
    sendableAndProtocol: S(),
    payload: .markers(S()), function: { _ in 6 }, metatype: S.self)
  let box = Box<any M1 & M2>(payload: S())
  print("break here")
  use((twoMarkers, threeMarkers, classBound, classBoundMarker,
       classBoundMarkerAndProtocol, superclassAndMarker, fields, box))
}

f()
