#pragma once

#include <string>

namespace app {

// Parsed process arguments. `main()` stays a thin wrapper: it applies these to
// the environment (the rest of the app reads VULKAN_* vars), then runs MyApp.
struct CommandLineOptions {
    std::string remoteEndpoint = "127.0.0.1:8080";
    bool remoteDisabled = false;
    bool serveRequested = false;
    std::string servePort;
    std::string scenePath;
    std::string settingsPath;
    bool headless = false;
};

// Raise RLIMIT_RTPRIO so driver/audio threads can use SCHED_FIFO.
void raiseRealtimePriorityLimit();

// Seed defaults from VULKAN_REMOTE, then apply --remote/--local/--serve/--scene
// and the headless flags.
CommandLineOptions parseCommandLine(int argc, char** argv);

// Publish the resolved options as VULKAN_* environment variables.
void applyCommandLineToEnvironment(const CommandLineOptions& options);

} // namespace app
