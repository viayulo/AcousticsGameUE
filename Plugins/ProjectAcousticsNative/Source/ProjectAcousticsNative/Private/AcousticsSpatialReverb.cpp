// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "AcousticsSpatialReverb.h"
#include "Interfaces/IPluginManager.h"
#include "MathUtils.h"
#include "AudioMixerDevice.h"
#include "DSP/FloatArrayMath.h"
#include "ProjectAcousticsLogChannels.h"

FAcousticsSpatialReverb::FAcousticsSpatialReverb() :
    m_HrtfFrameCount(0)
    , m_MaxSources(0)
    , m_QualitySetting(ESpatialReverbQuality::Best)
    , m_NumOutputChannels(0)
    , m_IsInitialized(false)
{
}

FAcousticsSpatialReverb::~FAcousticsSpatialReverb()
{
#if ACOUSTICS_USE_STEAM_AUDIO
    CleanupSteamAudio();
#else
    if (m_HrtfEngine != nullptr)
    {
        HrtfEngineUninitialize(m_HrtfEngine);
        m_HrtfEngine = nullptr;
    }
#endif
}

bool FAcousticsSpatialReverb::Initialize(
    const FAudioPluginInitializationParams initializationParams, ESpatialReverbQuality reverbQuality)
{
    // support multiple buffer lengths
    if (initializationParams.BufferLength < 256)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("Project Acoustics does not support buffer sizes of less than 256"));
        return false;
    }

    m_HrtfFrameCount = initializationParams.BufferLength;
    m_MaxSources = initializationParams.NumSources;
    m_InputSampleBuffers.SetNum(m_MaxSources);
    for (auto i = 0u; i < m_MaxSources; i++)
    {
        m_InputSampleBuffers[i].SetNumZeroed(m_HrtfFrameCount);
    }

    m_QualitySetting = reverbQuality;

#if ACOUSTICS_USE_STEAM_AUDIO
    if (initializationParams.SampleRate <= 0)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("Project Acoustics spatial reverb requires a positive sample rate."));
        return false;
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
        UE_LOG(LogAcousticsNative, Error, TEXT("Steam Audio failed to create context for spatial reverb. [%d]"), static_cast<int32>(status));
        return false;
    }

    m_SteamAudioSettings.samplingRate = static_cast<IPLint32>(initializationParams.SampleRate);
    m_SteamAudioSettings.frameSize = static_cast<IPLint32>(m_HrtfFrameCount);

    status = iplAudioBufferAllocate(m_SteamAudioContext, 1, m_SteamAudioSettings.frameSize, &m_ReverbInBuffer);
    if (status != IPL_STATUS_SUCCESS)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("Steam Audio failed to allocate reverb input buffer. [%d]"), static_cast<int32>(status));
        CleanupSteamAudio();
        return false;
    }

    status = iplAudioBufferAllocate(m_SteamAudioContext, 1, m_SteamAudioSettings.frameSize, &m_ReverbOutBuffer);
    if (status != IPL_STATUS_SUCCESS)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("Steam Audio failed to allocate reverb output buffer. [%d]"), static_cast<int32>(status));
        CleanupSteamAudio();
        return false;
    }

    if (!SaveOutputChannels())
    {
        CleanupSteamAudio();
        return false;
    }

    const float defaultSpeakerGain = 1.0f / FMath::Sqrt(static_cast<float>(m_NumOutputChannels));
    m_SteamAudioSources.SetNum(m_MaxSources);
    for (uint32 i = 0; i < m_MaxSources; ++i)
    {
        m_SteamAudioSources[i].SpeakerGains.Init(defaultSpeakerGain, m_NumOutputChannels);
    }

    m_IsInitialized = true;
    return m_IsInitialized;
#else
    m_HrtfInputBuffers.SetNum(m_MaxSources);
    for (auto i = 0u; i < m_MaxSources; i++)
    {
        m_HrtfInputBuffers[i].Buffer = nullptr;
        m_HrtfInputBuffers[i].Length = 0;
    }

    auto engineType = HrtfEngineType_SpatialReverbOnly_High;
    if (m_QualitySetting == ESpatialReverbQuality::Good)
    {
        engineType = HrtfEngineType_SpatialReverbOnly_Low;
    }

    // Initialize the DSP with max number of sources
    auto result = HrtfEngineInitialize(m_MaxSources, engineType, m_HrtfFrameCount, &m_HrtfEngine);
    if (!result)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("HrtfEngine failed to initialize with max sources for spatial reverb."));
        return false;
    }

    // Set up all state that requires num channels
    m_IsInitialized = SaveOutputChannels();

    return m_IsInitialized;
