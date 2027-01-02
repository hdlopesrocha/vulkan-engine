#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "src/core/character/AnatomicalLayer.hpp"

// Runtime diagnostics reported by the character controller and editor panel.
// Values are measured CPU/upload counters, never fabricated GPU timings.
struct CharacterDiagnostics {
    uint32_t characterCount = 0;
    uint32_t regionCount = 0;
    uint32_t visibleRegionCount = 0;
    uint32_t boneCount = 0;
    uint32_t uniqueTemplateCount = 0;
    uint32_t regionInstanceCount = 0;
    double templateReuseRatio = 0.0;
    uint32_t dynamicBodyCount = 0;
    uint32_t dynamicCapsuleCount = 0;
    uint32_t dynamicEllipsoidCount = 0;
    uint32_t dynamicRoundedBoxCount = 0;
    uint32_t dynamicCurvedPlateCount = 0;
    uint32_t dynamicBodyCapacity = 0;
    uint32_t gpuUploadBytes = 0;
    float lastPoseUpdateMs = 0.0f;
    float accumulatedPoseUpdateMs = 0.0f;
    uint64_t poseUpdateCount = 0;
    uint32_t ignoredPropertyCount = 0;
    float sceneTimeSeconds = 0.0f;
    bool configured = false;

    // Multilayer anatomy / incremental rebuild diagnostics.
    uint32_t anatomyPrimitiveCount = 0;
    uint32_t visibleAnatomyPrimitiveCount = 0;
    std::array<uint32_t, kAnatomicalLayerCount> anatomyLayerCounts{};
    uint32_t muscleCount = 0;
    uint32_t tendonCount = 0;
    uint32_t fasciaCount = 0;
    uint32_t landmarkCount = 0;
    uint64_t deformerVersion = 0;
    uint64_t deformerUpdateCount = 0;
    uint64_t deformerTotalRegionRebuilds = 0;
    uint32_t lastRebuiltRegionCount = 0;
    uint32_t currentVisualizationMode = 0;
    uint64_t activeLayerMask = 0;
    // Biomechanics diagnostics.
    float lastDeformerUpdateMs = 0.0f;
    float lastRegionBuildMs = 0.0f;
    float lastModelBuildMs = 0.0f;
    float lastGpuPackMs = 0.0f;
    float lastIntersectionAnalysisMs = 0.0f;
    uint64_t fullUnitaryRebuilds = 0;
    uint64_t partialPoseRebuilds = 0;
    uint32_t automaticActivationCount = 0;
    uint32_t intersectionIssueCount = 0;
    uint32_t intersectionMaxPenetrationMm = 0;
    uint32_t lastPoseCorrectionCount = 0;

    // Procedural locomotion runtime diagnostics.
    bool locomotionEnabled = false;
    uint32_t locomotionMode = 0;
    uint32_t locomotionStepCount = 0;
    float locomotionSpeed = 0.0f;
    float locomotionGaitPhase = 0.0f;
    float locomotionBalanceMargin = 0.0f;
    float locomotionLeftPenetration = 0.0f;
    float locomotionRightPenetration = 0.0f;
    float locomotionLeftIkResidual = 0.0f;
    float locomotionRightIkResidual = 0.0f;

    // Human-environment interaction runtime diagnostics.
    uint32_t interactionAction = 0;
    uint32_t interactionHeldObjectId = 0;
    uint32_t interactionTargetObjectId = 0;
    uint32_t interactionContactCount = 0;
    uint32_t interactionIntentionalContactCount = 0;
    uint32_t interactionFingerContactCount = 0;
    uint32_t interactionEnvironmentalContactCount = 0;
    uint32_t interactionObjectCount = 0;
    uint32_t interactionEnvironmentObjectCount = 0;
    bool interactionGraspStable = false;
    bool interactionFallbackUsed = false;
    bool interactionTargetConflict = false;
    float interactionLoadKg = 0.0f;
    float interactionBalanceMargin = 0.0f;
    float interactionMaxFingerPenetration = 0.0f;
    float interactionMaxHandPenetration = 0.0f;
    float interactionMaxObjectPenetration = 0.0f;
    float interactionGripForceN = 0.0f;
    float interactionGripStability = 0.0f;

