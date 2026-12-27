// Licensed under the MIT License.

#pragma once

#include "ActiveSoundUpdateInterface.h"
#include "Audio.h"
#include "Misc/EngineVersionComparison.h"
#include "Subsystems/AudioEngineSubsystem.h"
#include "AcousticsSourceBufferSubsystem.generated.h"

// Installs the spatial reverb listener before the mixer creates a voice.
UCLASS()
class UAcousticsSourceBufferSubsystem final : public UAudioEngineSubsystem, public IActiveSoundUpdateInterface
{
    GENERATED_BODY()

public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
#if UE_VERSION_NEWER_THAN_OR_EQUAL(5, 6, 0)
    virtual void NotifyActiveSoundCreated(FActiveSound& ActiveSound) override;
#endif

private:
    FSharedISourceBufferListenerPtr Listener;
};
