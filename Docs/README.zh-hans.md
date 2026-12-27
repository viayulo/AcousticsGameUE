# Unreal Engine 版 Project Acoustics 示例项目

[English](../README.md) | [日本語](README.ja.md) | [한국어](README.ko.md) | **简体中文** | [繁體中文](README.zh-hant.md)

> [!IMPORTANT]
>
> 本项目需要 `Git LFS` 才能正常运行。以 ZIP 格式下载仓库可能会导致部分资源缺失或损坏。
>
> 请从 [Releases](https://github.com/viayulo/AcousticsGameUE/releases) 下载**示例项目**。

本示例项目用于在 Unreal Engine 5 中评估 Project Acoustics 插件。

如需更多**文档**和**烘焙工具**，请参阅 [ProjectAcoustics](https://github.com/viayulo/ProjectAcoustics)。

## 分支

- **`main`** 仅修复了原版 Project Acoustics 项目中的错误和编译问题。
- **`libphonon`** 在 Android 平台上将 `ProjectAcousticsSpatializer` 和 `ProjectAcousticsNative` 使用的 Microsoft `libHrtfDsp.so`（4 KB 对齐）替换为 Steam Audio 的 `libphonon.so`（16 KB 对齐）。在 Windows 上也可以通过构建选项手动启用此替换。

<details>

<summary>如何在 Windows 上启用 <code>libphonon</code></summary>

1. 在 `ProjectAcousticsNative.Build.cs` 和 `ProjectAcousticsSpatializer.Build.cs` 两个文件中，将构建选项都改为以下设置。

   ```csharp
   bool bUseSteamAudioOnWindows = true;
   ```

2. 重新构建项目。

</details>

## 安装插件

1. 从 [GitHub Releases](https://github.com/viayulo/AcousticsGameUE/releases) 下载**插件**。
2. 解压后，将插件文件夹放入以下两个目录之一。
    - 项目级安装使用 `<YourProject>/Plugins/`
    - 引擎级安装使用 `<EngineRoot>/Engine/Plugins/Marketplace/`

> [!NOTE]
>
> 最新发布的插件不保证兼容旧版引擎。
>
> 如果使用旧版引擎，可能需要修改源代码来解决兼容性问题。也可以考虑使用与当前引擎版本匹配的旧版插件。

## 已知问题及解决方法

<details>

<summary>非编辑器构建中 Spatial Reverb 没有声音（已在插件版本 2022.1.426+community.9 及更高版本中修复）</summary>

> **受影响的引擎版本**为 5.6 及更高版本。
>
> **请针对游戏的构建目标重新编译更新后的 Project Acoustics 插件，然后重新打包游戏。** 无需修改引擎源代码。
>
> 在 UE 5.6 及更高版本中，混音器创建音频播放实例（Voice）时会复制音源缓冲区监听器。只有编辑器会在播放期间更新这份副本。修复后的插件会在 Voice 初始化之前，在 `NotifyActiveSoundCreated` 中注册监听器，并在音源获得有效的声学参数后将音频发送到 Spatial Reverb。

</details>

<details>

<summary>在非编辑器构建中使用 <code>Spatial Reverb</code> 时，<code>Initialize</code> 方法会被调用两次，导致生成的虚拟扬声器数量翻倍</summary>

> **受影响的引擎版本**为 5.7 及更早版本（已在 5.8 中修复）。
>
> **解决方法（需要从源代码构建引擎）**
>
> 打开 `Engine/Source/Runtime/Engine/Private/AudioDevice.cpp`，在 `FAudioDevice::SetListener()` 函数中将 `Listeners` 替换为 `ListenerProxies`，如下所示。
>
> ```cpp
> // World change event triggered on change in world of existing listener.
> if (InViewportIndex < ListenerProxies.Num())
> {
>     if (ListenerProxies[InViewportIndex].WorldID != WorldID)
>     {
> ```

</details>
