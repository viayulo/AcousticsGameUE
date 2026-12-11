// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.
// The Project Acoustics module

#include "ProjectAcousticsNative.h"
#include "AcousticsSourceDataOverride.h"
#include "AcousticsSourceDataOverrideSettings.h"
#include "AcousticsParameterInterface.h"
#include "AcousticsAudioPluginListener.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "ProjectAcousticsLogChannels.h"

#define LOCTEXT_NAMESPACE "FProjectAcousticsNativeModule"

// update loading path when more platforms are supported
constexpr auto c_HrtfDspThirdPartyPath = TEXT("Source/ThirdParty/Win64/Release/HrtfDsp.dll");
constexpr auto c_SteamAudioThirdPartyPath = TEXT("Source/ThirdParty/Win64/SteamAudio/phonon.dll");

TAudioSourceDataOverridePtr FSourceDataOverridePluginFactory::CreateNewSourceDataOverridePlugin(FAudioDevice* OwningDevice)
{
    auto& Module = FModuleManager::GetModuleChecked<FProjectAcousticsNativeModule>("ProjectAcousticsNative");
    auto SourceDataOverride = MakeShared<FAcousticsSourceDataOverride>(OwningDevice->DeviceID);
    Module.RegisterAudioDevice(OwningDevice, SourceDataOverride);
    return SourceDataOverride;
}

IAudioPluginFactory* FProjectAcousticsNativeModule::GetPluginFactory(EAudioPlugin PluginType)
{
    switch (PluginType)
    {
    case EAudioPlugin::SOURCEDATAOVERRIDE:
        return &SourceDataOverridePluginFactory;
    default:
        return nullptr;
    }
}

void FProjectAcousticsNativeModule::RegisterAudioDevice(
    FAudioDevice* AudioDeviceHandle, TSharedRef<FAcousticsSourceDataOverride> SourceDataOverride)
{
    if (!GetSourceDataOverride(AudioDeviceHandle))
    {
        // Spawn a listener for each audio device
        TAudioPluginListenerPtr NewAcousticsAudioPluginListener = TAudioPluginListenerPtr(new FAcousticsAudioPluginListener());
        AudioDeviceHandle->RegisterPluginListener(NewAcousticsAudioPluginListener);
    }
    RegisteredAudioDevices.Add(AudioDeviceHandle, SourceDataOverride);
}

TSharedPtr<FAcousticsSourceDataOverride> FProjectAcousticsNativeModule::GetSourceDataOverride(
    FAudioDevice* AudioDeviceHandle) const
{
    return RegisteredAudioDevices.FindRef(AudioDeviceHandle).Pin();
}

void FProjectAcousticsNativeModule::UnregisterAudioDevice(FAudioDevice* AudioDeviceHandle)
{
    RegisteredAudioDevices.Remove(AudioDeviceHandle);
}

void FProjectAcousticsNativeModule::StartupModule()
{
    AcousticsParameterInterface::RegisterInterface();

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
            UE_LOG(LogAcousticsNative, Error, TEXT("%s not found!"), DllName);
            return;
        }
    }
#elif PLATFORM_ANDROID
    // Steam Audio (libphonon.so) is packaged and loaded via ProjectAcousticsNative_APL.xml on Android
#else
    UE_LOG(
        LogAcousticsNative,
        Error,
        TEXT("Unsupported Platform. Supported platforms are WINDOWS and ANDROID"));
    return;
#endif
    IModularFeatures::Get().RegisterModularFeature(FSourceDataOverridePluginFactory::GetModularFeatureName(), &SourceDataOverridePluginFactory);
}

void FProjectAcousticsNativeModule::ShutdownModule()
{
    IModularFeatures::Get().UnregisterModularFeature(FSourceDataOverridePluginFactory::GetModularFeatureName(), &SourceDataOverridePluginFactory);
    RegisteredAudioDevices.Reset();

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

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FProjectAcousticsNativeModule, ProjectAcousticsNative)
