import Lib
import Other

func f(_ p: Point) -> Int32 {
  return overlayFunc(p) + other() // break here
}

print(f(Point(x: 1, y: 2)))
