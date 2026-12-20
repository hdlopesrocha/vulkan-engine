# `src/app/commands/` API

| Type | Contract |
|---|---|
| `CommandRouter` | `explicit CommandRouter(EventManager*)`; `void onCommand(const CommandPtr&)` maps a command to its event and queues it for subscribed `IEventHandler`s; maps `SubmitAnimationCommand` to `AnimationCommandSubmittedEvent` carrying the serializable `AnimationCommand`. |
| `GraphicsSettingsCommand` | `explicit GraphicsSettingsCommand(GraphicsQuality)`; `void execute(Settings&) const` applies the preset. Maximum enables render ray-march techniques but leaves `Settings::dropletsEnabled=false`; main-scene smoke/bullet defaults are also disabled and owned by Animation Studio `effects.*` tracks. |
