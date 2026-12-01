import CoreVideo

extension CVPixelBuffer {
  func foo() {
    print(self) // break here
  }
}

func createPixelBuffer(width: Int, height: Int) -> CVPixelBuffer {
  var pixelBuffer: CVPixelBuffer?
  let attributes: [String: Any] = [:]
  _ = CVPixelBufferCreate(
    kCFAllocatorDefault, width, height, kCVPixelFormatType_32BGRA,
    attributes as CFDictionary, &pixelBuffer)
  return pixelBuffer!
}

func main() {
  let b = createPixelBuffer(width: 10, height: 10)
  b.foo()
  print(b)
}

main()
