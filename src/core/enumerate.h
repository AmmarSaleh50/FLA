// std::views::enumerate, also for the standard library of Clang and Xcode (libc++), which does not have it yet.
#pragma once
#include <cstddef>
#include <ranges>
#include <utility>

namespace flaci {

#ifdef __cpp_lib_ranges_enumerate
using std::views::enumerate;
#else
/// Pairs of the index and a reference to the element.
inline constexpr auto enumerate = []<std::ranges::viewable_range Range>(Range &&range) {
    return std::views::zip(std::views::iota(std::ptrdiff_t(0)), std::forward<Range>(range));
};
#endif

} // namespace flaci
