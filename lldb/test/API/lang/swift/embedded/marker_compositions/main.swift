@_marker protocol M1 {}
@_marker protocol M2 {}
@_marker protocol ClassBoundMarker: AnyObject {}
protocol P {}

struct S: M1, M2, P {
  var x = 1
}

class Base {
  var b = 5
}

final class C: Base, M1, M2, ClassBoundMarker, P {
  var y = 2
}

// Marker protocols don't exist at runtime, so each field has the layout of its
// type with the marker protocols removed: Any, Any, AnyObject, AnyObject,
// Base, and P.
struct Fields {
  var twoMarkers: any M1 & M2
  var classBound: any M1 & AnyObject
  var classBoundMarker: any ClassBoundMarker
  var superclassAndMarker: any Base & M1
  var markerAndProtocol: any M1 & P
}

func f() {
  let twoMarkers: any M1 & M2 = S()
  let classBound: any M1 & AnyObject = C()
  let classBoundMarker: any ClassBoundMarker = C()
  let superclassAndMarker: any Base & M1 = C()
  let markerAndProtocol: any M1 & P = S()
  let fields = Fields(
    twoMarkers: S(), classBound: C(), classBoundMarker: C(),
    superclassAndMarker: C(), markerAndProtocol: S())
  print("break here")
}

f()
