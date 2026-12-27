// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "AcousticsVirtualSpeaker.h"
#include "Logging/LogMacros.h"

void FSoundEffectAcousticsVirtualSpeaker::Init(const FSoundEffectSourceInitData& InitData)
{
    OnPresetChanged();
}

void FSoundEffectAcousticsVirtualSpeaker::OnPresetChanged()
{
    m_SourceDataOverridePtr.Reset();
    if (const auto* SpeakerPreset = Cast<USoundEffectAcousticsVirtualSpeakerPreset>(Preset.Get()))
    {
        m_SourceDataOverridePtr = SpeakerPreset->SourceDataOverridePtr;
        m_SpeakerIndex = SpeakerPreset->SpeakerIndex;
    }
}

void FSoundEffectAcousticsVirtualSpeaker::ProcessAudio(const FSoundEffectSourceInputData& InData, float* OutAudioBufferData)
{
    auto SourceDataOverride = m_SourceDataOverridePtr.Pin();
    if (!SourceDataOverride ||
        !SourceDataOverride->CopySpatialReverbOutputBuffer(m_SpeakerIndex, MakeArrayView(OutAudioBufferData, InData.NumSamples)))
    {
        FMemory::Memzero(OutAudioBufferData, InData.NumSamples * sizeof(float));
    }
}