    // Multi-character social interaction diagnostics.
    bool socialEnabled = false;
    uint32_t socialParticipantCount = 0;
    uint32_t socialActiveContactCount = 0;
    float socialMaxHandPenetration = 0.0f;
    float socialMaxBodyOverlap = 0.0f;
    float socialMinPersonalSpace = 0.0f;
    uint32_t socialActiveGazeCount = 0;
    uint32_t socialEventCount = 0;
    uint32_t socialPhase = 0;
    uint32_t socialExpression = 0;
    uint32_t socialGesture = 0;
    uint32_t socialAttentionTarget = 0;
    bool socialEyeContact = false;
    float socialPersonalSpaceDistance = 0.0f;

    // Voice, speech, lip-synchronization and conversation diagnostics.
    bool speechEnabled = false;
    uint32_t speechParticipantCount = 0;
    uint32_t speechSpeakingCount = 0;
    uint32_t speechListeningCount = 0;
    uint32_t speechActiveSpeakerId = 0;
    uint64_t speechActiveUtteranceId = 0;
    uint32_t speechPhoneme = 0;
    uint32_t speechViseme = 0;
    uint32_t speechExpression = 0;
    uint32_t speechPlaybackState = 0;
    uint32_t speechAlignmentSource = 0;
    float speechAlignmentConfidence = 0.0f;
    float speechBreath = 0.0f;
    uint32_t speechVocalization = 0;
    float speechVocalizationBlend = 0.0f;
    float speechSynthesisLatencyMs = 0.0f;
    float speechPlaybackLatencyMs = 0.0f;
    uint64_t speechCacheHits = 0;
    uint64_t speechCacheMisses = 0;
    uint32_t speechPendingSynthesis = 0;
    uint32_t speechInterruptions = 0;
    uint32_t speechBackchannels = 0;
    uint32_t speechVocalizations = 0;
    uint32_t speechEvents = 0;
    float speechLipContact = 0.0f;
    float speechTongueHeight = 0.0f;
    float speechTongueTip = 0.0f;
    float speechTongueExtension = 0.0f;
    bool speechMicrophoneEnabled = false;
    bool speechMicrophoneCapturing = false;
    bool speechInputListening = false;
    uint32_t speechRecognitionPartials = 0;
    uint32_t speechRecognitionFinals = 0;

    // Combined-field composition and spatial acceleration diagnostics
    // (measured on the CPU mirror of the exact GPU BVH/evaluator).
    uint32_t surfaceGroupCount = 0;
    uint32_t activeSdfDomainCount = 0;
    uint32_t dynamicSweptTubeCount = 0;
    uint32_t characterSdfWordCount = 0;
    uint32_t characterSdfBvhNodeCount = 0;
    uint32_t characterSdfGroupNodeCount = 0;
    float candidatePrimitiveAverage = 0.0f;
    float bvhTraversalAverage = 0.0f;
    float normalEvaluationMs = 0.0f;
    float sdfQueryAverageMs = 0.0f;

    // Task 05 compact hair system diagnostics (measured CPU generation/upload
    // counters; strand/BVH word counts are exact for the published block).
    uint32_t hairStrandCount = 0;
    uint32_t hairCandidateCount = 0;
    uint32_t hairRejectedCount = 0;
    uint32_t hairWordCount = 0;
    uint32_t hairBytes = 0;
    uint32_t hairBvhNodeCount = 0;
    uint32_t hairPeakCapacityStrands = 0;
    float lastHairBuildMs = 0.0f;
    uint32_t hairIncrementalUpdateCount = 0;
};
