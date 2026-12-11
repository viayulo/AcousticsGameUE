// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
#pragma once

#include "ProjectAcousticsSpatializer.h"
#ifndef ACOUSTICS_USE_STEAM_AUDIO
#define ACOUSTICS_USE_STEAM_AUDIO PLATFORM_ANDROID
#endif
#if ACOUSTICS_USE_STEAM_AUDIO
#include "phonon.h"
#else
#include "HrtfApi.h"
#endif
#include "DSP/MultichannelBuffer.h"
#include "AudioDevice.h"

DECLARE_LOG_CATEGORY_EXTERN(LogProjectAcousticsSpatializer, Log, All);

// update loading path when more platforms are supported
constexpr auto c_HrtfDspThirdPartyPath = TEXT("Source/ThirdParty/Win64/Release/HrtfDsp.dll");
constexpr auto c_SteamAudioThirdPartyPath = TEXT("Source/ThirdParty/Win64/SteamAudio/phonon.dll");

constexpr auto c_DistanceUnitsUnrealToHrtf = 100.0f;
inline float UnrealToHrtfDistance(float unrealUnits)
{
    return unrealUnits / c_DistanceUnitsUnrealToHrtf;
}

constexpr auto c_UnrealUnitsToMeters = 0.01f;
// Function which maps unreal coordinates to MS HRTF coordinates
inline FVector UnrealToHrtfCoordinates(const FVector& Input, float InDistance)
{
    return { c_UnrealUnitsToMeters * Input.Y * InDistance, c_UnrealUnitsToMeters * Input.X * InDistance, -c_UnrealUnitsToMeters * Input.Z * InDistance };
}

class FAcousticsSpatializer : public IAudioSpatialization
{
public:
    virtual ~FAcousticsSpatializer() override;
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
    bool GetNeedsRendering();
    void SetNeedsRendering(bool needsRendering);
    Audio::FAlignedFloatBuffer GetHrtfOutputBuffer();
    uint32_t GetHrtfOutputBufferLength();

private:
    Audio::FAlignedFloatBuffer m_HrtfOutputBuffer;
    uint32_t m_HrtfOutputBufferLength = 0;
    Audio::FMultichannelBuffer m_SampleBuffers;
    uint32_t m_HrtfFrameCount = 0;
    uint32_t m_MaxSources = 0;

    bool m_Initialized = false;
    bool m_NeedsProcessing = false;
    bool m_NeedsRendering = false;

#if ACOUSTICS_USE_STEAM_AUDIO
    struct FSteamAudioSourceState
    {
        IPLBinauralEffect BinauralEffect = nullptr;
        IPLPanningEffect PanningEffect = nullptr;
        IPLVector3 Direction = { 0.0f, 0.0f, -1.0f };
        bool bAcquired = false;
        bool bHasInput = false;
        bool bHasTail = false;
    };

    IPLContext m_SteamAudioContext = nullptr;
    IPLHRTF m_SteamAudioHrtf = nullptr;
    IPLAudioSettings m_SteamAudioSettings = {};
    IPLAudioBuffer m_SourceOutBuffer = {};
    IPLAudioBuffer m_MixOutBuffer = {};
    TArray<FSteamAudioSourceState> m_SteamAudioSources;
    bool m_UseBinaural = true;
    IPLHRTFInterpolation m_HrtfInterpolation = IPL_HRTFINTERPOLATION_BILINEAR;
#else
    TArray<HrtfInputBuffer> m_HrtfInputBuffers;
    ObjectHandle m_HrtfEngine = nullptr;
#endif
};

