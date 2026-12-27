# Unreal Engine 向け Project Acoustics サンプルプロジェクト

[English](../README.md) | **日本語** | [한국어](README.ko.md) | [简体中文](README.zh-hans.md) | [繁體中文](README.zh-hant.md)

> [!IMPORTANT]
>
> このプロジェクトを正常に動作させるには `Git LFS` が必要です。リポジトリを ZIP 形式でダウンロードすると、一部のアセットが欠落したり破損したりする場合があります。
>
> **サンプルプロジェクト**は [Releases](https://github.com/viayulo/AcousticsGameUE/releases) からダウンロードしてください。

Unreal Engine 5 で Project Acoustics プラグインを評価するためのサンプルプロジェクトです。

追加の**ドキュメント**や**ベイクツール**については、[ProjectAcoustics](https://github.com/viayulo/ProjectAcoustics) を参照してください。

## ブランチ

- **`main`** では、オリジナルの Project Acoustics プロジェクトにバグとコンパイルエラーの修正のみを加えています。
- **`libphonon`** では、Android 版の `ProjectAcousticsSpatializer` と `ProjectAcousticsNative` の両方で、Microsoft の `libHrtfDsp.so`（4 KB アライメント）を Steam Audio の `libphonon.so`（16 KB アライメント）に置き換えています。Windows でもビルド設定でこの変更を有効にできます。

<details>

<summary>Windows で <code>libphonon</code> を有効にする方法</summary>

1. `ProjectAcousticsNative.Build.cs` と `ProjectAcousticsSpatializer.Build.cs` の両方で、ビルド設定を次のように変更します。

   ```csharp
   bool bUseSteamAudioOnWindows = true;
   ```

2. プロジェクトをリビルドします。

</details>

## プラグインのインストール

1. [GitHub Releases](https://github.com/viayulo/AcousticsGameUE/releases) から**プラグイン**をダウンロードします。
2. アーカイブを展開し、プラグインのフォルダを次のいずれかに配置します。
    - プロジェクト単位で使用する場合は `<YourProject>/Plugins/`
    - エンジン単位で使用する場合は `<EngineRoot>/Engine/Plugins/Marketplace/`

> [!NOTE]
>
> 最新リリースと旧バージョンのエンジンとの互換性は保証されていません。
>
> 旧バージョンのエンジンを使用している場合は、互換性の問題を解決するためにソースコードの変更が必要になることがあります。お使いのエンジンに対応する過去のリリースの利用もご検討ください。

## 既知の問題と対処方法

<details>

<summary>エディタ以外のビルドで Spatial Reverb の音が出ない（プラグインのバージョン 2022.1.426+community.9 以降で修正済み）</summary>

> **影響を受けるエンジンのバージョン**は 5.6 以降です。
>
> **更新済みの Project Acoustics プラグインをゲームターゲット向けにリビルドし、ゲームを再度パッケージ化してください。** エンジンのソースコードを変更する必要はありません。
>
> UE 5.6 以降では、ミキサーがボイスを作成するときにソースバッファのリスナーがコピーされます。再生中にこのコピーが更新されるのはエディタ内だけです。修正後のプラグインは、ボイスの初期化前に `NotifyActiveSoundCreated` でリスナーを登録し、音源の音響パラメータが有効になると Spatial Reverb にオーディオを送信します。

</details>

<details>

<summary>エディタ以外のビルドで <code>Spatial Reverb</code> を使用すると、<code>Initialize</code> メソッドが 2 回呼び出され、仮想スピーカーが通常の 2 倍生成される</summary>

> **影響を受けるエンジンのバージョン**は 5.7 以前です（5.8 で修正済み）。
>
> **対処方法（エンジンをソースからビルドする必要があります）**
>
> `Engine/Source/Runtime/Engine/Private/AudioDevice.cpp` の `FAudioDevice::SetListener()` 関数内で、次のように `Listeners` を `ListenerProxies` に置き換えます。
>
> ```cpp
> // World change event triggered on change in world of existing listener.
> if (InViewportIndex < ListenerProxies.Num())
> {
>     if (ListenerProxies[InViewportIndex].WorldID != WorldID)
>     {
> ```

</details>
