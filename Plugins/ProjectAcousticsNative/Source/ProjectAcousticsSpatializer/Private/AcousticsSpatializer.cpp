// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "AcousticsSpatializer.h"
#include "AcousticsSpatializerSettings.h"
#include "Runtime/Launch/Resources/Version.h"
#include "DSP/DeinterleaveView.h"
#include "DSP/FloatArrayMath.h"
#include "Interfaces/IPluginManager.h"
#include <cassert>
#include <stdexcept>

DEFINE_LOG_CATEGORY(LogProjectAcousticsSpatializer);

#define LOCTEXT_NAMESPACE "FAcousticsSpatializer"

static int32 s_AcousticsSpatializerQualityOverrideCVar = 0;
FAutoConsoleVariableRef CVarAcousticsSpatializerQualityOverride(
    TEXT("PA.SpatializerQuality"),
    s_AcousticsSpatializerQualityOverrideCVar,
    TEXT("Override the quality of FLEX sound sources. Will not increase quality levels. The quality used will be min of the quality in the PA Spatializer source settings and this override.\n")
    TEXT("0: Quality is not overridden, 1: Stereo Panning, 2: Good Quality, 3: High Quality"),
    ECVF_Default);

TAudioSpatializationPtr FSpatializationPluginFactory::CreateNewSpatializationPlugin(FAudioDevice* OwningDevice)
{
    FAcousticsSpatializerModule* Module = &FModuleManager::GetModuleChecked<FAcousticsSpatializerModule>("ProjectAcousticsSpatializer");
    if (Module != nullptr)
    {
        Module->RegisterAudioDevice(OwningDevice);
    }

    return TAudioSpatializationPtr(new FAcousticsSpatializer());
}

FAcousticsSpatializer::~FAcousticsSpatializer()
{
    Shutdown();
}

void FAcousticsSpatializer::Initialize(const FAudioPluginInitializationParams InitializationParams)
{
    // Check # output channels. Unreal passes in 0 when specifying default
    if (!(InitializationParams.NumOutputChannels == 0 || InitializationParams.NumOutputChannels == 2))
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin only supports stereo output!"));
        return;
    }
#if ACOUSTICS_USE_STEAM_AUDIO
    if (InitializationParams.SampleRate <= 0)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin requires a positive sample rate!"));
        return;
    }
#else
    if (InitializationParams.SampleRate != 48000)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin only supports 48kHz output!"));
        return;
    }
#endif
    // support multiple buffer lengths
    if (InitializationParams.BufferLength < 256)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin does not support buffer sizes of less than 256"));
        return;
    }

    // support variable buffer lengths
    m_HrtfFrameCount = InitializationParams.BufferLength;

#if ACOUSTICS_USE_STEAM_AUDIO
    // Map Project Acoustics spatializer quality settings to Steam Audio binaural/panning modes
    switch (GetDefault<UAcousticsSpatializerSettings>()->FlexEngineType)
    {
        case EFlexEngineType::HIGH_QUALITY:
            m_UseBinaural = true;
            m_HrtfInterpolation = IPL_HRTFINTERPOLATION_BILINEAR;
            break;
        case EFlexEngineType::LOW_QUALITY:
            m_UseBinaural = true;
            m_HrtfInterpolation = IPL_HRTFINTERPOLATION_NEAREST;
            break;
        case EFlexEngineType::STEREO_PANNING:
            m_UseBinaural = false;
            m_HrtfInterpolation = IPL_HRTFINTERPOLATION_NEAREST;
            break;
        default:
            UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin set to invalid engine type!"));
            return;
    }

    if (s_AcousticsSpatializerQualityOverrideCVar > 0 && s_AcousticsSpatializerQualityOverrideCVar < 4)
    {
        switch (s_AcousticsSpatializerQualityOverrideCVar)
        {
            case 1:
                UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to Stereo Panning, overriding higher quality settings"));
                m_UseBinaural = false;
                break;
            case 2:
                if (m_UseBinaural && m_HrtfInterpolation == IPL_HRTFINTERPOLATION_BILINEAR)
                {
                    m_HrtfInterpolation = IPL_HRTFINTERPOLATION_NEAREST;
                    UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to Good Quality, overriding High Quality setting"));
                }
                else
                {
                    UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to Good Quality, not overriding equal or lower quality settings"));
                }
                break;
            case 3:
                UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to High Quality, not overriding lower quality settings"));
                break;
        }
    }

    IPLContextSettings contextSettings{};
    contextSettings.version = STEAMAUDIO_VERSION;
