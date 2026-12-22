#include "src/app/controllers/CommandLine.hpp"

#include <cstdlib>
#include <sys/resource.h>

namespace app {

void raiseRealtimePriorityLimit() {
    struct rlimit rlim;
    if (getrlimit(RLIMIT_RTPRIO, &rlim) == 0) {
        rlim.rlim_cur = rlim.rlim_max;
        setrlimit(RLIMIT_RTPRIO, &rlim);
    }
}

CommandLineOptions parseCommandLine(int argc, char** argv) {
    CommandLineOptions options;
    if (const char* env = std::getenv("VULKAN_REMOTE")) {
        const std::string value = env;
        if (value.empty() || value == "off" || value == "0")
            options.remoteDisabled = true;
        else
            options.remoteEndpoint = value;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--local") options.remoteDisabled = true;
        else if (arg.rfind("--remote=", 0) == 0) options.remoteEndpoint = arg.substr(9);
        else if (arg == "--remote" && i + 1 < argc) options.remoteEndpoint = argv[++i];
        else if (arg == "--serve") options.serveRequested = true;
        else if (arg.rfind("--serve=", 0) == 0) {
            options.serveRequested = true;
            options.servePort = arg.substr(8);
        } else if (arg == "--scene" && i + 1 < argc) options.scenePath = argv[++i];
        else if (arg.rfind("--scene=", 0) == 0) options.scenePath = arg.substr(8);
        else if (arg == "--headless") options.headless = true;
    }
    return options;
}

void applyCommandLineToEnvironment(const CommandLineOptions& options) {
    if (options.headless) {
        setenv("VULKAN_HIDE_WINDOW", "1", 1);
        setenv("VULKAN_HIDE_UI", "1", 1);
    }
    if (options.serveRequested) {
        setenv("VULKAN_SERVE", "1", 1);
        if (!options.servePort.empty())
            setenv("VULKAN_SERVE_PORT", options.servePort.c_str(), 1);
    }
    if (!options.scenePath.empty())
        setenv("VULKAN_SCENE", options.scenePath.c_str(), 1);
    if (!options.settingsPath.empty())
        setenv("VULKAN_SETTINGS", options.settingsPath.c_str(), 1);
}

} // namespace app
