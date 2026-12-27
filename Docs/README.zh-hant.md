# Unreal Engine 版 Project Acoustics 範例專案

[English](../README.md) | [日本語](README.ja.md) | [한국어](README.ko.md) | [简体中文](README.zh-hans.md) | **繁體中文**

> [!IMPORTANT]
>
> 本專案需要 `Git LFS` 才能正常運作。若將儲存庫下載為 ZIP 壓縮檔，部分資產可能會遺失或損毀。
>
> 請從 [Releases](https://github.com/viayulo/AcousticsGameUE/releases) 下載**範例專案**。

本範例專案可用來在 Unreal Engine 5 中評估 Project Acoustics 外掛程式。

如需更多**文件**和**烘焙工具**，請參閱 [ProjectAcoustics](https://github.com/viayulo/ProjectAcoustics)。

## 分支

- **`main`** 僅修正了原版 Project Acoustics 專案中的錯誤和編譯問題。
- **`libphonon`** 在 Android 平台上將 `ProjectAcousticsSpatializer` 和 `ProjectAcousticsNative` 使用的 Microsoft `libHrtfDsp.so`（4 KB 對齊）替換為 Steam Audio 的 `libphonon.so`（16 KB 對齊）。在 Windows 上也可以透過建置選項手動啟用這項變更。

<details>

<summary>如何在 Windows 上啟用 <code>libphonon</code></summary>

1. 在 `ProjectAcousticsNative.Build.cs` 和 `ProjectAcousticsSpatializer.Build.cs` 兩個檔案中，將建置選項都改為以下設定。

   ```csharp
   bool bUseSteamAudioOnWindows = true;
   ```

2. 重新建置專案。

</details>

## 安裝外掛程式

1. 從 [GitHub Releases](https://github.com/viayulo/AcousticsGameUE/releases) 下載**外掛程式**。
2. 解壓縮後，將外掛程式資料夾放入下列其中一個目錄。
    - 安裝到專案時，使用 `<YourProject>/Plugins/`
    - 安裝到引擎時，使用 `<EngineRoot>/Engine/Plugins/Marketplace/`

> [!NOTE]
>
> 最新發布的外掛程式不保證與舊版引擎相容。
>
> 如果使用舊版引擎，可能需要修改原始碼來解決相容性問題。也可以考慮使用與目前引擎版本相符的舊版外掛程式。

## 已知問題與解決方法

<details>

<summary>在非編輯器版本中，Spatial Reverb 沒有聲音（已於外掛程式 2022.1.426+community.9 及後續版本中修正）</summary>

> **受影響的引擎版本**為 5.6 及後續版本。
>
> **請針對遊戲的建置目標重新編譯更新後的 Project Acoustics 外掛程式，然後重新封裝遊戲。** 無需修改引擎原始碼。
>
> 在 UE 5.6 及後續版本中，混音器建立音訊播放實例（Voice）時會複製音源緩衝區監聽器。只有編輯器會在播放期間更新這份複本。修正後的外掛程式會在 Voice 初始化之前，於 `NotifyActiveSoundCreated` 中註冊監聽器，並在音源取得有效的聲學參數後將音訊傳送至 Spatial Reverb。

</details>

<details>

<summary>在非編輯器版本中使用 <code>Spatial Reverb</code> 時，<code>Initialize</code> 方法會被呼叫兩次，導致產生的虛擬喇叭數量加倍</summary>

> **受影響的引擎版本**為 5.7 及更早版本（已於 5.8 修正）。
>
> **解決方法（需要從原始碼建置引擎）**
>
> 開啟 `Engine/Source/Runtime/Engine/Private/AudioDevice.cpp`，在 `FAudioDevice::SetListener()` 函式中將 `Listeners` 替換為 `ListenerProxies`，如下所示。
>
> ```cpp
> // World change event triggered on change in world of existing listener.
> if (InViewportIndex < ListenerProxies.Num())
> {
>     if (ListenerProxies[InViewportIndex].WorldID != WorldID)
>     {
> ```

</details>
