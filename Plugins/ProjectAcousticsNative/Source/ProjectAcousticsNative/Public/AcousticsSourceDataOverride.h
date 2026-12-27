// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#pragma once

#include "IAudioExtensionPlugin.h"
#include "AudioDevice.h"
#include "IAcoustics.h"
#include "AcousticsSpatialReverb.h"
#include "AcousticsSourceDataOverrideSourceSettings.h"
#include "AcousticsSourceDataOverrideSettings.h"
#include "Misc/EngineVersionComparison.h"

class FAcousticsSourceDataOverride : public IAudioSourceDataOverride
{
public:
    explicit FAcousticsSourceDataOverride(Audio::FDeviceId DeviceId);

    // SourceDataOverride overrides
    virtual void Initialize(const FAudioPluginInitializationParams InitializationParams);
    virtual void OnInitSource(
        const uint32 SourceId, const FName& AudioComponentUserId,
        USourceDataOverridePluginSourceSettingsBase* InSettings);
    virtual void OnReleaseSource(const uint32 SourceId);
    virtual void GetSourceDataOverrides(
        const uint32 SourceId, const FTransform& InListenerTransform, FWaveInstance* InOutWaveInstance);
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 1, 0)
    virtual void OnAllSourcesProcessed();
#endif

    // Spatial reverb accessors
    FSharedISourceBufferListenerPtr GetSourceBufferListener() const;
    void GetSpatialReverbOutputChannelDirections(TArray<FVector>& directions, uint32* numOutputChannels);
    bool CopySpatialReverbOutputBuffer(uint32 outputChannelIndex, TArrayView<float> outputBuffer);
    EAcousticsReverbType GetReverbType()
    {
        return m_ReverbType;
    };
    bool IsSpatialReverbInitialized()
    {
        return m_ReverbType == EAcousticsReverbType::SpatialReverb && m_SpatialReverb.IsValid() &&
               m_IsSpatialReverbInitialized;
    }

private:
    // Mixer voice indices are per device, while the acoustic query and debug caches are shared.
    const Audio::FDeviceId m_DeviceId;
    uint64 GetSourceObjectId(uint32 SourceId) const
    {
        return (uint64(m_DeviceId) << 32) | SourceId;
    }

    void
    ApplyAcousticsDesignParamsOverrides(UWorld* world, FVector listenerLocation, FAcousticsDesignParams& designParams);
    void ProcessReverb(
        const uint32 SourceId, const bool enablePortaling, const FVector& listenerLocation,
        const float occlusionDbDesigned, const float occlusionDbActual, const AcousticsObjectParams& objectParams,
        FWaveInstance* InOutWaveInstance);
    inline FName GetSourceName(const uint32 SourceId)
    {
        return FName(FString::Printf(TEXT("Source_%s"), *LexToString(SourceId)));
    }

private:
    // Holds the last successful query for each source. This is in case a query fails, we can instead use
    // the last successful query.
    // Key is the sourceID, value is the last successful query result
    TMap<uint64_t, AcousticsObjectParams> m_LastSuccessfulQueryMap;

    IAcoustics* m_Acoustics;

    // Reverb buses
    FSoundSubmixSendInfo m_ShortIndoorSubmixSend;
    FSoundSubmixSendInfo m_MediumIndoorSubmixSend;
    FSoundSubmixSendInfo m_LongIndoorSubmixSend;

    FSoundSubmixSendInfo m_ShortOutdoorSubmixSend;
    FSoundSubmixSendInfo m_MediumOutdoorSubmixSend;
    FSoundSubmixSendInfo m_LongOutdoorSubmixSend;

    // Source settings for all possible sources
    TArray<TWeakObjectPtr<UAcousticsSourceDataOverrideSourceSettings>> m_SourceSettings;

    // Whether or not stereo convolution reverb was successfully loaded
    bool m_IsStereoReverbInitialized = false;

    // Whether or not spatial reverb was successfully loaded
    bool m_IsSpatialReverbInitialized = false;

    // Arrays for calculating per-source reverb weights
    TArray<float> m_ReverbBusWeights = {0.0, 0.0, 0.0};
    TArray<float> m_ReverbBusDecayTimes = {0.0, 0.0, 0.0};

    // Which type of reverb we're using
    EAcousticsReverbType m_ReverbType = c_DefaultAcousticsReverbType;

    TSharedPtr<FAcousticsSpatialReverb> m_SpatialReverb;
    TSharedPtr<class FAcousticsSourceBufferListener> m_SourceBufferListener;
};
