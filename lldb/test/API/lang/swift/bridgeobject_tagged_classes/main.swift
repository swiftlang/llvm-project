import Foundation

func f(_ s0: String, _ s1: String, _ s2: String, _ s3: String,
       _ s4: String, _ s5: String, _ s6: String, _ s7: String,
       _ tagged: [AnyObject]) {
  print(s0, s1, s2, s3, s4, s5, s6, s7, tagged) // break here
}

// Using the tagged pointer classes registers them with the ObjC runtime.
let tagged: [AnyObject] = [NSNumber(value: 3), NSDate(), "tagged" as NSString]

// The last byte of each string lands in the low bits of its bridge object
// word, which together cover every tagged pointer class slot.
f("abcdefgh0", "abcdefgh1", "abcdefgh2", "abcdefgh3", "abcdefgh4",
  "abcdefgh5", "abcdefgh6", "abcdefgh7", tagged)
