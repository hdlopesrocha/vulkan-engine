# `src/core/commands/` API

### `Command` (`Command.hpp`)
- `virtual ~Command() = default`
- `virtual const char* name() const = 0` — stable diagnostic command name.
- `using CommandPtr = std::shared_ptr<Command>`.

### `ICommandHandler` (`ICommandHandler.hpp`)
- `virtual void onCommand(const CommandPtr& command) = 0`.

### `CommandManager` (`CommandManager.hpp`)
- `using HandlerPtr = ICommandHandler*`.
- `void subscribe(HandlerPtr)` / `void unsubscribe(HandlerPtr)`.
- `void publish(const CommandPtr&)` — immediate main-thread dispatch.
- `void queue(const CommandPtr&)` — thread-safe enqueue.
- `void processQueued()` — drain queued commands in FIFO order.
