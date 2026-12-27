// Licensed under the MIT License.

#include "AcousticsSourceBufferSubsystem.h"
#include "AcousticsSourceDataOverride.h"
#include "ActiveSound.h"
#include "ProjectAcousticsNative.h"
#include "Sound/SoundCue.h"

bool UAcousticsSourceBufferSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
    // In UE 5.6+ game builds the mixer only reads the listener at voice initialization.
    return !WITH_EDITOR && UE_VERSION_NEWER_THAN_OR_EQUAL(5, 6, 0) &&
           GetDefault<UAcousticsSourceDataOverrideSettings>()->ReverbType == EAcousticsReverbType::SpatialReverb &&
           Super::ShouldCreateSubsystem(Outer);
}

void UAcousticsSourceBufferSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);

    auto& Module = FModuleManager::GetModuleChecked<FProjectAcousticsNativeModule>("ProjectAcousticsNative");
    if (auto SourceDataOverride = Module.GetSourceDataOverride(GetAudioDeviceHandle().GetAudioDevice()))
    {
        Listener = SourceDataOverride->GetSourceBufferListener();
    }
}

void UAcousticsSourceBufferSubsystem::Deinitialize()
{
    Listener.Reset();
    Super::Deinitialize();
}

#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 6, 0)
void UAcousticsSourceBufferSubsystem::NotifyActiveSoundCreated(FActiveSound& ActiveSound)
{
    // Respect a listener supplied by the component or carried over from a virtualized sound.
    if (!Listener || ActiveSound.SourceBufferListener)
    {
        return;
    }

    // Sound Cue attenuation nodes can enable the override later, while parsing individual waves.
    if (ActiveSound.AttenuationSettings.bEnableSourceDataOverride || Cast<USoundCue>(ActiveSound.GetSound()))
    {
        ActiveSound.SetSourceListener(Listener, false);
    }
}
#endif
