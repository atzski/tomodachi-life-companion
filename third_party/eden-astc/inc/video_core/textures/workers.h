// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-in for Eden's worker pool: the PC tests decode on the calling thread.
#pragma once

namespace Common {
struct ThreadWorker {
    template <class F> void QueueWork(F&& work) {
        work();
    }
    void WaitForRequests() {}
};
} // namespace Common

namespace Tegra::Texture {
inline Common::ThreadWorker& GetThreadWorkers() {
    static Common::ThreadWorker workers;
    return workers;
}
} // namespace Tegra::Texture
