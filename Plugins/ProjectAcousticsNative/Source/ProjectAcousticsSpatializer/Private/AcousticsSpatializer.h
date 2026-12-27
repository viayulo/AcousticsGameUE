// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
#pragma once

#include "ProjectAcousticsSpatializer.h"
#include "HrtfApi.h"
#include "DSP/MultichannelBuffer.h"
#include "AudioDevice.h"
#include <atomic>

DECLARE_LOG_CATEGORY_EXTERN(LogProjectAcousticsSpatializer, Log, All);

// update loading path when more platforms are supported
constexpr auto c_HrtfDspThirdPartyPath = TEXT("Source/ThirdParty/Win64/Release/HrtfDsp.dll");

constexpr auto c_DistanceUnitsUnrealToHrtf = 100.0f;
inline float UnrealToHrtfDistance(float unrealUnits)
{
    return unrealUnits / c_DistanceUnitsUnrealToHrtf;
}

// UE's listener-relative EmitterPosition has axes (up, right, back).
// HrtfDsp expects (right, up, back) and takes the distance separately.
inline VectorF EmitterDirectionToHrtf(const FVector& Direction)
{
    return VectorF(Direction.Y, Direction.X, Direction.Z);
}

class FAcousticsSpatializer : public IAudioSpatialization
{
public:
    virtual void Initialize(const FAudioPluginInitializationParams InitializationParams) override;
    virtual void Shutdown() override;
    virtual bool IsSpatializationEffectInitialized() const override;
    virtual void OnInitSource(
        const uint32 SourceId, const FName& AudioComponentUserId,
        USpatializationPluginSourceSettingsBase* InSettings) override;
    virtual void OnReleaseSource(const uint32 SourceId) override;
    virtual void
        ProcessAudio(const FAudioPluginSourceInputData& InputData, FAudioPluginSourceOutputData& OutputData) override;
    virtual void OnAllSourcesProcessed() override;
    // Valid until the next mixer block. Each block can only be consumed once.
    TArrayView<const float> ConsumeHrtfOutput();

private:
    Audio::FAlignedFloatBuffer m_HrtfOutputBuffer;
    uint32_t m_HrtfOutputBufferLength = 0;
    Audio::FMultichannelBuffer m_SampleBuffers;
    TArray<HrtfInputBuffer> m_HrtfInputBuffers;
    uint32_t m_HrtfFrameCount = 0;
    uint32_t m_MaxSources = 0;

    bool m_Initialized = false;
    // ProcessAudio can be called by several source workers in parallel.
    std::atomic<bool> m_NeedsProcessing{false};
    bool m_NeedsRendering = false;

    ObjectHandle m_HrtfEngine = nullptr;
};

