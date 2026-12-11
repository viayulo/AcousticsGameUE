// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
#pragma once

#ifndef ACOUSTICS_USE_STEAM_AUDIO
#define ACOUSTICS_USE_STEAM_AUDIO PLATFORM_ANDROID
#endif
#if ACOUSTICS_USE_STEAM_AUDIO
#include "HrtfApiTypes.h"
#include "phonon.h"
#else
#include "HrtfApi.h"
#endif
#include "AcousticsSourceDataOverrideSettings.h"
#include "DSP/MultichannelBuffer.h"
#include "DSP/DeinterleaveView.h"

struct FAudioPluginInitializationParams;

/**
 * Maintains connection to HrtfEngine, stores the input and output buffers in between frames and sources, and kicks off
 * the DSP processing
 */
class FAcousticsSpatialReverb
{
public:
    FAcousticsSpatialReverb();
    ~FAcousticsSpatialReverb();
    FAcousticsSpatialReverb(const FAcousticsSpatialReverb&) = delete;
    FAcousticsSpatialReverb& operator=(const FAcousticsSpatialReverb&) = delete;

    bool Initialize(const FAudioPluginInitializationParams initializationParams, ESpatialReverbQuality reverbQuality);

    int32 GetSampleRate() const
    {
#if ACOUSTICS_USE_STEAM_AUDIO
        return m_SteamAudioSettings.samplingRate;
#else
        return 48000;
#endif
    }

    void OnReleaseSource(const uint32 SourceId);

    // Return the direction of each output channel (virtual speaker) being rendered in spatial reverb
    void GetOutputChannelDirections(TArray<FVector>& directions, uint32* numOutputChannels);

    // Save a new input buffer for a source. This input will be processed on the next ProcessAllSources call
    void SaveInputBuffer(const uint32 sourceId, const float* inputBuffer, const uint32 numSamples, const uint32 numChannels);

    // When called, will run all currently saved input buffers through the spatial reverb DSP
    void ProcessAllSources();

    // Will copy out the last processed buffer for a single output channel
    bool CopyOutputChannel(uint32 outputChannelIndex, TArrayView<float> outputBuffer);

    // Send the latest HrtfAcousticParameters for a source to HrtfDsp
    bool SetHrtfParametersForSource(uint32 sourceId, const HrtfAcousticParameters* params);

private:
    // Set up the output channels and numChannels based on the current m_QualitySetting
    bool SaveOutputChannels();

    // Number of float samples to process for a buffer
    uint32_t m_HrtfFrameCount;

    uint32_t m_MaxSources = 0;

    // Saved input buffers for each source
    Audio::FMultichannelBuffer m_InputSampleBuffers;

    // Buffers for storing deinterleaved output per virtual speaker
    Audio::FMultichannelBuffer m_OutputSampleBuffers;

    // Quality setting for spatial reverb
    ESpatialReverbQuality m_QualitySetting;

    // Number of output channels for currently set spatial reverb quality
    uint32 m_NumOutputChannels;

    // Directions for each spatial reverb output channel (virtual speaker)
    TArray<FVector> m_OutputChannelDirections;

    // Whether the reverb engine and all state has been fully initialized
    bool m_IsInitialized;

    // Whether each output channel has processed audio ready to be sent out
    TArray<bool> m_HasProcessedAudio;

#if ACOUSTICS_USE_STEAM_AUDIO
    struct FSteamAudioReverbSourceState
    {
        IPLReflectionEffect ReflectionEffect = nullptr;
        float WetGainLinear = 0.0f;
        float DecayTimeSeconds = 0.5f;
        float Outdoorness = 0.0f;
        TArray<float> SpeakerGains;
        bool bHasInput = false;
        bool bHasTail = false;
    };

    void UpdateSourceSpeakerGains(
        FSteamAudioReverbSourceState& sourceState, const VectorF& arrivalDir, float angularSpreadDegrees) const;
    bool CreateReflectionEffectForSource(FSteamAudioReverbSourceState& sourceState);
    void CleanupSteamAudio();

    IPLContext m_SteamAudioContext = nullptr;
    IPLAudioSettings m_SteamAudioSettings = {};
    IPLAudioBuffer m_ReverbInBuffer = {};
    IPLAudioBuffer m_ReverbOutBuffer = {};
    TArray<FVector> m_HrtfSpeakerDirections;
    TArray<FSteamAudioReverbSourceState> m_SteamAudioSources;
#else
    // HrtfEngine specific structures for passing in the input buffers. Has pointers to m_InputSampleBuffers
    TArray<HrtfInputBuffer> m_HrtfInputBuffers;

    // Buffer for storing interleaved output directly from HrtfEngine
    Audio::FAlignedFloatBuffer m_HrtfOutputBuffer;

    // Handle to our HrtfEngine instance
    ObjectHandle m_HrtfEngine = nullptr;

    // Extra scratch buffer
    Audio::FAlignedFloatBuffer m_ScratchBuffer;
#endif

};
