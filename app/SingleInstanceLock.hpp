#pragma once

#include <string>

namespace app {

// Cross-process guard that allows only one application instance at a time.
//
// The lock is an exclusive flock(2) on a per-user lock file under
// $XDG_RUNTIME_DIR (falling back to /tmp). flock is owned by the open file
// description, so the kernel releases it when the process exits, including
// crashes: a leftover file never blocks the next run and there is no stale-PID
// protocol to clean up. A second instance that finds the lock taken logs the
// owner PID and blocks until the first instance exits, then continues normally.
//
// The file itself is deliberately never unlinked: a waiting process holds the
// old inode, so removing the path would let a third process create a fresh file
// and acquire the lock while the waiter still owns the deleted one.
class SingleInstanceLock {
public:
    SingleInstanceLock() = default;
    ~SingleInstanceLock();

    SingleInstanceLock(const SingleInstanceLock&) = delete;
    SingleInstanceLock& operator=(const SingleInstanceLock&) = delete;

    // Acquires the lock, blocking while another instance owns it. Returns
    // false when the lock file cannot be created/opened; the caller may then
    // continue without the guard instead of failing to start.
    bool acquire();

    // Releases the lock early; the destructor also calls this.
    void release();

    // True when this object currently owns the lock.
    bool held() const { return fd_ >= 0; }

    // Lock file path chosen by the last acquire() call.
    const std::string& path() const { return path_; }

private:
    int fd_ = -1;
    std::string path_;
};

} // namespace app
