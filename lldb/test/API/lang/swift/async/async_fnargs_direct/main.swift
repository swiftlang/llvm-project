final class Box {
  var value = 42
}

// Too large to be passed in registers, so it is passed indirectly.
struct Big {
  var a = 1
  var b = 2
  var c = 3
  var d = 4
  var e = 5
}

@inline(never)
func suspend() async {
  print("suspend")
}

var sink = 0

@inline(never)
func direct(_ n: Int, _ box: Box, _ big: Big) async {
  print("before suspend") // Set ramp breakpoint here
  await suspend()
  sink = n &+ box.value &+ big.c // Set breakpoint here
}

@main struct Main {
  static func main() async {
    await direct(7, Box(), Big())
  }
}