#if PLATFORM_ANDROID
    contextSettings.simdLevel = IPL_SIMDLEVEL_NEON;
#else
    contextSettings.simdLevel = IPL_SIMDLEVEL_AVX2;
#endif

    IPLerror status = iplContextCreate(&contextSettings, &m_SteamAudioContext);
    if (status != IPL_STATUS_SUCCESS || m_SteamAudioContext == nullptr)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Steam Audio failed to create context for spatializer. [%d]"), static_cast<int32>(status));
        return;
    }

    m_SteamAudioSettings.samplingRate = static_cast<IPLint32>(InitializationParams.SampleRate);
    m_SteamAudioSettings.frameSize = static_cast<IPLint32>(m_HrtfFrameCount);

    IPLHRTFSettings hrtfSettings{};
    hrtfSettings.type = IPL_HRTFTYPE_DEFAULT;
    hrtfSettings.volume = 1.0f;
    hrtfSettings.normType = IPL_HRTFNORMTYPE_NONE;

    status = iplHRTFCreate(m_SteamAudioContext, &m_SteamAudioSettings, &hrtfSettings, &m_SteamAudioHrtf);
    if (status != IPL_STATUS_SUCCESS || m_SteamAudioHrtf == nullptr)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Steam Audio failed to create default HRTF. [%d]"), static_cast<int32>(status));
        Shutdown();
        return;
    }

    status = iplAudioBufferAllocate(m_SteamAudioContext, 2, m_SteamAudioSettings.frameSize, &m_SourceOutBuffer);
    if (status != IPL_STATUS_SUCCESS)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Steam Audio failed to allocate source output buffer. [%d]"), static_cast<int32>(status));
        Shutdown();
        return;
    }

    status = iplAudioBufferAllocate(m_SteamAudioContext, 2, m_SteamAudioSettings.frameSize, &m_MixOutBuffer);
    if (status != IPL_STATUS_SUCCESS)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Steam Audio failed to allocate mix output buffer. [%d]"), static_cast<int32>(status));
        Shutdown();
        return;
    }

    m_MaxSources = InitializationParams.NumSources;
    m_SampleBuffers.SetNum(InitializationParams.NumSources);
    m_SteamAudioSources.SetNum(InitializationParams.NumSources);
    for (auto i = 0u; i < InitializationParams.NumSources; i++)
    {
        m_SampleBuffers[i].SetNumZeroed(m_HrtfFrameCount);
    }

    m_HrtfOutputBufferLength = m_HrtfFrameCount * 2;
    m_HrtfOutputBuffer.SetNumZeroed(m_HrtfOutputBufferLength);

    m_Initialized = true;
