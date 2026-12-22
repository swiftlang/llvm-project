import Operators

func use<T>(_ t: T) {}

func main() {
  var a = IntWrapper(value: 7)
  let b = IntWrapper(value: 3)
  var array = Array3(values: (1, 2, 3))
  let readOnly = ReadOnlySubscript(base: 10)
  var box = Box(x: 4)
  let addressOnly = AddressOnlyIntWrapper(20)
  print("break here")
  let difference = a - b // step into minus
  let sum = a + b // step into plus
  let equal = a == b // step into equals
  let called = a(5) // step into call
  let element = array[1] // step into subscript
  let pointee = box.pointee // step into pointee
  a += b // step into compound
  use(difference)
  use(sum)
  use(equal)
  use(called)
  use(element)
  use(pointee)
  use(readOnly)
  use(addressOnly)
  use(array)
  use(box)
}

main()
