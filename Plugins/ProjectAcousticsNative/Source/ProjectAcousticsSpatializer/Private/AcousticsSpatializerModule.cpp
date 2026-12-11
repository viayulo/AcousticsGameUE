// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

#include "ProjectAcousticsSpatializer.h"
#include "EngineUtils.h"
#include <Features/IModularFeatures.h>
#include <Interfaces/IPluginManager.h>

IMPLEMENT_MODULE(FAcousticsSpatializerModule, ProjectAcousticsSpatializer)

void FAcousticsSpatializerModule::StartupModule()
{
#if PLATFORM_WINDOWS
    if (m_HrtfDspDll == nullptr)
    {
        // RuntimeDependencies stages the DLL next to the game executable.
        constexpr auto DllName = ACOUSTICS_USE_STEAM_AUDIO ? TEXT("phonon.dll") : TEXT("HrtfDsp.dll");
        constexpr auto PluginPath = ACOUSTICS_USE_STEAM_AUDIO ? c_SteamAudioThirdPartyPath : c_HrtfDspThirdPartyPath;
        const FString LibraryPath = FPlatformProperties::RequiresCookedData()
            ? FPaths::Combine(FPlatformProcess::BaseDir(), DllName)
            : FPaths::Combine(IPluginManager::Get().FindPlugin("ProjectAcoustics")->GetBaseDir(), PluginPath);
        m_HrtfDspDll = FPlatformProcess::GetDllHandle(*LibraryPath);
        if (m_HrtfDspDll == nullptr)
        {
            UE_LOG(LogProjectAcousticsSpatializer, Error, TEXT("%s not found!"), DllName);
            return;
        }
    }
#elif PLATFORM_ANDROID
    // Steam Audio (libphonon.so) is packaged and loaded via ProjectAcousticsSpatializer_APL.xml on Android
#else
    UE_LOG(
        LogProjectAcousticsSpatializer,
        Error,
        TEXT("Unsupported Platform. Supported platforms are WINDOWS and ANDROID"));
    return;
#endif
    IModularFeatures::Get().RegisterModularFeature(
        FSpatializationPluginFactory::GetModularFeatureName(), &m_SpatializationPluginFactory);
    IModularFeatures::Get().RegisterModularFeature(
        FReverbPluginFactory::GetModularFeatureName(), &m_ReverbPluginFactory);
}

void FAcousticsSpatializerModule::ShutdownModule()
{
    IModularFeatures::Get().UnregisterModularFeature(
        FReverbPluginFactory::GetModularFeatureName(), &m_ReverbPluginFactory);
    IModularFeatures::Get().UnregisterModularFeature(
        FSpatializationPluginFactory::GetModularFeatureName(), &m_SpatializationPluginFactory);
    m_RegisteredAudioDevices.Reset();

#if PLATFORM_WINDOWS
    if (m_HrtfDspDll)
    {
        // Free the dll handle after we are done with it.  This will typically happen when the editor is shut down and the plugins
        // are unloaded.  If the Dll is freed after exiting PIE mode, the editor will continue to dispatch callbacks to the spatializer
        // and SDO plugins, which will cause a crash when HRTF processing is active and the Dll is unloaded.
        FPlatformProcess::FreeDllHandle(m_HrtfDspDll);
        m_HrtfDspDll = nullptr;
    }
#endif
}

IAudioPluginFactory* FAcousticsSpatializerModule::GetPluginFactory(EAudioPlugin PluginType)
{
    switch (PluginType)
    {
    case EAudioPlugin::SPATIALIZATION:
        return &m_SpatializationPluginFactory;
    case EAudioPlugin::REVERB:
        return &m_ReverbPluginFactory;
    default:
        return nullptr;
    }
}

void FAcousticsSpatializerModule::RegisterAudioDevice(FAudioDevice* AudioDeviceHandle)
{
    if (!m_RegisteredAudioDevices.Contains(AudioDeviceHandle))
    {
        // Spawn a listener for each audio device
        TAudioPluginListenerPtr NewAcousticsSpatializerPluginListener = TAudioPluginListenerPtr(new FAcousticsSpatializerPluginListener());
        AudioDeviceHandle->RegisterPluginListener(NewAcousticsSpatializerPluginListener);

        m_RegisteredAudioDevices.Add(AudioDeviceHandle);
    }
}

void FAcousticsSpatializerModule::UnregisterAudioDevice(FAudioDevice* AudioDeviceHandle)
{
    m_RegisteredAudioDevices.Remove(AudioDeviceHandle);
    UE_LOG(LogProjectAcousticsSpatializer, Log, TEXT("Audio Device unregistered from Project Acoustics"));
}
