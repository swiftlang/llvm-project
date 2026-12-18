#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using VectorOfInt = std::vector<int>;
using MapOfIntToInt = std::map<int, int>;
using SetOfInt = std::set<int>;
using OptionalInt = std::optional<int>;
using PairOfInt = std::pair<int, int>;
using UniquePtrOfInt = std::unique_ptr<int>;
using SharedPtrOfInt = std::shared_ptr<int>;
using CxxString = std::string;
using CxxStringView = std::string_view;
using CxxU16String = std::u16string;
using Seconds = std::chrono::seconds;
using FunctionOfInt = std::function<int(int)>;

inline VectorOfInt makeVector() { return {1, 2, 3}; }
inline MapOfIntToInt makeMap() { return {{1, 10}, {2, 20}}; }
inline SetOfInt makeSet() { return {4, 5, 6}; }
inline OptionalInt makeOptional() { return 7; }
inline PairOfInt makePair() { return {8, 9}; }
inline UniquePtrOfInt makeUniquePtr() { return std::make_unique<int>(11); }
inline SharedPtrOfInt makeSharedPtr() { return std::make_shared<int>(12); }
inline CxxString makeString() { return "Hello"; }
inline CxxStringView makeStringView() { return "View"; }
inline CxxU16String makeU16String() { return u"Wide"; }
inline Seconds makeSeconds() { return Seconds(13); }
inline FunctionOfInt makeFunction() {
  return [](int x) { return x * 3; };
}
