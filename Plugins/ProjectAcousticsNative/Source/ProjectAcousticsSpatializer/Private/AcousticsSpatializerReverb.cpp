// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "AcousticsSpatializerReverb.h"
#include "AcousticsSpatializerSettings.h"
#include "ProjectAcousticsSpatializer.h"
#include "Runtime/Launch/Resources/Version.h"

TAudioReverbPtr FReverbPluginFactory::CreateNewReverbPlugin(FAudioDevice* OwningDevice)
{
    FAcousticsSpatializerModule* Module = &FModuleManager::GetModuleChecked<FAcousticsSpatializerModule>("ProjectAcousticsSpatializer");
    if (Module != nullptr)
    {
        Module->RegisterAudioDevice(OwningDevice);
    }

    return TAudioReverbPtr(new FAcousticsSpatializerReverb());
}

FAcousticsSpatializerReverb::FAcousticsSpatializerReverb()
    : m_ReverbSubmix(nullptr), m_SubmixEffect(nullptr)
{
}

void FAcousticsSpatializerReverb::Initialize(const FAudioPluginInitializationParams InitializationParams)
{
}

void FAcousticsSpatializerReverb::OnInitSource(
    const uint32 SourceId, const FName& AudioComponentUserId, const uint32 NumChannels,
    UReverbPluginSourceSettingsBase* InSettings)
{
}

void FAcousticsSpatializerReverb::OnReleaseSource(const uint32 SourceId)
{
}

// Not processing per-source reverb
void FAcousticsSpatializerReverb::ProcessSourceAudio(
    const FAudioPluginSourceInputData& InputData, FAudioPluginSourceOutputData& OutputData)
{
}

void FAcousticsSpatializerReverb::ProcessMixedAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData)
{
    auto& Output = *OutData.AudioBuffer;
    auto* Spatializer = m_AcousticsSpatializerPlugin.load();
    const auto Stereo = Spatializer ? Spatializer->ConsumeHrtfOutput() : TArrayView<const float>();

    // This dedicated submix supplies the external spatializer's entire output.
    if (Stereo.IsEmpty() || Stereo.Num() != 2 * InData.NumFrames ||
        OutData.NumChannels <= 0 || Output.Num() != InData.NumFrames * OutData.NumChannels)
    {
        FMemory::Memzero(Output.GetData(), Output.Num() * sizeof(float));
        return;
    }

    if (OutData.NumChannels == 2)
    {
        FMemory::Memcpy(Output.GetData(), Stereo.GetData(), Stereo.Num() * sizeof(float));
    }
    else if (OutData.NumChannels == 1)
    {
        for (int32 Frame = 0; Frame < InData.NumFrames; ++Frame)
        {
            Output[Frame] = (Stereo[2 * Frame] + Stereo[2 * Frame + 1]) * UE_INV_SQRT_2;
        }
    }
    else
    {
        // Only the front left and right channels carry binaural audio.
        FMemory::Memzero(Output.GetData(), Output.Num() * sizeof(float));
        for (int32 Frame = 0; Frame < InData.NumFrames; ++Frame)
        {
            Output[Frame * OutData.NumChannels] = Stereo[2 * Frame];
            Output[Frame * OutData.NumChannels + 1] = Stereo[2 * Frame + 1];
        }
    }
}