#endif
}

void FAcousticsSpatialReverb::OnInitSource(const uint32 SourceId, const FName& AudioComponentUserId, USourceDataOverridePluginSourceSettingsBase* InSettings)
{
    if (!m_IsInitialized || SourceId >= m_MaxSources)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    FSteamAudioReverbSourceState& sourceState = m_SteamAudioSources[SourceId];
    if (sourceState.ReflectionEffect == nullptr)
    {
        CreateReflectionEffectForSource(sourceState);
    }
    else
    {
        iplReflectionEffectReset(sourceState.ReflectionEffect);
    }
    sourceState.bHasInput = false;
    sourceState.bHasTail = false;
#endif
}

void FAcousticsSpatialReverb::OnReleaseSource(const uint32 SourceId)
{
    if (!m_IsInitialized || SourceId >= m_MaxSources)
    {
        return;
    }
    m_InputSampleBuffers[SourceId].SetNumZeroed(m_HrtfFrameCount);
#if ACOUSTICS_USE_STEAM_AUDIO
    FSteamAudioReverbSourceState& sourceState = m_SteamAudioSources[SourceId];
    if (sourceState.ReflectionEffect != nullptr)
    {
        iplReflectionEffectReset(sourceState.ReflectionEffect);
    }
    sourceState.bHasInput = false;
    sourceState.bHasTail = false;
#else
    m_HrtfInputBuffers[SourceId].Buffer = nullptr;
    m_HrtfInputBuffers[SourceId].Length = 0;
#endif
}

bool FAcousticsSpatialReverb::SaveOutputChannels()
{
#if ACOUSTICS_USE_STEAM_AUDIO
    if (m_SteamAudioContext == nullptr)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("Steam Audio context not initialized. Can't set up speaker buffers"));
        return false;
    }

    m_HrtfSpeakerDirections.Reset();
    if (m_QualitySetting == ESpatialReverbQuality::Good)
    {
        // 3 evenly spaced virtual speakers in the horizontal plane (HrtfEngine coords: +x right, +y up, +z backward)
        constexpr float kSin120 = 0.8660254037844386f;
        m_HrtfSpeakerDirections.Add(FVector(0.0, 0.0, -1.0));
        m_HrtfSpeakerDirections.Add(FVector(kSin120, 0.0, 0.5));
        m_HrtfSpeakerDirections.Add(FVector(-kSin120, 0.0, 0.5));
    }
    else
    {
        // 12 virtual speakers uniformly distributed on the sphere (regular icosahedron vertices)
        const double phi = (1.0 + FMath::Sqrt(5.0)) * 0.5;
        const double invNorm = 1.0 / FMath::Sqrt(1.0 + phi * phi);
        const double a = invNorm;
        const double b = phi * invNorm;

        m_HrtfSpeakerDirections.Add(FVector(0.0,  a,  b));
        m_HrtfSpeakerDirections.Add(FVector(0.0,  a, -b));
        m_HrtfSpeakerDirections.Add(FVector(0.0, -a,  b));
        m_HrtfSpeakerDirections.Add(FVector(0.0, -a, -b));
        m_HrtfSpeakerDirections.Add(FVector( a,  b, 0.0));
        m_HrtfSpeakerDirections.Add(FVector( a, -b, 0.0));
        m_HrtfSpeakerDirections.Add(FVector(-a,  b, 0.0));
        m_HrtfSpeakerDirections.Add(FVector(-a, -b, 0.0));
        m_HrtfSpeakerDirections.Add(FVector( b, 0.0,  a));
        m_HrtfSpeakerDirections.Add(FVector( b, 0.0, -a));
        m_HrtfSpeakerDirections.Add(FVector(-b, 0.0,  a));
        m_HrtfSpeakerDirections.Add(FVector(-b, 0.0, -a));
    }

    m_NumOutputChannels = static_cast<uint32>(m_HrtfSpeakerDirections.Num());
    m_OutputChannelDirections.SetNum(m_NumOutputChannels);
    for (auto i = 0u; i < m_NumOutputChannels; i++)
    {
        // Convert from HrtfEngine coords to Unreal coords and place 1 meter away
        m_OutputChannelDirections[i] =
            AcousticsUtils::HrtfEngineDirectionToUnreal(m_HrtfSpeakerDirections[i]) *
            AcousticsUtils::c_TritonToUnrealScale;
    }

    m_OutputSampleBuffers.SetNum(m_NumOutputChannels);
    m_HasProcessedAudio.SetNumZeroed(m_NumOutputChannels);
    for (auto i = 0u; i < m_NumOutputChannels; i++)
    {
        m_OutputSampleBuffers[i].SetNumZeroed(m_HrtfFrameCount);
        FMemory::Memset(m_OutputSampleBuffers[i].GetData(), 0, m_HrtfFrameCount * sizeof(float));
    }

    return true;
