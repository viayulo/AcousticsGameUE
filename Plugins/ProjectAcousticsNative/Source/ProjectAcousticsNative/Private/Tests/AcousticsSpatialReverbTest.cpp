// Licensed under the MIT License.

#if WITH_DEV_AUTOMATION_TESTS

#include "AcousticsSourceBufferListener.h"
#include "AcousticsSpatialReverb.h"
#include "IAudioExtensionPlugin.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAcousticsSpatialReverbTest, "ProjectAcoustics.SpatialReverb.SourceBuffers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAcousticsSpatialReverbTest::RunTest(const FString& Parameters)
{
    FAudioPluginInitializationParams Init;
    Init.NumSources = 2;
    Init.SampleRate = 48000;
    Init.BufferLength = 1024;

    for (auto Quality : {ESpatialReverbQuality::Good, ESpatialReverbQuality::Best})
    {
        auto Reverb = MakeShared<FAcousticsSpatialReverb>();
        if (!TestTrue(TEXT("Initialize reverb"), Reverb->Initialize(Init, Quality)))
        {
            return false;
        }

        TArray<FVector> Directions;
        uint32 Channels = 0;
        Reverb->GetOutputChannelDirections(Directions, &Channels);
        TestEqual(TEXT("Virtual speaker count"), Channels, Quality == ESpatialReverbQuality::Good ? 3u : 12u);

        FAcousticsSourceBufferListener Listener(Reverb, Init.NumSources);
        ISourceBufferListener& Mixer = Listener;
        Audio::FAlignedFloatBuffer Input;
        Input.SetNumZeroed(Init.BufferLength * 2);
        Input[0] = 1.0f;
        ISourceBufferListener::FOnNewBufferParams Block;
        Block.AudioData = Input.GetData();
        Block.NumChannels = 2;
        Block.NumSamples = Input.Num();
        Block.SourceId = 1;
        Block.SampleRate = Init.SampleRate;

        HrtfAcousticParameters Params{};
        Params.Wet.DecayTimeSeconds = 1.0f;
        Params.Wet.AngularSpreadDegrees = 360.0f;
        Params.Wet.WorldLockedArrivalDirection = VectorF(0, 0, -1);
        TestTrue(TEXT("Apply acoustic parameters"), Reverb->SetHrtfParametersForSource(1, &Params));

        TArray<float> Output;
        Output.SetNumZeroed(Init.BufferLength);
        Mixer.OnNewBuffer(Block);
        Reverb->ProcessAllSources();
        TestFalse(TEXT("Inactive source is silent"), Reverb->CopyOutputChannel(0, Output));

        Listener.SetSourceEnabled(1, true);
        Block.NumSamples -= 2;
        Mixer.OnNewBuffer(Block);
        Reverb->ProcessAllSources();
        TestFalse(TEXT("Reject short input"), Reverb->CopyOutputChannel(0, Output));

        Block.NumSamples = Input.Num();
        Mixer.OnNewBuffer(Block);
        Mixer.OnSourceReleased(1);
        Reverb->ProcessAllSources();
        TestFalse(TEXT("Discard pending input on release"), Reverb->CopyOutputChannel(0, Output));

        Mixer.OnNewBuffer(Block);
        Reverb->ProcessAllSources();
        TestFalse(TEXT("Reject missing speaker"), Reverb->CopyOutputChannel(Channels, Output));
        TestFalse(TEXT("Reject short output"), Reverb->CopyOutputChannel(1, MakeArrayView(Output.GetData(), 1)));
        TestTrue(TEXT("Deliver full speaker block"), Reverb->CopyOutputChannel(0, Output));
        TestFalse(TEXT("Consume a block only once"), Reverb->CopyOutputChannel(0, Output));
    }
    return true;
}

#endif