FSoundEffectSubmixPtr FAcousticsSpatializerReverb::GetEffectSubmix()
{
    if (!m_SubmixEffect.IsValid())
    {
        UAcousticsSpatializerReverbSubmixPreset* ReverbPluginSubmixPreset = nullptr;
        USoundSubmix* Submix = GetSubmix();
        if (Submix->SubmixEffectChain.Num() > 0)
        {
            // if the effect chain already contains our pre-installed submix preset from the Content folder, then use it
            if (UAcousticsSpatializerReverbSubmixPreset* CurrentPreset = Cast<UAcousticsSpatializerReverbSubmixPreset>(Submix->SubmixEffectChain[0]))
            {
                ReverbPluginSubmixPreset = CurrentPreset;
            }
        }

        if (!ReverbPluginSubmixPreset)
        {
            // no submix preset found since someone deleted the asset, so generate a new one on the fly
            ReverbPluginSubmixPreset = NewObject<UAcousticsSpatializerReverbSubmixPreset>(Submix, TEXT("Project Acoustics Reverb Plugin Effect Preset"));
        }

        if (ReverbPluginSubmixPreset)
        {
            // create a instance of our submix effect that allows us to supply spatializer data to the submix pipeline
            m_SubmixEffect = USoundEffectPreset::CreateInstance<FSoundEffectSubmixInitData, FSoundEffectSubmix>(FSoundEffectSubmixInitData(), *ReverbPluginSubmixPreset);
        }

        if (ensure(m_SubmixEffect.IsValid()))
        {
            // connect reverb plugin processing method ::ProcessMixedAudio to submix processing chain
            StaticCastSharedPtr<FAcousticsSpatializerReverbSubmix, FSoundEffectSubmix, ESPMode::ThreadSafe>(m_SubmixEffect)->SetAcousticsReverbPlugin(this);
            m_SubmixEffect->SetEnabled(true);
        }
    }

    return m_SubmixEffect;
}

USoundSubmix* FAcousticsSpatializerReverb::GetSubmix()
{
    if (!m_ReverbSubmix.IsValid())
    {
        // Multiple PIE devices can coexist. Give each one its own transient submix and preset.
        const FName SubmixName = MakeUniqueObjectName(GetTransientPackage(), USoundSubmix::StaticClass(), TEXT("ProjectAcousticsReverbSubmix"));
        m_ReverbSubmix = NewObject<USoundSubmix>(GetTransientPackage(), SubmixName, RF_Transient);
        m_ReverbSubmix->bMuteWhenBackgrounded = true;
#if ENGINE_MAJOR_VERSION == 5
        m_ReverbSubmix->bAutoDisable = false;  // avoid turning off submix during silence
#endif
    }

    bool bFoundPreset = false;
    for (USoundEffectSubmixPreset* Preset : m_ReverbSubmix->SubmixEffectChain)
    {
        if (UAcousticsSpatializerReverbSubmixPreset* PluginPreset = Cast<UAcousticsSpatializerReverbSubmixPreset>(Preset))
        {
            bFoundPreset = true;
            break;
        }
    }

    if (!bFoundPreset)
    {
        m_ReverbSubmix->SubmixEffectChain.Add(NewObject<UAcousticsSpatializerReverbSubmixPreset>(m_ReverbSubmix.Get()));
    }

    return m_ReverbSubmix.Get();
}

void FAcousticsSpatializerReverb::SetAcousticsSpatializerPlugin(FAcousticsSpatializer* InAcousticsSpatializerPlugin)
{
    m_AcousticsSpatializerPlugin = InAcousticsSpatializerPlugin;
}

//==================================================================================================================================================
// FAcousticsSpatializerReverbSubmix
//==================================================================================================================================================

FAcousticsSpatializerReverbSubmix::FAcousticsSpatializerReverbSubmix()
    : m_AcousticsReverbPlugin(nullptr)
{
}

void FAcousticsSpatializerReverbSubmix::Init(const FSoundEffectSubmixInitData& InData)
{
}

void FAcousticsSpatializerReverbSubmix::OnPresetChanged()
{
}

uint32 FAcousticsSpatializerReverbSubmix::GetDesiredInputChannelCountOverride() const
{
    return 2;
}

void FAcousticsSpatializerReverbSubmix::OnProcessAudio(
    const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData)
{
    if (m_AcousticsReverbPlugin)
    {
        m_AcousticsReverbPlugin->ProcessMixedAudio(InData, OutData);
    }
}

void FAcousticsSpatializerReverbSubmix::SetAcousticsReverbPlugin(FAcousticsSpatializerReverb* InAcousticsReverbPlugin)
{
    m_AcousticsReverbPlugin = InAcousticsReverbPlugin;
}
