# `src/core/events/` API

Input and event layer: the event base/manager, per-controller page trees, keyboard/mouse/gamepad/Wiimote publishers and the concrete event payloads consumed by the application and editor.

## Classes

### `Event` (`Event.hpp`)

Base class for all events; users can derive their own event types.
- `Event() = default` / `virtual ~Event() = default` — trivial construction and polymorphic destruction.

### `IEventHandler` (`IEventHandler.hpp`)

Interface for event handlers registered with `EventManager`.
- `using EventPtr = std::shared_ptr<Event>` — shared event handle.
- `virtual ~IEventHandler() = default` — polymorphic destruction.
- `virtual void onEvent(const EventPtr& event) = 0` — called on publish; implementations should be quick and defer heavy work.

### `EventManager` (`EventManager.hpp`)

Handler registry and event queue; events can be published immediately or queued for later processing.
- `using EventPtr = std::shared_ptr<Event>` — shared event handle.
- `using HandlerPtr = IEventHandler*` — non-owning handler pointer; the caller manages lifetime.
- `EventManager() = default` / `~EventManager()` — construction/destruction.
- `void subscribe(HandlerPtr handler)` — registers a handler; duplicate registrations are ignored.
- `void unsubscribe(HandlerPtr handler)` — removes a registration; safe when never subscribed, but the caller must stop publishing before destroying the handler.
- `void publish(const EventPtr& event)` — publishes immediately to all subscribed handlers.
- `void queue(const EventPtr& event)` — queues an event for `processQueued()`.
- `void processQueued()` — processes queued events in FIFO order.

### `ControllerContext` (`ControllerContext.hpp`)

Holds the two-level page tree for one controller and tracks the active page and subpage; all controller publishers reuse it.
- `explicit ControllerContext()` — builds the default page tree.
- `void buildDefaultTree()` — rebuilds the Camera, Brush and Light categories with their subpages and resets the active path.
- `void nextPage()` / `void prevPage()` — cycles the active category page.
- `void nextSubpage()` / `void prevSubpage()` — cycles the subpages of the active page.
- `void selectControl(PageControl ctrl)` — selects the subpage exposing `ctrl` on the active page.
- `void selectPage(PageCategory cat, PageControl ctrl = PageControl::TRANSLATE)` — switches to the page with `cat`, then selects `ctrl`.
- `const ControllerPage* activePage() const` / `const ControllerPage* activeSubpage() const` — active path nodes.
- `PageCategory activeCategory() const` / `PageControl activeControl() const` — active category and control.
- `bool isNoPropagate() const` — true when the active subpage must not emit application events.
- `std::string activePageName() const` / `std::string activeSubpageName() const` — display names of the active path.

### `ControllerManager` (`ControllerManager.hpp`)

Owns the keyboard/mouse/gamepad/Wiimote contexts, the shared tunables and can switch all four contexts together.
- `ControllerManager()` — builds all four default page trees and points the mouse at `Camera > Translate`.
- `ControllerParameters parameters` — owned speed/tunable parameters shared across controllers.
- `ControllerContext keyboardContext`, `mouseContext`, `gamepadContext`, `wiimoteContext` — one independent page tree per controller.
- `ControllerParameters* getParameters()` — pointer to the shared parameters.
- `void switchAllContexts(PageCategory cat, PageControl ctrl)` — switches all four contexts to the given page and control.
- `void switchAllToBrush(PageControl ctrl)` — switches all four contexts to the Brush page with the given subpage control.

### `KeyboardPublisher` (`KeyboardPublisher.hpp`)

Polls GLFW key state each frame and publishes camera, fullscreen, close and brush events.
- `KeyboardPublisher() = default` — construction.
- `void update(GLFWwindow* window, EventManager* em, const Camera& cam, float deltaTime, ControllerManager* controllerManager, Brush3dManager* brushManager, bool flipRotation)` — inspects key state and publishes zero or more events; `cam` supplies forward/right/up axes.

### `MousePublisher` (`MousePublisher.hpp`)

Chains the GLFW scroll callback and maps drag/scroll to camera actions according to the mouse page; suppresses camera events while ImGui captures the mouse.
- `MousePublisher() = default` — construction.
- `void attachWindow(GLFWwindow* window)` — wires the GLFW window and starts tracking the cursor.
- `void update(EventManager* em, const Camera& cam, ControllerManager* cm, Brush3dManager* brushManager, bool imguiWantsMouse)` — publishes mouse-driven events; `imguiWantsMouse` suppresses camera events.