#else
    if (m_HrtfEngine == nullptr)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("HrtfEngine not initialized. Can't set up speaker buffers"));
        return false;
    }

    HrtfEngineGetNumOutputChannels(m_HrtfEngine, &m_NumOutputChannels);

    // Get the directions from the HrtfEngine that the output channels (virtual speakers) should be located
    TArray<VectorF> hrtfOutputDirections;
    hrtfOutputDirections.SetNum(m_NumOutputChannels);
    HrtfEngineGetOutputChannelSpatialDirections(m_HrtfEngine, hrtfOutputDirections.GetData(), m_NumOutputChannels);

    // Save the directions in Unreal coordinates
    m_OutputChannelDirections.SetNum(m_NumOutputChannels);
    for (auto i = 0u; i < m_NumOutputChannels; i++)
    {
        // Convert from Hrtf to Unreal transform, and place 1 meter away.
        // Hrtf gives directions as unit vectors, so convert from Hrtf units (cm) to UE units (m) to place 1m away
        m_OutputChannelDirections[i] =
            AcousticsUtils::HrtfEngineDirectionToUnreal(AcousticsUtils::ToFVector(hrtfOutputDirections[i])) *
                                       AcousticsUtils::c_TritonToUnrealScale;
    }

    // Initialize our arrays for the output channels
    m_OutputSampleBuffers.SetNum(m_NumOutputChannels);
    m_HasProcessedAudio.SetNumZeroed(m_NumOutputChannels);
    for (auto i = 0u; i < m_NumOutputChannels; i++)
    {
        m_OutputSampleBuffers[i].SetNumZeroed(m_HrtfFrameCount);
        FMemory::Memset(m_OutputSampleBuffers[i].GetData(), 0, m_HrtfFrameCount * sizeof(float));
    }
    m_HrtfOutputBuffer.SetNumZeroed(m_HrtfFrameCount * m_NumOutputChannels);

    return true;
#endif
}

void FAcousticsSpatialReverb::GetOutputChannelDirections(TArray<FVector>& directions, uint32* numOutputChannels)
{
    directions = m_OutputChannelDirections;
    *numOutputChannels = m_NumOutputChannels;
}

