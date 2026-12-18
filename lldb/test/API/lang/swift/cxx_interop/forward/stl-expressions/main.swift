import CxxStdlib
import STL

func use<T: ~Copyable>(_ t: borrowing T) {}

func main() {
  let vector = makeVector()
  let map = makeMap()
  let set = makeSet()
  let optional = makeOptional()
  let pair = makePair()
  let uniquePtr = makeUniquePtr()
  let sharedPtr = makeSharedPtr()
  let string = makeString()
  let stringView = makeStringView()
  let u16String = makeU16String()
  let seconds = makeSeconds()
  let function = makeFunction()
  print("break here")
  var sum: CInt = 0
  for element in vector {
    sum += element
    print("break in loop")
  }
  use(map)
  use(set)
  use(optional)
  use(pair)
  use(uniquePtr)
  use(sharedPtr)
  use(string)
  use(stringView)
  use(u16String)
  use(seconds)
  use(function)
  use(sum)
}

main()
