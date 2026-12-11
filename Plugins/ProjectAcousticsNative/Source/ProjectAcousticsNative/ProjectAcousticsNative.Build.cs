// Copyright (c) 2022 Microsoft Corporation. All rights reserved.
// Licensed under the MIT License.

using UnrealBuildTool;
using System.IO;

public class ProjectAcousticsNative : ModuleRules
{
    public ProjectAcousticsNative(ReadOnlyTargetRules Target) : base(Target)
    {
#if (ENABLE_DEBUGGING)
        PCHUsage = ModuleRules.PCHUsageMode.Default;
        OptimizeCode = CodeOptimization.InShippingBuildsOnly;
#else
        PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;
#endif

        PublicIncludePaths.AddRange([
            "Runtime/Engine",
            "Runtime/Core"
        ]);

        PrivateIncludePaths.AddRange([
            // ... add other private include paths required here ...
            "ProjectAcousticsNative/Public",
            "ProjectAcousticsNative/Private"
        ]);

        PublicDependencyModuleNames.AddRange([
            "AudioExtensions",
            "Core",
            "ProjectAcoustics",
            "CoreUObject",
            "Engine",
            "Projects",
            "MetasoundFrontend",
            "MetasoundGraphCore"
        ]);

        PrivateDependencyModuleNames.AddRange([
            "Core",
            "CoreUObject",
            "Engine",
            "AudioMixer",
            "SignalProcessing"
        ]);

        DynamicallyLoadedModuleNames.AddRange([]);

        var thirdPartyDir = Path.GetFullPath(Path.Combine(PluginDirectory, "Source/ThirdParty"));
        // fix up include path that is needed for HrtfApiTypes.h and phonon.h
        PublicIncludePaths.Add(Path.Combine(thirdPartyDir, "Include"));

        // Set to true to use Steam Audio (phonon.dll / phonon.lib) instead of HrtfDsp on Windows (Win64).
        // Android always uses Steam Audio (libphonon.so).
        bool bUseSteamAudioOnWindows = false;

        // Go find the right libs to link based on target platform and config
        // Assume release to start
        string configuration = "Release";
        string arch = "";
        string hrtfDspLibName = "HrtfDsp.lib";
        string hrtfDspDllName = "HrtfDsp.dll";

        // Override release only if running debug target with debug crt
        // change bDebugBuildsActuallyUseDebugCRT to true in BuildConfiguration.cs to actually link debug binaries
        if (Target.Configuration == UnrealTargetConfiguration.Debug && Target.bDebugBuildsActuallyUseDebugCRT)
        {
            configuration = "Debug";
        }

        // Validate that the target platform is supported in both the Project Acoustics Spatializer and UE version used
        string[] supportedPlatforms = { "Android", "Win64", "WinGDK", "XboxOneGDK", "XSX" };
        if (System.Array.IndexOf(supportedPlatforms, Target.Platform.ToString()) == -1 ||
            System.Array.IndexOf(UnrealTargetPlatform.GetValidPlatformNames(), Target.Platform.ToString()) == -1)
        {
            throw new System.Exception(string.Format("Target platform {0} is not supported", Target.Platform.ToString()));
        }

        bool bUseSteamAudio = (Target.Platform == UnrealTargetPlatform.Android) ||
                              (bUseSteamAudioOnWindows && Target.Platform == UnrealTargetPlatform.Win64);
        PublicDefinitions.Add(string.Format("ACOUSTICS_USE_STEAM_AUDIO={0}", bUseSteamAudio ? 1 : 0));

        // Android uses Steam Audio (libphonon.so) instead of HrtfDsp
        if (Target.Platform == UnrealTargetPlatform.Android)
        {
            string PluginPath = Utils.MakePathRelativeTo(ModuleDirectory, Target.RelativeEnginePath);
            AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(PluginPath, "ProjectAcousticsNative_APL.xml"));

            string phononLibName = "libphonon.so";

            PublicAdditionalLibraries.Add(Path.Combine(thirdPartyDir, "Android", "arm64-v8a", phononLibName));
            PublicAdditionalLibraries.Add(Path.Combine(thirdPartyDir, "Android", "armeabi-v7a", phononLibName));
            PublicAdditionalLibraries.Add(Path.Combine(thirdPartyDir, "Android", "x86", phononLibName));
            PublicAdditionalLibraries.Add(Path.Combine(thirdPartyDir, "Android", "x86_64", phononLibName));
        }
        else if (bUseSteamAudio)
        {
            string steamAudioWinDir = Path.Combine(thirdPartyDir, "Win64", "SteamAudio");
            string phononLibName = "phonon.lib";
            string phononDllName = "phonon.dll";

            PublicAdditionalLibraries.Add(Path.Combine(steamAudioWinDir, phononLibName));
            PublicDelayLoadDLLs.Add(phononDllName);
            RuntimeDependencies.Add(Path.Combine("$(TargetOutputDir)", phononDllName), Path.Combine(steamAudioWinDir, phononDllName));
        }
        else
        {
            // Directory name maps directly to Target.Platform value
            arch = Target.Platform.ToString();

            var thirdPartyLibPath = Path.Combine(Path.Combine(thirdPartyDir, arch), configuration);
            PublicAdditionalLibraries.Add(Path.Combine(thirdPartyLibPath, hrtfDspLibName));
            PublicDelayLoadDLLs.Add(hrtfDspDllName);
            RuntimeDependencies.Add(Path.Combine("$(TargetOutputDir)", hrtfDspDllName), Path.Combine(thirdPartyDir, "Win64", configuration, hrtfDspDllName));
        }
    }
}