#else
    // Read the engineType from the settings page
    HrtfEngineType engineType;
    switch (GetDefault<UAcousticsSpatializerSettings>()->FlexEngineType)
    {
        case EFlexEngineType::HIGH_QUALITY:
            engineType = HrtfEngineType_FlexBinaural_High_NoReverb;
            break;
        case EFlexEngineType::LOW_QUALITY:
            engineType = HrtfEngineType_FlexBinaural_Low_NoReverb;
            break;
        case EFlexEngineType::STEREO_PANNING:
            engineType = HrtfEngineType_PannerOnly;
            break;
        default:
            UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin set to invalid engine type!"));
            return;
    }

    // Only let cvar values between 0 and 3 affect the rendering mode
    // Note that 0 is treated as non-overridden
    if (s_AcousticsSpatializerQualityOverrideCVar > 0 && s_AcousticsSpatializerQualityOverrideCVar < 4)
    {
        switch (s_AcousticsSpatializerQualityOverrideCVar)
        {
            case 1: // stereo panning, always the lowest setting
                UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to Stereo Panning, overriding higher quality settings"));
                engineType = HrtfEngineType_PannerOnly;
                break;
            case 2: // low quality, only override when HrtfEngineType_FlexBinaural_High_NoReverb is the current setting
                if (engineType == HrtfEngineType_FlexBinaural_High_NoReverb)
                {
                    engineType = HrtfEngineType_FlexBinaural_Low_NoReverb;
                    UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to Good Quality, overriding High Quality setting"));
                }
                else
                {
                    UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to Good Quality, not overriding equal or lower quality settings"));
                }
                break;
            case 3: // high quality, no lower setting so don't override
                UE_LOG(LogProjectAcousticsSpatializer, Verbose, TEXT("Spatializer plugin quality mode override set to High Quality, not overriding lower quality settings"));
                break;
        }
    }

    // Initialize the DSP with max #sources
    auto result = HrtfEngineInitialize(InitializationParams.NumSources, engineType, m_HrtfFrameCount, &m_HrtfEngine);
    if (!result)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin failed to initialize with max sources."));
        return;
    }

    m_MaxSources = InitializationParams.NumSources;
    m_SampleBuffers.SetNum(InitializationParams.NumSources);
    m_HrtfInputBuffers.SetNum(InitializationParams.NumSources);
    for (auto i = 0u; i < InitializationParams.NumSources; i++)
    {
        m_SampleBuffers[i].SetNumZeroed(m_HrtfFrameCount);
        m_HrtfInputBuffers[i].Buffer = nullptr;
        m_HrtfInputBuffers[i].Length = 0;
    }

    m_HrtfOutputBufferLength = m_HrtfFrameCount * 2;
    m_HrtfOutputBuffer.SetNumZeroed(m_HrtfOutputBufferLength);

    m_Initialized = true;
#endif
}

void FAcousticsSpatializer::Shutdown()
{
    m_Initialized = false;
    m_NeedsProcessing = false;
    m_NeedsRendering = false;

#if ACOUSTICS_USE_STEAM_AUDIO
    for (FSteamAudioSourceState& source : m_SteamAudioSources)
    {
        if (source.BinauralEffect)
        {
            iplBinauralEffectRelease(&source.BinauralEffect);
        }
        if (source.PanningEffect)
        {
            iplPanningEffectRelease(&source.PanningEffect);
        }
        source.bAcquired = false;
        source.bHasInput = false;
        source.bHasTail = false;
    }
    m_SteamAudioSources.Empty();

    if (m_SteamAudioContext)
    {
        if (m_SourceOutBuffer.data)
        {
            iplAudioBufferFree(m_SteamAudioContext, &m_SourceOutBuffer);
            m_SourceOutBuffer = {};
        }
        if (m_MixOutBuffer.data)
        {
            iplAudioBufferFree(m_SteamAudioContext, &m_MixOutBuffer);
            m_MixOutBuffer = {};
        }
        if (m_SteamAudioHrtf)
        {
            iplHRTFRelease(&m_SteamAudioHrtf);
        }
        iplContextRelease(&m_SteamAudioContext);
    }
#else
    if (m_HrtfEngine != nullptr)
    {
        HrtfEngineUninitialize(m_HrtfEngine);
        m_HrtfEngine = nullptr;
    }
#endif
}

bool FAcousticsSpatializer::IsSpatializationEffectInitialized() const
{
    return m_Initialized;
}

