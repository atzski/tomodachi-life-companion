// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-in for the one Boost type astc.cpp uses, so it builds alone for the PC tests.
#pragma once
#include <cstddef>
#include <vector>

namespace boost::container {
template <std::size_t> struct inplace_alignment {};
template <bool> struct throw_on_overflow {};
template <class...> struct static_vector_options {
    using type = void;
};
// A vector with its capacity reserved up front.
template <class T, std::size_t N, class = void> struct static_vector : std::vector<T> {
    static_vector() {
        this->reserve(N);
    }
};
} // namespace boost::container
