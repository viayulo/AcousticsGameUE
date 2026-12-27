// Licensed under the MIT License.

#if WITH_DEV_AUTOMATION_TESTS

#include "AcousticsSpatializer.h"
#include "AcousticsSpatializerReverb.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAcousticsSpatializerTest, "ProjectAcoustics.Spatializer.MixerOutput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAcousticsSpatializerTest::RunTest(const FString& Parameters)
{
    FAcousticsSpatializer Spatializer;
    Spatializer.Shutdown();
    Spatializer.OnReleaseSource(0);

    FAudioPluginInitializationParams Init;
    Init.SampleRate = 48000;
    Init.NumSources = 1;
    Init.BufferLength = 512;
    Init.NumOutputChannels = 2;
    Spatializer.Initialize(Init);
    if (!TestTrue(TEXT("Initialize spatializer"), Spatializer.IsSpatializationEffectInitialized()))
    {
        return false;
    }

    FAcousticsSpatializerReverb Reverb;
    FAcousticsSpatializerReverb OtherDevice;
    TestTrue(TEXT("Separate submix per device"), Reverb.GetSubmix() != OtherDevice.GetSubmix());
    Reverb.SetAcousticsSpatializerPlugin(&Spatializer);

    FSpatializationParams Position;
    Position.EmitterPosition = FVector(0, 0, -1);
    Position.Distance = 100;
    TestEqual(TEXT("UE mixer forward stays in front in HRTF space"), EmitterDirectionToHrtf(Position.EmitterPosition).z, -1.0f);
    TestEqual(TEXT("UE mixer up maps to HRTF up"), EmitterDirectionToHrtf(FVector(1, 0, 0)).y, 1.0f);
    Audio::FAlignedFloatBuffer Input;
    Input.SetNumZeroed(Init.BufferLength);
    Input[0] = 1.0f;
    FAudioPluginSourceInputData Voice{};
    Voice.SpatializationParams = &Position;
    Voice.AudioBuffer = &Input;
    Voice.NumChannels = 1;
    FAudioPluginSourceOutputData Unused;
    Spatializer.OnInitSource(0, NAME_None, nullptr);

    Audio::FAlignedFloatBuffer Output;
    FSoundEffectSubmixInputData InData;
    InData.NumFrames = Init.BufferLength;
    for (int32 Channels : {1, 2, 6})
    {
        Spatializer.ProcessAudio(Voice, Unused);
        Spatializer.OnAllSourcesProcessed();
        Output.Init(1.0f, Init.BufferLength * Channels);
        FSoundEffectSubmixOutputData OutData{&Output, Channels};
        Reverb.ProcessMixedAudio(InData, OutData);

        float Energy = 0;
        float SurroundEnergy = 0;
        for (int32 Index = 0; Index < Output.Num(); ++Index)
        {
            Energy += FMath::Square(Output[Index]);
            if (Index % Channels >= 2)
            {
                SurroundEnergy += FMath::Square(Output[Index]);
            }
        }
        TestTrue(TEXT("Render the impulse"), Energy > 0 && FMath::IsFinite(Energy));
        TestEqual(TEXT("Unused output channels are silent"), SurroundEnergy, 0.0f);
        Reverb.ProcessMixedAudio(InData, OutData);
        TestFalse(TEXT("No replay of consumed audio"), Output.ContainsByPredicate([](float Value) { return Value != 0; }));
    }

    Input.Pop();
    Spatializer.ProcessAudio(Voice, Unused);
    Spatializer.OnAllSourcesProcessed();
    TestTrue(TEXT("Reject a truncated input buffer"), Spatializer.ConsumeHrtfOutput().IsEmpty());
    Spatializer.OnReleaseSource(0);
    Spatializer.Shutdown();
    TestFalse(TEXT("Reset initialized state"), Spatializer.IsSpatializationEffectInitialized());
    return true;
}

#endif