void FAcousticsSpatializer::OnInitSource(
    const uint32 SourceId, const FName& AudioComponentUserId, USpatializationPluginSourceSettingsBase* InSettings)
{
    // Don't do any work unless initialization completed successfully
    if (!m_Initialized || SourceId >= m_MaxSources)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    FSteamAudioSourceState& source = m_SteamAudioSources[SourceId];
    if (m_UseBinaural)
    {
        if (source.BinauralEffect == nullptr)
        {
            IPLBinauralEffectSettings binauralSettings{};
            binauralSettings.hrtf = m_SteamAudioHrtf;
            IPLerror status = iplBinauralEffectCreate(m_SteamAudioContext, &m_SteamAudioSettings, &binauralSettings, &source.BinauralEffect);
            if (status != IPL_STATUS_SUCCESS)
            {
                UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Steam Audio failed to create binaural effect for source %u. [%d]"), SourceId, static_cast<int32>(status));
                return;
            }
        }
        else
        {
            iplBinauralEffectReset(source.BinauralEffect);
        }
    }
    else
    {
        if (source.PanningEffect == nullptr)
        {
            IPLPanningEffectSettings panningSettings{};
            panningSettings.speakerLayout.type = IPL_SPEAKERLAYOUTTYPE_STEREO;
            IPLerror status = iplPanningEffectCreate(m_SteamAudioContext, &m_SteamAudioSettings, &panningSettings, &source.PanningEffect);
            if (status != IPL_STATUS_SUCCESS)
            {
                UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Steam Audio failed to create panning effect for source %u. [%d]"), SourceId, static_cast<int32>(status));
                return;
            }
        }
        else
        {
            iplPanningEffectReset(source.PanningEffect);
        }
    }

    FMemory::Memzero(m_SampleBuffers[SourceId].GetData(), m_HrtfFrameCount * sizeof(float));
    source.Direction = { 0.0f, 0.0f, -1.0f };
    source.bAcquired = true;
    source.bHasInput = false;
    source.bHasTail = false;
#else
    auto result = HrtfEngineAcquireResourcesForSource(m_HrtfEngine, SourceId);
    if (!result)
    {
        UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("Spatializer plugin failed to acquire resources for a source."));
        return;
    }
    m_HrtfInputBuffers[SourceId].Buffer = m_SampleBuffers[SourceId].GetData();
    m_HrtfInputBuffers[SourceId].Length = m_HrtfFrameCount;
#endif
}

void FAcousticsSpatializer::OnReleaseSource(const uint32 SourceId)
{
    if (!m_Initialized || SourceId >= m_MaxSources)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    FSteamAudioSourceState& source = m_SteamAudioSources[SourceId];
    if (source.BinauralEffect)
    {
        iplBinauralEffectReset(source.BinauralEffect);
    }
    if (source.PanningEffect)
    {
        iplPanningEffectReset(source.PanningEffect);
    }
    FMemory::Memzero(m_SampleBuffers[SourceId].GetData(), m_HrtfFrameCount * sizeof(float));
    source.bAcquired = false;
    source.bHasInput = false;
    source.bHasTail = false;
#else
    HrtfEngineReleaseResourcesForSource(m_HrtfEngine, SourceId);
    m_HrtfInputBuffers[SourceId].Buffer = nullptr;
    m_HrtfInputBuffers[SourceId].Length = 0;
#endif
}

