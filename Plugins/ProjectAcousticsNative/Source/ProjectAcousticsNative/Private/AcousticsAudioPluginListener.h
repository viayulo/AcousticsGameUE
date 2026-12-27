// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
#pragma once
#include "IAudioExtensionPlugin.h"
#include "Sound/AmbientSound.h"

/**
 * Responsible for spawning virtual speakers and maintaining their position around the listener
 */
class FAcousticsAudioPluginListener : public IAudioPluginListener
{
public:
    //~ Begin IAudioPluginListener
    virtual void OnListenerInitialize(FAudioDevice* AudioDevice, UWorld* ListenerWorld) override;
    virtual void OnTick(UWorld* ListenerWorld, int32 ViewportIndex, const FTransform& ListenerTransform, float InDeltaSeconds) override;
    virtual void OnListenerShutdown(FAudioDevice* AudioDevice) override;
    virtual void OnWorldChanged(FAudioDevice* AudioDevice, UWorld* ListenerWorld) override;
    //~ End IAudioPluginListener

private:
    // The ambient sound actors representing each virtual speaker
    TWeakObjectPtr<UWorld> m_ListenerWorld;
    TArray<TWeakObjectPtr<AAmbientSound>> m_VirtualSpeakers;

    // Array of directions to each virtual speaker
    TArray<FVector> m_VirtualSpeakerPositions;
};
