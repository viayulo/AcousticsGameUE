// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#pragma once

#include "Audio.h"
#include <atomic>

class FAcousticsSpatialReverb;

// One listener per device. The mixer supplies the voice ID with each buffer.
class FAcousticsSourceBufferListener final : public ISourceBufferListener
{
public:
    FAcousticsSourceBufferListener(TSharedRef<FAcousticsSpatialReverb> Reverb, int32 NumSources);
    void SetSourceEnabled(uint32 SourceId, bool bEnabled);

private:
    //~ Begin ISourceBufferListener
    void OnNewBuffer(const ISourceBufferListener::FOnNewBufferParams& InParams) override;
    void OnSourceReleased(const int32 SourceId) override;
    //~ End ISourceBufferListener

    TSharedRef<FAcousticsSpatialReverb> m_Reverb;

    // Written by the audio thread and read by mixer workers. Never resized during playback.
    TArray<std::atomic<bool>> m_SourceEnabled;
};
