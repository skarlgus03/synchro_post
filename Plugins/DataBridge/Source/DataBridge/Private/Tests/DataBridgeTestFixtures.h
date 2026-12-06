#pragma once

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GameplayTagContainer.h"

class UDataBridgeTestAllTypes;

// 테스트 전용 태그 (프로젝트 태그에 의존하지 않기 위해 플러그인 안에서 정의)
// UE_DEFINE_GAMEPLAY_TAG는 Editor 모듈에서 쓰면 5.8부터 ensure가 난다 (NativeGameplayTags.cpp
// VerifyModuleCanContainGameplayTag: Runtime 모듈만 허용). 그래서 모듈 시작 시 이름으로 등록한다.
extern FGameplayTag TAG_DataBridgeTest_A;
extern FGameplayTag TAG_DataBridgeTest_B;

namespace DataBridgeTestFixtures
{
	// 모듈 StartupModule에서 한 번 호출
	void RegisterTestTags();

	// /Temp/<Folder>/<Prefix>_<Guid>
	FString UniqueTempPackageName(const TCHAR* Folder, const TCHAR* Prefix);

	// 빈 AllTypes 오브젝트 (/Temp에 새 패키지, 이름 = 패키지 짧은 이름)
	UDataBridgeTestAllTypes* MakeEmptyAllTypes(const TCHAR* Prefix);

	// 모든 필드를 채운 AllTypes 오브젝트
	UDataBridgeTestAllTypes* MakeFilledAllTypes();
}

#endif