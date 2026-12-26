// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "AcousticsSourceBufferListener.h"
#include "AcousticsSpatialReverb.h"

FAcousticsSourceBufferListener::FAcousticsSourceBufferListener(
    TSharedRef<FAcousticsSpatialReverb> Reverb, int32 NumSources) : m_Reverb(Reverb)
{
    m_SourceEnabled.SetNum(NumSources);
    for (auto& Enabled : m_SourceEnabled)
    {
        Enabled.store(false, std::memory_order_relaxed);
    }
}

void FAcousticsSourceBufferListener::SetSourceEnabled(uint32 SourceId, bool bEnabled)
{
    m_SourceEnabled[SourceId].store(bEnabled, std::memory_order_release);
}

/** AUDIO MIXER THREAD. When a source is finished and returned to the pool, this call will be called. */
void FAcousticsSourceBufferListener::OnSourceReleased(const int32 InSourceId)
{
    m_Reverb->OnReleaseSource(InSourceId);
}

/** AUDIO MIXER THREAD. New Audio buffers from the active sources enter here. */
void FAcousticsSourceBufferListener::OnNewBuffer(const ISourceBufferListener::FOnNewBufferParams& InParams)
{
    // A sound can produce several voices, and some may never receive a valid acoustics query.
    if (!m_SourceEnabled.IsValidIndex(InParams.SourceId) ||
        !m_SourceEnabled[InParams.SourceId].load(std::memory_order_acquire))
    {
        return;
    }

    check(InParams.NumChannels != 0);
    check(InParams.SampleRate == 48000);

    // We can receive multi-channel input. That input will be interleaved
    auto samplesPerSource = InParams.NumSamples / InParams.NumChannels;
    check(samplesPerSource >= 256);

    // Save this source's input buffer to be used later in spatial reverb processing
    m_Reverb->SaveInputBuffer(InParams.SourceId, InParams.AudioData, InParams.NumSamples, InParams.NumChannels);
}
