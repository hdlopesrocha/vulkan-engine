#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationClock.hpp"
#include "src/core/animation/AnimationCommand.hpp"
#include "src/core/animation/AnimationExportResumeInfo.hpp"
#include "src/core/animation/AnimationRecordingMode.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/animation/AnimationStudioDiagnostics.hpp"
#include "src/core/animation/AnimationValue.hpp"

// Narrow interface between the Animation Studio widget (UI layer) and the
// application controller (app layer). The UI depends only on core animation
// types; the app implements this interface without the UI including app
// headers.
class AnimationStudioUiHost {
public:
    virtual ~AnimationStudioUiHost() = default;

    virtual AnimationProject& project() = 0;
    virtual const AnimationProject& project() const = 0;
    virtual AnimationClock& clock() = 0;
    virtual const AnimationClock& clock() const = 0;
    virtual AnimationPropertyRegistry& registry() = 0;
    virtual const AnimationPropertyRegistry& registry() const = 0;
    virtual void refreshPropertyRegistryIfNeeded() = 0;

    virtual bool playing() const = 0;
    virtual bool previewEnabled() const = 0;
    virtual void play() = 0;
    virtual void pause() = 0;
    virtual void stop() = 0;
    virtual void stepFrame(int delta) = 0;
    virtual void goToFirstFrame() = 0;
    virtual void goToLastFrame() = 0;
    virtual void setCurrentFrame(int64_t frame) = 0;
    virtual void setLooping(bool looping) = 0;
    virtual void setPreviewEnabled(bool enabled) = 0;
    virtual void configureClockForActiveSequence() = 0;

    virtual bool saveProject(const std::string& path, std::string* error) = 0;
    virtual bool loadProject(const std::string& path, std::string* error) = 0;
    virtual void newProject() = 0;
    virtual bool validateProject(std::string* error = nullptr,
                                 std::vector<std::string>* warnings = nullptr) const = 0;
    virtual bool rebuildFromRecipe(std::string* error = nullptr) = 0;
    virtual bool exportPortableProject(const std::string& directory,
                                       std::string* error = nullptr) = 0;
    virtual bool submitAnimationCommand(AnimationCommand command,
                                        std::string* error = nullptr) = 0;
    virtual bool executeAnimationCommand(AnimationCommand command,
                                         std::string* error = nullptr) = 0;
    virtual bool seekToFrameDeterministic(int64_t frame,
                                          std::string* error = nullptr) = 0;
    virtual bool undoRuntimeCommand(std::string* error = nullptr) = 0;
    virtual bool redoRuntimeCommand(std::string* error = nullptr) = 0;
    virtual std::string runtimeStatus() const = 0;
    virtual void setRecordingMode(AnimationRecordingMode mode) = 0;
    virtual AnimationRecordingMode recordingMode() const = 0;
    virtual bool renderCurrentFrame() = 0;
    virtual bool renderFrameRange(int startFrame, int endFrame) = 0;
    virtual bool currentPropertyValue(const std::string& propertyId,
                                      AnimationValue& out) const = 0;
    virtual int keyCurrentProperty(const std::string& propertyId, int64_t frame) = 0;
    virtual bool importAudioFile(const std::string& path, std::string* error) = 0;

    virtual bool startRender() = 0;
    virtual bool startRenderSequence(int sequenceIndex, bool forceMp4 = true) = 0;
    virtual bool startRenderAllSequences(bool forceMp4 = true) = 0;
    virtual void cancelRender() = 0;
    virtual bool startEncodeCompletedSequence() = 0;
    virtual AnimationExportResumeInfo exportResumeInfo() = 0;
    virtual bool startResumeExport(std::string* error = nullptr) = 0;
    virtual bool startRestartExport(std::string* error = nullptr) = 0;
    virtual bool addBulletAnimationSequence(std::string* error = nullptr) = 0;
    virtual bool addParticlePhysicsSequence(std::string* error = nullptr) = 0;
    virtual bool addWallDestructionSequence(std::string* error = nullptr) = 0;
    virtual bool addRealBrickWallDestructionSequence(std::string* error = nullptr) = 0;
    virtual AnimationStudioDiagnostics diagnostics() const = 0;
    virtual const std::string& statusMessage() const = 0;
    virtual const std::string& lastErrorMessage() const = 0;
    virtual bool ffmpegAvailable() const = 0;

    // Camera information needed by the widget for camera presets and the
    // projected spline path overlay (no MyApp/Camera back-pointer).
    virtual bool animationCameraPose(glm::vec3& position, glm::quat& orientation) const = 0;
    virtual bool animationCameraViewProjection(glm::mat4& viewProjection) const = 0;
};
