struct IntWrapper {
  int value;

  IntWrapper operator-(IntWrapper rhs) const {
    return IntWrapper{value - rhs.value}; // in operator-
  }
  IntWrapper &operator+=(IntWrapper rhs) {
    value += rhs.value;
    return *this;
  }
  int operator()() const { return value; }
  int operator()(int x) const {
    return value + x; // in operator()
  }
  IntWrapper &operator++() {
    value++;
    return *this;
  }
  friend bool operator==(const IntWrapper &lhs, const IntWrapper &rhs) {
    return lhs.value == rhs.value; // in operator==
  }
  friend IntWrapper operator-(const IntWrapper &operand) {
    return IntWrapper{-operand.value};
  }
};

inline IntWrapper operator+(IntWrapper lhs, IntWrapper rhs) {
  return IntWrapper{lhs.value + rhs.value}; // in operator+
}

inline bool operator<(IntWrapper lhs, IntWrapper rhs) {
  return lhs.value < rhs.value;
}

struct Array3 {
  int values[3];

  const int &operator[](int i) const { return values[i]; }
  int &operator[](int i) {
    return values[i]; // in operator[]
  }
};

struct ReadOnlySubscript {
  int base;

  int operator[](int i) const { return base + i; }
};

struct Box {
  int x;

  const int &operator*() const { return x; }
  int &operator*() {
    return x; // in operator*
  }
};

// A non-trivial copy constructor makes Swift pass this type indirectly.
struct AddressOnlyIntWrapper {
  int value;

  AddressOnlyIntWrapper(int value) : value(value) {}
  AddressOnlyIntWrapper(const AddressOnlyIntWrapper &other)
      : value(other.value) {}

  AddressOnlyIntWrapper operator-(AddressOnlyIntWrapper rhs) const {
    return AddressOnlyIntWrapper(value - rhs.value);
  }
  int operator()(int x) const { return value + x; }
};
