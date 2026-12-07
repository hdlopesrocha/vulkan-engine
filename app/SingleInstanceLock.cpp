#include "SingleInstanceLock.hpp"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace {

// Per-user lock file in the runtime directory, so every build/checkout of the
// app (bin/app, bin/app debug, ...) shares one lock. The UID suffix keeps the
// /tmp fallback from colliding between users.
std::string lockFilePath() {
    const char* runtimeDir = std::getenv("XDG_RUNTIME_DIR");
    const std::string dir =
        (runtimeDir != nullptr && runtimeDir[0] == '/') ? runtimeDir : "/tmp";
    return dir + "/vulkan-engine-app-" +
           std::to_string(static_cast<long long>(::getuid())) + ".lock";
}

// Informational only: the PID the current owner wrote after acquiring. The
// file may be empty during the tiny window between flock and the write.
std::string readOwnerPid(int fd) {
    char buffer[32] = {};
    const ssize_t count = ::pread(fd, buffer, sizeof(buffer) - 1, 0);
    if (count <= 0) return {};

    std::string pid(buffer, static_cast<size_t>(count));
    while (!pid.empty() && (pid.back() == '\n' || pid.back() == '\r' ||
                            pid.back() == ' ')) {
        pid.pop_back();
    }
    return pid;
}

void writeOwnerPid(int fd) {
    const std::string pid =
        std::to_string(static_cast<long long>(::getpid())) + "\n";
    if (::ftruncate(fd, 0) != 0) return;
    (void)::pwrite(fd, pid.data(), pid.size(), 0);
}

} // namespace

namespace app {

SingleInstanceLock::~SingleInstanceLock() {
    release();
}

bool SingleInstanceLock::acquire() {
    if (fd_ >= 0) return true;

    path_ = lockFilePath();
    // 0600: only this user may inspect or replace the lock file. O_CLOEXEC
    // keeps the descriptor out of children (Blender, sound helpers), which
    // would otherwise inherit and keep the lock alive after the app exits.
    // O_NOFOLLOW refuses a pre-planted symlink in the /tmp fallback.
    const int fd = ::open(path_.c_str(),
                          O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) {
        std::cerr << "[SingleInstance] cannot open lock file '" << path_
                  << "': " << std::strerror(errno)
                  << "; running without the single-instance guard" << std::endl;
        return false;
    }

    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno != EWOULDBLOCK) {
            std::cerr << "[SingleInstance] flock failed: "
                      << std::strerror(errno)
                      << "; running without the single-instance guard"
                      << std::endl;
            ::close(fd);
            return false;
        }

        const std::string owner = readOwnerPid(fd);
        std::cerr << "[SingleInstance] another instance"
                  << (owner.empty() ? std::string() : " (pid " + owner + ")")
                  << " is running; waiting for it to exit..." << std::endl;

        // Block until the owner closes its descriptor. EINTR only reports a
        // signal; the wait is still valid, so just retry.
        while (::flock(fd, LOCK_EX) != 0) {
            if (errno == EINTR) continue;
            std::cerr << "[SingleInstance] flock failed: "
                      << std::strerror(errno)
                      << "; running without the single-instance guard"
                      << std::endl;
            ::close(fd);
            return false;
        }
        std::cerr << "[SingleInstance] previous instance exited; continuing"
                  << std::endl;
    }

    writeOwnerPid(fd);
    fd_ = fd;
    return true;
}

void SingleInstanceLock::release() {
    if (fd_ < 0) return;
    // Closing the descriptor drops the flock; whatever PID it holds is stale
    // but harmless because the next owner overwrites it after acquiring.
    ::close(fd_);
    fd_ = -1;
}

} // namespace app