### `GamepadPublisher` (`GamepadPublisher.hpp`)

Polls the first GLFW joystick with a deadzone, caches buttons and applies stick/button actions through `ControllerManager`.
- `GamepadPublisher() = default` — construction.
- `void update(EventManager* em, const Camera& cam, float deltaTime, ControllerManager* controllerManager, Brush3dManager* brushManager, bool flipRotation)` — polls and publishes gamepad actions.
- `bool isConnected() const` — joystick availability.
- `void pollLeftStick()` — refreshes the cached left-stick values.
- `float getLeftStickX() const` / `float getLeftStickY() const` — cached stick axes.
- `bool aButtonPressed()` / `bool bButtonPressed()` / `bool startButtonPressed()` — cached button states.

### `NunchukPublisher` (`NunchukPublisher.hpp`)

Publishes the full state of a Wiimote and any attached Nunchuk through wiiuse, with background auto-connect and reconnect.
- `NunchukPublisher()` / `~NunchukPublisher()` — construction; the destructor calls `disconnect()` and joins the connect thread.
- `void connect()` — starts the background auto-connect loop.
- `void disconnect()` — stops the loop and disconnects.
- `void update()` — polls the Wiimote and refreshes the published state each frame.
- `void applyControls(EventManager* em, const Camera& cam, float deltaTime, ControllerManager* cm, Brush3dManager* brushManager, const Octree* octree = nullptr)` — maps D-PAD/Nunchuk inputs to controller actions; call after `update()`.
- `WiimoteState getState() const` — thread-safe snapshot of the full sensor state.
- `bool isAutoConnecting() const` / `bool isConnected() const` — connection state.
- `bool homeButtonPressed()` — rising edge of the Wiimote Home button.
- `bool cButtonPressed()` / `bool zButtonPressed()` — rising edge of the Nunchuk C/Z buttons.

### `RadialMenuHandler` (`RadialMenuHandler.hpp`)

Controller-agnostic radial-menu driver: toggle detection, input routing and ring interaction for keyboard, gamepad, nunchuk and mouse.
- `RadialMenuHandler(GLFWwindow* window, EventManager* eventManager, RadialMenu* radialMenu, NunchukPublisher* nunchuk, GamepadPublisher* gamepad, ControllerManager* controllerManager, Brush3dManager* brushManager, TextureArrayManager* textureArrayManager, lighting::DirectionalLight* light)` — binds the menu and input sources.
- `void setLight(lighting::DirectionalLight* light)` — rebinds the Light page to the active scene's primary directional light (null when the scene has none).
- `bool update(uint32_t loadedTextureLayers)` — processes the toggle and input for the frame; returns true while the menu is visible (callers should suppress normal input).
- `void setupPages()` — builds and sets the page tree on the radial menu.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `ControllerPage` | `ControllerPage.hpp` | `std::string name`; `PageCategory category`; `PageControl control`; `bool propagate`; `std::vector<std::shared_ptr<ControllerPage>> children`; `addChild(name, ctrl, propagate = true)`; `childCount()`; `child(i)` | One node of the two-level page tree; subpages inherit the parent category. |
| `ControllerParameters` | `ControllerParameters.hpp` | `float cameraMoveSpeed = 8.0f`, `cameraAngularSpeedDeg = 90.0f`, `wiimoteRotSpeed = 90.0f`; `BrushApplyMode keyboardBrushMode`, `mouseBrushMode`, `gamepadBrushMode`, `wiimoteBrushMode` (all `Drag`) | Shared numeric tunables and per-controller brush apply modes. |
| `ControllerAction` | `ControllerAction.hpp` | `glm::vec3 translate`, `rotateDeg`, `scaleDelta`; `int textureDelta`, `attributeDelta`; `float deltaTime`, `timeSeconds`, `intensity` | Controller-agnostic deltas applied by `applyControllerAction()`. |
| `WiimoteState` | `WiimoteState.hpp` | Connection/LEDs/battery, buttons, accelerometer/derived orientation, IR camera, expansion and Nunchuk joystick/buttons/acceleration, MotionPlus gyro rates | Full Wiimote + expansion snapshot for the UI. |
| `PageCategory` | `PageCategory.hpp` | `CAMERA`, `BRUSH`, `LIGHT` | Top-level control category; decides camera vs brush vs light targeting. |
| `PageControl` | `PageControl.hpp` | `TRANSLATE`, `ROTATE`, `SCALE`, `TEXTURE`, `ATTRIBUTE`, `AIM`, `COLOR`, `CONTROL`, `UI`, `AZIMUTH`, `ELEVATION` | Sub-control selected inside a category; `UI` is non-propagating. |
| `BrushApplyMode` | `BrushApplyMode.hpp` | `Click`, `Drag` (`uint8_t`) | Click is edge-triggered; Drag applies every frame while held. |
| `RadialMenuHandler::LabelRingKind` | `RadialMenuHandler.hpp` | `CONTROL`, `PAINT`, `DRAG`, `HSV`, `SHAPE` | Which label ring is currently displayed. |

