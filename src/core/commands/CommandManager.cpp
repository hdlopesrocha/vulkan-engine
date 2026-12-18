#include "src/core/commands/CommandManager.hpp"

#include <algorithm>
#include <iostream>

CommandManager::~CommandManager() {
    std::lock_guard<std::mutex> ql(queueMutex);
    while (!commandQueue.empty()) commandQueue.pop();
    std::lock_guard<std::mutex> hl(handlersMutex);
    handlers.clear();
}

void CommandManager::subscribe(HandlerPtr handler) {
    if (!handler) return;
    std::lock_guard<std::mutex> lock(handlersMutex);
    if (std::find(handlers.begin(), handlers.end(), handler) == handlers.end())
        handlers.push_back(handler);
}

void CommandManager::unsubscribe(HandlerPtr handler) {
    if (!handler) return;
    std::lock_guard<std::mutex> lock(handlersMutex);
    handlers.erase(std::remove(handlers.begin(), handlers.end(), handler),
                   handlers.end());
}

void CommandManager::publish(const CommandPtr& command) {
    if (!command) return;
    {
        std::lock_guard<std::mutex> lock(handlersMutex);
        dispatchScratch = handlers;
    }
    for (auto h : dispatchScratch) {
        try {
            if (h) h->onCommand(command);
        } catch (const std::exception& e) {
            std::cerr << "Command handler threw exception: " << e.what() << "\n";
        } catch (...) {
            std::cerr << "Command handler threw unknown exception\n";
        }
    }
}

void CommandManager::queue(const CommandPtr& command) {
    if (!command) return;
    std::lock_guard<std::mutex> lock(queueMutex);
    commandQueue.push(command);
}

void CommandManager::processQueued() {
    std::vector<CommandPtr> commands;
    {
        std::lock_guard<std::mutex> lock(queueMutex);
        while (!commandQueue.empty()) {
            commands.push_back(commandQueue.front());
            commandQueue.pop();
        }
    }
    for (const auto& c : commands) publish(c);
}
