// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
#include "AcousticsAudioPluginListener.h"
#include "AcousticsSourceDataOverride.h"
#include "AcousticsVirtualSpeaker.h"
#include "AudioDevice.h"
#include "Engine/World.h"
#include "ProjectAcousticsLogChannels.h"
#include "ProjectAcousticsNative.h"

void FAcousticsAudioPluginListener::OnListenerInitialize(FAudioDevice* AudioDevice, UWorld* ListenerWorld)
{
    // Only initialize if this is a game playing. Either a real game or play in editor session
    if (!IsValid(ListenerWorld) || m_ListenerWorld.Get() == ListenerWorld ||
        (ListenerWorld->WorldType != EWorldType::Game && ListenerWorld->WorldType != EWorldType::PIE))
    {
        return;
    }

    auto& Module = FModuleManager::GetModuleChecked<FProjectAcousticsNativeModule>("ProjectAcousticsNative");
    auto SourceDataOverride = Module.GetSourceDataOverride(AudioDevice);
    if (!SourceDataOverride || !SourceDataOverride->IsSpatialReverbInitialized())
    {
        // Exit early and don't spawn any virtual speakers if spatial reverb isn't being used
        return;
    }

    // Save the positions of the virtual speakers. These won't change after initialization
    m_ListenerWorld = ListenerWorld;
    uint32 NumVirtualSpeakers = 0;
    SourceDataOverride->GetSpatialReverbOutputChannelDirections(m_VirtualSpeakerPositions, &NumVirtualSpeakers);

    // Each source bus plays the effect for one output channel.
    TArray<USoundSourceBus*> sourceBuses;
    for (uint32 i = 0u; i < NumVirtualSpeakers; i++)
    {
        // Create the source bus
        sourceBuses.Add(NewObject<USoundSourceBus>());
        auto sourceBus = sourceBuses[i];
        sourceBus->bAutoDeactivateWhenSilent = true;

        // The preset gets passed onto the actual SoundEffect that does the processing, so we set the ptr and index here
        USoundEffectAcousticsVirtualSpeakerPreset* acousticsPreset = NewObject<USoundEffectAcousticsVirtualSpeakerPreset>();
        acousticsPreset->SourceDataOverridePtr = SourceDataOverride;
        acousticsPreset->SpeakerIndex = i;

        // Chain entry holds the preset
        auto chainEntry = FSourceEffectChainEntry();
        chainEntry.Preset = acousticsPreset;

        // Put the chain entry on a preset chain
        USoundEffectSourcePresetChain* presetChain = NewObject<USoundEffectSourcePresetChain>();
        presetChain->Chain.Add(chainEntry);

        // Add the preset chain to the source bus
        sourceBus->SourceEffectChain = presetChain;
    }

    uint32 speakerCnt = 1;
    // Spawn an ambient actor to host each of the source buses
    for (auto sourceBus : sourceBuses)
    {
        FName name = FName(FString::Printf(TEXT("ProjectAcousticsVirtualSpeaker%s"), *LexToString(speakerCnt++)));
        FActorSpawnParameters speakerSpawnParams;
        speakerSpawnParams.Name = name;
        speakerSpawnParams.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
        speakerSpawnParams.ObjectFlags |= RF_Transient;
        speakerSpawnParams.OverrideLevel = ListenerWorld->PersistentLevel;
        auto speaker = ListenerWorld->SpawnActor<AAmbientSound>(speakerSpawnParams);
        // Keep channel indices aligned even if an actor can't be spawned.
        m_VirtualSpeakers.Add(speaker);
        if (!IsValid(speaker))
        {
            UE_LOG(LogAcousticsNative, Warning, TEXT("Failed to spawn virtual speaker %s"), *name.ToString());
            continue;
        }
        // Label is what actually gets displayed in World Outliner
#if WITH_EDITOR
        speaker->SetActorLabel(speaker->GetName());
#endif
        auto ac = speaker->GetAudioComponent();

        // Important settings for the virtual speaker
        sourceBus->VirtualizationMode = EVirtualizationMode::Disabled;
        ac->Sound = sourceBus;
        ac->bOverrideAttenuation = true;
        ac->AttenuationOverrides.bSpatialize = true;
        ac->AttenuationOverrides.bAttenuate = false;
        ac->AttenuationOverrides.bEnableReverbSend = false;
        ac->AttenuationOverrides.bEnableOcclusion = false;
        ac->AttenuationOverrides.SpatializationAlgorithm = ESoundSpatializationAlgorithm::SPATIALIZATION_HRTF;
        ac->AttenuationOverrides.bEnableSourceDataOverride = false;

        // Activate it
        ac->Play();
    }
    UE_LOG(
        LogAcousticsNative,
        Display,
        TEXT("Spawning %s virtual speakers to render Project Acoustics Spatial Reverb"),
        *LexToString(NumVirtualSpeakers));
}

void FAcousticsAudioPluginListener::OnTick(UWorld* ListenerWorld, int32 ViewportIndex, const FTransform& ListenerTransform, float InDeltaSeconds)
{
    // OnListenerUpdated runs on the audio thread. Only touch actors here on the game thread.
    if (m_ListenerWorld.Get() != ListenerWorld)
    {
        return;
    }

    auto listenerLocation = ListenerTransform.GetLocation();

    for (int32 i = 0; i < m_VirtualSpeakers.Num(); ++i)
    {
        if (AAmbientSound* Speaker = m_VirtualSpeakers[i].Get())
        {
            Speaker->SetActorLocation(listenerLocation + m_VirtualSpeakerPositions[i]);
        }
    }
}

void FAcousticsAudioPluginListener::OnWorldChanged(FAudioDevice* AudioDevice, UWorld* ListenerWorld)
{
    if (m_ListenerWorld.Get() == ListenerWorld)
    {
        return;
    }
    m_ListenerWorld.Reset();
    m_VirtualSpeakers.Reset();
    m_VirtualSpeakerPositions.Reset();
    OnListenerInitialize(AudioDevice, ListenerWorld);
}

void FAcousticsAudioPluginListener::OnListenerShutdown(FAudioDevice* AudioDevice)
{
    if (auto* Module = FModuleManager::GetModulePtr<FProjectAcousticsNativeModule>("ProjectAcousticsNative"))
    {
        Module->UnregisterAudioDevice(AudioDevice);
    }
}