void FAcousticsSpatializer::ProcessAudio(
    const FAudioPluginSourceInputData& InputData, FAudioPluginSourceOutputData& OutputData)
{
    // Don't do any work unless initialization completed successfully
    if (!m_Initialized || InputData.SourceId < 0 || static_cast<uint32>(InputData.SourceId) >= m_MaxSources)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    // Transform Unreal spatializer emitter direction to Steam Audio right-handed listener space
    // (+x right, +y up, -z ahead), matching SteamAudioSpatialization.cpp.
    IPLVector3 relativeDirection = { 0.0f, 0.0f, -1.0f };
    if (InputData.SpatializationParams != nullptr)
    {
        const FVector& emitterPos = InputData.SpatializationParams->EmitterPosition;
        relativeDirection.x = static_cast<IPLfloat32>(emitterPos.Y);
        relativeDirection.y = static_cast<IPLfloat32>(emitterPos.X);
        relativeDirection.z = static_cast<IPLfloat32>(emitterPos.Z);
        const float lengthSq =
            relativeDirection.x * relativeDirection.x +
            relativeDirection.y * relativeDirection.y +
            relativeDirection.z * relativeDirection.z;
        if (lengthSq > KINDA_SMALL_NUMBER)
        {
            const float invLen = FMath::InvSqrt(lengthSq);
            relativeDirection.x *= invLen;
            relativeDirection.y *= invLen;
            relativeDirection.z *= invLen;
        }
        else
        {
            relativeDirection = { 0.0f, 0.0f, -1.0f };
        }
    }
    m_SteamAudioSources[InputData.SourceId].Direction = relativeDirection;
    m_SteamAudioSources[InputData.SourceId].bHasInput = true;
#else
    HrtfAcousticParameters params = { 0 };
    FVector NewPosition = UnrealToHrtfCoordinates(InputData.SpatializationParams->EmitterPosition, InputData.SpatializationParams->Distance);
    params.PrimaryArrivalDirection = { static_cast<float>(NewPosition.X), static_cast<float>(NewPosition.Y), static_cast<float>(NewPosition.Z) };
    auto hrtfDistance = UnrealToHrtfDistance(InputData.SpatializationParams->Distance);
    params.EffectiveSourceDistance = hrtfDistance;

    HrtfEngineSetParametersForSource(m_HrtfEngine, InputData.SourceId, &params);
#endif

    // Downmix the input audio to mono
    if (InputData.NumChannels > 1)
    {
        FMemory::Memzero(m_SampleBuffers[InputData.SourceId].GetData(), m_HrtfFrameCount * sizeof(float));
        Audio::FAlignedFloatBuffer m_ScratchBuffer;

        // Sum all channels into mono buffer
        Audio::TAutoDeinterleaveView<float, Audio::FAudioBufferAlignedAllocator> DeinterleaveView(*InputData.AudioBuffer, m_ScratchBuffer, InputData.NumChannels);
        for (auto Channel : DeinterleaveView)
        {
#if ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION == 0
            Audio::MixInBufferFast(Channel.Values, m_SampleBuffers[InputData.SourceId]);
        }

        // Equal power sum. assuming incoherent signals.
        Audio::MultiplyBufferByConstantInPlace(m_SampleBuffers[InputData.SourceId], 1.f / FMath::Sqrt(static_cast<float>(InputData.NumChannels)));
#else // ENGINE_MAJOR_VERSION == 5 && ENGINE_MINOR_VERSION > 0
            Audio::ArrayMixIn(Channel.Values, m_SampleBuffers[InputData.SourceId], 1.f / FMath::Sqrt(static_cast<float>(InputData.NumChannels)));
        }
#endif
    }
    else
    {
        // Save off the audio buffer and mark that we are ready for an HRTF pump pass
        FMemory::Memcpy(
            m_SampleBuffers[InputData.SourceId].GetData(), InputData.AudioBuffer->GetData(), m_HrtfFrameCount * sizeof(float));
    }
    m_NeedsProcessing = true;
}

