# Unreal Engine용 Project Acoustics 샘플 프로젝트

[English](../README.md) | [日本語](README.ja.md) | **한국어** | [简体中文](README.zh-hans.md) | [繁體中文](README.zh-hant.md)

> [!IMPORTANT]
>
> 이 프로젝트를 정상적으로 실행하려면 `Git LFS`가 필요합니다. 저장소를 ZIP 파일로 다운로드하면 일부 에셋이 누락되거나 손상될 수 있습니다.
>
> **샘플 프로젝트**는 [Releases](https://github.com/viayulo/AcousticsGameUE/releases)에서 다운로드하세요.

Unreal Engine 5에서 Project Acoustics 플러그인을 평가하기 위한 샘플 프로젝트입니다.

추가 **문서**와 **베이크 도구**는 [ProjectAcoustics](https://github.com/viayulo/ProjectAcoustics)에서 확인할 수 있습니다.

## 브랜치

- **`main`** 브랜치에서는 원본 Project Acoustics 프로젝트의 버그와 컴파일 오류만 수정했습니다.
- **`libphonon`** 브랜치에서는 Android용 `ProjectAcousticsSpatializer`와 `ProjectAcousticsNative` 모두에서 Microsoft의 `libHrtfDsp.so`(4 KB 정렬)를 Steam Audio의 `libphonon.so`(16 KB 정렬)로 교체했습니다. Windows에서도 빌드 옵션을 켜면 Steam Audio를 사용할 수 있습니다.

<details>

<summary>Windows에서 <code>libphonon</code>을 활성화하는 방법</summary>

1. `ProjectAcousticsNative.Build.cs`와 `ProjectAcousticsSpatializer.Build.cs` 두 파일에서 빌드 옵션을 다음과 같이 변경합니다.

   ```csharp
   bool bUseSteamAudioOnWindows = true;
   ```

2. 프로젝트를 다시 빌드합니다.

</details>

## 플러그인 설치

1. [GitHub Releases](https://github.com/viayulo/AcousticsGameUE/releases)에서 **플러그인**을 다운로드합니다.
2. 압축을 푼 다음 설치 범위에 따라 플러그인 폴더를 아래 경로 중 한 곳에 복사합니다.
    - 프로젝트 단위로 설치할 경우 `<YourProject>/Plugins/`
    - 엔진 단위로 설치할 경우 `<EngineRoot>/Engine/Plugins/Marketplace/`

> [!NOTE]
>
> 최신 릴리스는 이전 버전의 엔진과 호환되지 않을 수 있습니다.
>
> 이전 버전의 엔진에서는 호환성 문제를 해결하기 위해 소스 코드를 수정해야 할 수 있습니다. 엔진 버전에 맞는 이전 릴리스를 사용해도 됩니다.

## 알려진 문제 및 해결 방법

<details>

<summary>에디터 이외의 빌드에서 Spatial Reverb 소리가 나지 않는 문제 (플러그인 2022.1.426+community.9 버전부터 수정됨)</summary>

> **영향을 받는 엔진 버전**은 5.6 이상입니다.
>
> **업데이트된 Project Acoustics 플러그인을 게임 타깃에 맞게 다시 빌드한 다음 게임을 다시 패키징하세요.** 엔진 소스 코드는 수정할 필요가 없습니다.
>
> UE 5.6 이상에서는 믹서가 보이스를 생성할 때 소스 버퍼 리스너를 복사합니다. 재생 중에는 에디터에서만 이 복사본을 갱신합니다. 수정된 플러그인은 보이스를 초기화하기 전에 `NotifyActiveSoundCreated`에서 리스너를 등록하고, 음원의 음향 파라미터가 유효해지면 Spatial Reverb로 오디오를 보냅니다.

</details>

<details>

<summary>에디터 이외의 빌드에서 <code>Spatial Reverb</code>를 사용하면 <code>Initialize</code> 메서드가 두 번 호출되어 가상 스피커가 두 배로 생성되는 문제</summary>

> **영향을 받는 엔진 버전**은 5.7 이하입니다. 5.8에서 수정되었습니다.
>
> **해결 방법 (엔진을 소스에서 빌드해야 함)**
>
> `Engine/Source/Runtime/Engine/Private/AudioDevice.cpp` 파일의 `FAudioDevice::SetListener()` 함수에서 다음과 같이 `Listeners`를 `ListenerProxies`로 바꿉니다.
>
> ```cpp
> // World change event triggered on change in world of existing listener.
> if (InViewportIndex < ListenerProxies.Num())
> {
>     if (ListenerProxies[InViewportIndex].WorldID != WorldID)
>     {
> ```

</details>
