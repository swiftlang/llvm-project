import Lib

// In `Entry.main()` the generic `Self` is bound to `a.Client`, a type from a
// module that Lib's expression context does not import.
struct Client: Entry {
  init() {}
}

Client.main()