void FAcousticsSpatializer::OnAllSourcesProcessed()
{
    // Don't do any work unless initialization completed successfully
    if (!m_Initialized)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    bool bHasAnyWork = m_NeedsProcessing;
    if (!bHasAnyWork)
    {
        for (const FSteamAudioSourceState& source : m_SteamAudioSources)
        {
            if (source.bHasTail)
            {
                bHasAnyWork = true;
                break;
            }
        }
    }

    if (!bHasAnyWork)
    {
        return;
    }

    // Zero stereo mix accumulator before spatializing active sources
    for (IPLint32 ch = 0; ch < m_MixOutBuffer.numChannels; ++ch)
    {
        FMemory::Memzero(m_MixOutBuffer.data[ch], m_SteamAudioSettings.frameSize * sizeof(float));
    }

    bool bProcessedAny = false;
    for (uint32 i = 0; i < m_MaxSources; ++i)
    {
        FSteamAudioSourceState& source = m_SteamAudioSources[i];
        if (source.bHasInput)
        {
            IPLfloat32* inChannelPtr = m_SampleBuffers[i].GetData();
            IPLAudioBuffer inBuffer{};
            inBuffer.numChannels = 1;
            inBuffer.numSamples = m_SteamAudioSettings.frameSize;
            inBuffer.data = &inChannelPtr;

            if (m_UseBinaural && source.BinauralEffect != nullptr)
            {
                IPLBinauralEffectParams binauralParams{};
                binauralParams.direction = source.Direction;
                binauralParams.interpolation = m_HrtfInterpolation;
                binauralParams.spatialBlend = 1.0f;
                binauralParams.hrtf = m_SteamAudioHrtf;
                binauralParams.peakDelays = nullptr;

                IPLAudioEffectState state = iplBinauralEffectApply(source.BinauralEffect, &binauralParams, &inBuffer, &m_SourceOutBuffer);
                source.bHasTail = (state == IPL_AUDIOEFFECTSTATE_TAILREMAINING);
                iplAudioBufferMix(m_SteamAudioContext, &m_SourceOutBuffer, &m_MixOutBuffer);
                bProcessedAny = true;
            }
            else if (!m_UseBinaural && source.PanningEffect != nullptr)
            {
                IPLPanningEffectParams panningParams{};
                panningParams.direction = source.Direction;

                iplPanningEffectApply(source.PanningEffect, &panningParams, &inBuffer, &m_SourceOutBuffer);
                source.bHasTail = false;
                iplAudioBufferMix(m_SteamAudioContext, &m_SourceOutBuffer, &m_MixOutBuffer);
                bProcessedAny = true;
            }

            FMemory::Memzero(m_SampleBuffers[i].GetData(), m_HrtfFrameCount * sizeof(float));
            source.bHasInput = false;
        }
        else if (source.bHasTail && m_UseBinaural && source.BinauralEffect != nullptr)
        {
            IPLAudioEffectState state = iplBinauralEffectGetTail(source.BinauralEffect, &m_SourceOutBuffer);
            source.bHasTail = (state == IPL_AUDIOEFFECTSTATE_TAILREMAINING);
            iplAudioBufferMix(m_SteamAudioContext, &m_SourceOutBuffer, &m_MixOutBuffer);
            bProcessedAny = true;
        }
    }

    if (bProcessedAny)
    {
        iplAudioBufferInterleave(m_SteamAudioContext, &m_MixOutBuffer, m_HrtfOutputBuffer.GetData());
        m_NeedsProcessing = false;
        m_NeedsRendering = true;
    }
    else
    {
        m_NeedsProcessing = false;
    }
#else
    // Only process if there was an active HRTF source this go around
    if (m_NeedsProcessing)
    {
        auto samplesProcessed =
            HrtfEngineProcess(m_HrtfEngine, m_HrtfInputBuffers.GetData(), m_MaxSources, m_HrtfOutputBuffer.GetData(), m_HrtfOutputBufferLength);
        if (samplesProcessed > 0)
        {
            m_NeedsProcessing = false;
            m_NeedsRendering = true;
        }

        // Clear out the input buffers to ensure they don't get rendered again
        for (auto i = 0u; i < m_MaxSources; i++)
        {
            FMemory::Memset(m_SampleBuffers[i].GetData(), 0, m_HrtfFrameCount * sizeof(float));
        }
    }
#endif
}

bool FAcousticsSpatializer::GetNeedsRendering()
{
    return m_NeedsRendering;
}

void FAcousticsSpatializer::SetNeedsRendering(bool NeedsRendering)
{
    m_NeedsRendering = NeedsRendering;
}

Audio::FAlignedFloatBuffer FAcousticsSpatializer::GetHrtfOutputBuffer()
{
    return m_HrtfOutputBuffer;
}

uint32_t FAcousticsSpatializer::GetHrtfOutputBufferLength()
{
    return m_HrtfOutputBufferLength;
}

#undef LOCTEXT_NAMESPACE