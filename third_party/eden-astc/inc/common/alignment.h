// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-in for Eden's common/alignment.h: the one function astc.cpp uses.
#pragma once

namespace Common {
template <class T> constexpr T DivideUp(T a, T b) {
    return (a + b - 1) / b;
}
} // namespace Common
