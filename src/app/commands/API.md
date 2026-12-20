# `src/app/commands/` API

| Type | Contract |
|---|---|
| `CommandRouter` | `explicit CommandRouter(EventManager*)`; `void onCommand(const CommandPtr&)` maps a command to its event and queues it for subscribed `IEventHandler`s; maps `SubmitAnimationCommand` to `AnimationCommandSubmittedEvent` carrying the serializable `AnimationCommand`. |
| `GraphicsSettingsCommand` | `explicit GraphicsSettingsCommand(GraphicsQuality)`; `void execute(Settings&) const` applies the preset. |