// Save a new input buffer for a source. This input will be processed on the next ProcessAllSources call
void FAcousticsSpatialReverb::SaveInputBuffer(const uint32 sourceId, const float* inputBuffer, const uint32 numSamples, const uint32 numChannels)
{
    if (!m_IsInitialized)
    {
        return;
    }

    check(sourceId < static_cast<uint32>(m_InputSampleBuffers.Num()));
    check(numChannels != 0);
    auto samplesPerFrame = numSamples / numChannels;
    check(samplesPerFrame == m_HrtfFrameCount);

    auto inputSampleBufferPtr = m_InputSampleBuffers[sourceId].GetData();
    FMemory::Memzero(inputSampleBufferPtr, sizeof(float) * m_HrtfFrameCount);

    // Input audio is interleaved, so if it is multichannel, downsample it
    if (numChannels == 1)
    {
        // Single channel. Straight copy
        memcpy(
            inputSampleBufferPtr, inputBuffer, samplesPerFrame * sizeof(float));
    }
    else if (numChannels == 2)
    {
        // Downsample stereo input.
        Audio::BufferSum2ChannelToMonoFast(inputBuffer, inputSampleBufferPtr, samplesPerFrame);
        Audio::ArrayMultiplyByConstantInPlace(m_InputSampleBuffers[sourceId], 0.5f);
    }
    else
    {
        // Downsample any other number of channels. This way is slower.

        // We unfortunately can't use Audio::ConvertDeinterleave because we can't specify our own gains and we can't use TAutoDeinterleaveView
        // because that requires an AlignedFloatBuffer.
        // So do the downmix manually.
        auto scalar = 1.0f / numChannels;
        for (auto frameIndex = 0u; frameIndex < samplesPerFrame; frameIndex++)
        {
            const float* RESTRICT inputFrame = &inputBuffer[frameIndex * numChannels];

            float value = 0.0f;
            for (auto inputChannelIndex = 0u; inputChannelIndex < numChannels; inputChannelIndex++)
            {
                value += inputFrame[inputChannelIndex] * scalar;
            }
            inputSampleBufferPtr[frameIndex] += value;
        }
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    m_SteamAudioSources[sourceId].bHasInput = true;
#else
    // Re-activate the input buffer. This tells HrtfEngine there is input to process for this source
    m_HrtfInputBuffers[sourceId].Buffer = inputSampleBufferPtr;
    m_HrtfInputBuffers[sourceId].Length = m_HrtfFrameCount;
#endif
}

void FAcousticsSpatialReverb::ProcessAllSources()
{
    if (!m_IsInitialized)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    for (uint32 ch = 0; ch < m_NumOutputChannels; ++ch)
    {
        FMemory::Memzero(m_OutputSampleBuffers[ch].GetData(), m_HrtfFrameCount * sizeof(float));
    }

    const int32 irSizeSamples = m_SteamAudioSettings.samplingRate * 2;
    for (uint32 i = 0; i < m_MaxSources; ++i)
    {
        FSteamAudioReverbSourceState& source = m_SteamAudioSources[i];
        if (source.bHasInput && source.ReflectionEffect == nullptr)
        {
            CreateReflectionEffectForSource(source);
        }

        bool bProducedReverb = false;
        if (source.bHasInput && source.ReflectionEffect != nullptr)
        {
            const float* srcData = m_InputSampleBuffers[i].GetData();
            float* reverbInData = m_ReverbInBuffer.data[0];
            const float gain = source.WetGainLinear;
            for (uint32 s = 0; s < m_HrtfFrameCount; ++s)
            {
                reverbInData[s] = srcData[s] * gain;
            }

            const float rt60 = FMath::Clamp(source.DecayTimeSeconds, 0.1f, 10.0f);
            IPLReflectionEffectParams reflectionParams{};
            reflectionParams.type = IPL_REFLECTIONEFFECTTYPE_PARAMETRIC;
            reflectionParams.ir = nullptr;
            reflectionParams.reverbTimes[0] = rt60;
            reflectionParams.reverbTimes[1] = FMath::Max(0.1f, rt60 * 0.9f);
            reflectionParams.reverbTimes[2] = FMath::Max(0.1f, rt60 * 0.75f);
            reflectionParams.eq[0] = 1.0f;
            reflectionParams.eq[1] = 1.0f;
            reflectionParams.eq[2] = 1.0f;
            reflectionParams.delay = 0;
            reflectionParams.numChannels = 1;
            reflectionParams.irSize = irSizeSamples;

            IPLAudioEffectState state = iplReflectionEffectApply(
                source.ReflectionEffect, &reflectionParams, &m_ReverbInBuffer, &m_ReverbOutBuffer, nullptr);
            source.bHasTail = (state == IPL_AUDIOEFFECTSTATE_TAILREMAINING);
            source.bHasInput = false;
            bProducedReverb = true;
        }
        else if (source.bHasTail && source.ReflectionEffect != nullptr)
        {
            IPLAudioEffectState state = iplReflectionEffectGetTail(source.ReflectionEffect, &m_ReverbOutBuffer, nullptr);
            source.bHasTail = (state == IPL_AUDIOEFFECTSTATE_TAILREMAINING);
            bProducedReverb = true;
        }

        if (bProducedReverb)
        {
            const float* reverbOut = m_ReverbOutBuffer.data[0];
            for (uint32 ch = 0; ch < m_NumOutputChannels; ++ch)
            {
                const float speakerGain = source.SpeakerGains[ch];
                if (speakerGain > KINDA_SMALL_NUMBER)
                {
                    float* dstChannel = m_OutputSampleBuffers[ch].GetData();
                    for (uint32 s = 0; s < m_HrtfFrameCount; ++s)
                    {
                        dstChannel[s] += reverbOut[s] * speakerGain;
                    }
                }
            }
        }
    }

    for (uint32 ch = 0; ch < m_NumOutputChannels; ++ch)
    {
        m_HasProcessedAudio[ch] = true;
    }
#else
    auto outputBufferLength = m_NumOutputChannels * m_HrtfFrameCount;

    // Run through HrtfEngine
    auto samplesProcessed =
        HrtfEngineProcess(m_HrtfEngine, m_HrtfInputBuffers.GetData(), m_MaxSources, m_HrtfOutputBuffer.GetData(), outputBufferLength);

    // Set the input buffers to nullptr. To HrtfEngine, this indicates they're inactive. They'll be set back to active when they receive a new buffer
    for (auto i = 0u; i < m_MaxSources; i++)
    {
        m_HrtfInputBuffers[i].Buffer = nullptr;
        m_HrtfInputBuffers[i].Length = 0;
    }

    auto numSamples = outputBufferLength / m_NumOutputChannels;

    // Deinterleave the output and store it in buffers so they can be sent out later
    // TODO - We'll be adding support to HrtfEngine to be able to specify we want deinterleaved output
    Audio::TAutoDeinterleaveView<float, Audio::FAudioBufferAlignedAllocator> DeinterleaveView(m_HrtfOutputBuffer, m_ScratchBuffer, m_NumOutputChannels);
    for (auto Channel : DeinterleaveView)
    {
        // Copy the deinterleaved output to their own index in the output array
        FMemory::Memcpy(m_OutputSampleBuffers[Channel.ChannelIndex].GetData(), Channel.Values.GetData(), sizeof(float) * Channel.Values.Num());
        m_HasProcessedAudio[Channel.ChannelIndex] = true;
    }
#endif
}

void FAcousticsSpatialReverb::CopyOutputChannel(const uint32 outputChannelIndex, float* outputBuffer)
{
    if (!m_IsInitialized || !m_HasProcessedAudio[outputChannelIndex])
    {
        return;
    }
    check(outputChannelIndex < static_cast<uint32>(m_OutputSampleBuffers.Num()));

    // Copy out the output buffer we have saved for this output channel. Then zero it for next time
    FMemory::Memcpy(outputBuffer, m_OutputSampleBuffers[outputChannelIndex].GetData(), sizeof(float) * m_HrtfFrameCount);
    FMemory::Memzero(m_OutputSampleBuffers[outputChannelIndex].GetData(), sizeof(float) * m_HrtfFrameCount);
    m_HasProcessedAudio[outputChannelIndex] = false;
}

void FAcousticsSpatialReverb::SetHrtfParametersForSource(const uint32 sourceId, const HrtfAcousticParameters* params)
{
    if (!m_IsInitialized || params == nullptr || sourceId >= m_MaxSources)
    {
        return;
    }

#if ACOUSTICS_USE_STEAM_AUDIO
    FSteamAudioReverbSourceState& sourceState = m_SteamAudioSources[sourceId];
    sourceState.WetGainLinear =
        (params->Wet.LoudnessDb <= -100.0f) ? 0.0f : AcousticsUtils::DbToAmplitude(params->Wet.LoudnessDb);
    sourceState.DecayTimeSeconds = FMath::Clamp(params->Wet.DecayTimeSeconds, 0.1f, 10.0f);
    sourceState.Outdoorness = FMath::Clamp(params->Outdoorness, 0.0f, 1.0f);
    UpdateSourceSpeakerGains(sourceState, params->Wet.WorldLockedArrivalDirection, params->Wet.AngularSpreadDegrees);
#else
    HrtfEngineSetParametersForSource(m_HrtfEngine, sourceId, params);
#endif
}

#if ACOUSTICS_USE_STEAM_AUDIO
bool FAcousticsSpatialReverb::CreateReflectionEffectForSource(FSteamAudioReverbSourceState& sourceState)
{
    if (m_SteamAudioContext == nullptr)
    {
        return false;
    }

    IPLReflectionEffectSettings reflectionSettings{};
    reflectionSettings.type = IPL_REFLECTIONEFFECTTYPE_PARAMETRIC;
    reflectionSettings.irSize = m_SteamAudioSettings.samplingRate * 2;
    reflectionSettings.numChannels = 1;

    IPLerror status = iplReflectionEffectCreate(
        m_SteamAudioContext, &m_SteamAudioSettings, &reflectionSettings, &sourceState.ReflectionEffect);
    if (status != IPL_STATUS_SUCCESS)
    {
        UE_LOG(LogAcousticsNative, Error, TEXT("Steam Audio failed to create parametric reflection effect. [%d]"), static_cast<int32>(status));
        sourceState.ReflectionEffect = nullptr;
        return false;
    }
    return true;
}

void FAcousticsSpatialReverb::UpdateSourceSpeakerGains(
    FSteamAudioReverbSourceState& sourceState, const VectorF& arrivalDir, float angularSpreadDegrees) const
{
    const uint32 numSpeakers = m_NumOutputChannels;
    if (numSpeakers == 0)
    {
        return;
    }

    sourceState.SpeakerGains.SetNum(numSpeakers);

    const float spread = FMath::Clamp(angularSpreadDegrees / 360.0f, 0.0f, 1.0f);
    FVector dir(arrivalDir.x, arrivalDir.y, arrivalDir.z);
    const double dirLenSq = dir.SizeSquared();

    if (spread >= 1.0f - KINDA_SMALL_NUMBER || dirLenSq <= KINDA_SMALL_NUMBER)
    {
        const float isoGain = 1.0f / FMath::Sqrt(static_cast<float>(numSpeakers));
        for (uint32 ch = 0; ch < numSpeakers; ++ch)
        {
            sourceState.SpeakerGains[ch] = isoGain;
        }
        return;
    }

    dir /= FMath::Sqrt(dirLenSq);
    const float lobeExponent = FMath::Lerp(6.0f, 0.0f, spread);
    float energySum = 0.0f;
    for (uint32 ch = 0; ch < numSpeakers; ++ch)
    {
        const float cosAngle = static_cast<float>(FVector::DotProduct(m_HrtfSpeakerDirections[ch], dir));
        const float weight = FMath::Pow(FMath::Clamp(0.5f * (1.0f + cosAngle), 0.0f, 1.0f), lobeExponent);
        sourceState.SpeakerGains[ch] = weight;
        energySum += weight * weight;
    }

    if (energySum > KINDA_SMALL_NUMBER)
    {
        const float invNorm = FMath::InvSqrt(energySum);
        for (uint32 ch = 0; ch < numSpeakers; ++ch)
        {
            sourceState.SpeakerGains[ch] *= invNorm;
        }
    }
    else
    {
        const float isoGain = 1.0f / FMath::Sqrt(static_cast<float>(numSpeakers));
        for (uint32 ch = 0; ch < numSpeakers; ++ch)
        {
            sourceState.SpeakerGains[ch] = isoGain;
        }
    }
}

void FAcousticsSpatialReverb::CleanupSteamAudio()
{
    m_IsInitialized = false;

    for (FSteamAudioReverbSourceState& source : m_SteamAudioSources)
    {
        if (source.ReflectionEffect != nullptr)
        {
            iplReflectionEffectRelease(&source.ReflectionEffect);
        }
    }
    m_SteamAudioSources.Empty();

    if (m_SteamAudioContext != nullptr)
    {
        if (m_ReverbInBuffer.data != nullptr)
        {
            iplAudioBufferFree(m_SteamAudioContext, &m_ReverbInBuffer);
            m_ReverbInBuffer = {};
        }
        if (m_ReverbOutBuffer.data != nullptr)
        {
            iplAudioBufferFree(m_SteamAudioContext, &m_ReverbOutBuffer);
            m_ReverbOutBuffer = {};
        }
        iplContextRelease(&m_SteamAudioContext);
    }
}
#endif