### Event payloads

All derive from `Event` and are declared in their own headers.

| Type | Constructor | Payload | Notes |
|---|---|---|---|
| `TranslateCameraEvent` | default; `(const glm::vec3& d)`; `(float x, float y, float z)` | `glm::vec3 delta` | Translates the camera by a delta. |
| `RotateCameraEvent` | default; `(float yawDeg, float pitchDeg, float rollDeg)` | `float yaw`, `pitch`, `roll` (degrees) | Euler camera rotation. |
| `CameraMovedEvent` | default; `explicit (const glm::vec3& p)` | `glm::vec3 position` | Published after every camera-moving path; rotation-only changes do not publish it. |
| `ApplyBrushToSceneEvent` | default | none | Requests applying the current brush to the main scene octree. |
| `SetBrushControlEvent` | `explicit (BrushControlMode mode_)` | `BrushControlMode mode` | Sets the active brush control mode across all contexts. |
| `SetBrushDragModeEvent` | `explicit (BrushDragMode mode_)` | `BrushDragMode mode` | Sets the brush drag mode. |
| `SetBrushHSVEvent` | `(const std::string& component_, float value_)` | `std::string component` (`"Hue"`, `"Saturation"`, `"Value"`); `float value` | Edits the selected brush HSV component. |
| `SetBrushPaintModeEvent` | `explicit (BrushPaintMode mode_)` | `BrushPaintMode mode` | Sets the brush paint mode. |
| `SetBrushSdfTypeEvent` | `explicit (int sdfType_)` | `int sdfType` | Sets the selected brush's SDF type index. |
| `SetBrushTextureEvent` | `explicit (int index_)` | `int index` | Sets the selected brush's material/texture index. |
| `SetGraphicsQualityEvent` | `explicit (GraphicsQuality quality_)` | `GraphicsQuality quality` | Queued by the quality buttons; `MyApp` runs a `GraphicsSettingsCommand`. |
| `SetLightEvent` | `(const std::string& component_, float value_)` | `std::string component` (`"Azimuth"`, `"Elevation"`); `float value` | Edits the light angle. |
| `SetPageEvent` | `(PageCategory category_, PageControl control_, BrushControlMode brushMode_ = BrushControlMode::TRANSLATE)` | `PageCategory category`; `PageControl control`; `BrushControlMode brushMode` | Switches controller pages. |
| `CloseWindowEvent` | default | none | Requests app/window close. |
| `ToggleFullscreenEvent` | default | none | Requests a fullscreen toggle. |

## Free functions

- `bool applyControllerAction(const ControllerContext& ctx, EventManager* em, Brush3dManager* brush, const ControllerAction& a)` — routes deltas to the camera or selected brush according to the active page; returns true if the brush was modified and does nothing on a non-propagating UI page.

## Contracts

- `EventManager::publish()` is effectively main-thread only; its dispatch scratch vector is reused and is not safe against concurrent publishers. Handlers are non-owning, so unsubscribing before destruction is the caller's responsibility.
- Publishers own no scene state: they map raw input to `ControllerAction` and let `applyControllerAction()` decide between camera and brush. The UI subpage sets `propagate = false`, which is how raw input reaches ImGui untouched.
- `NunchukPublisher` is compiled against the vendored `third_party/wiiuse`; `RadialMenuHandler` pairs with `src/ui/widgets/RadialMenu` for presentation.
- `ControllerContext::buildDefaultTree()` creates Camera (Translate, UI), Brush (Control, Texture, Attributes, Color) and Light (Azimuth, Elevation) pages.
