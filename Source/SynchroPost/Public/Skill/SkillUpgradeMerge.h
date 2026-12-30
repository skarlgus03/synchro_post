#pragma once

#include "CoreMinimal.h"

class USkillDataAsset;
class USkillUpgradeDataAsset;
struct FFinalSkill;

// 두 업그레이드를 같이 가지면 한쪽이 가려지거나 이름이 섞이는가
enum class ESkillUpgradeConflict : uint8
{
	None,

	// 연출이나 표시만 겹친다. 막지 않아도 된다
	Presentation,

	// 효과, 발동 방식, 범위, 수치가 겹친다
	Rules,
};

/**
 * 기본 스킬 + 업그레이드 목록 → 최종 스킬. 상태가 없고, 업그레이드를 어디서 얻었는지 모른다.
 * 서버와 클라가 같은 목록으로 각자 불러 같은 결과를 얻는다. 공유 DA는 고치지 않는다.
 *
 * - 목록: 기본 스킬의 줄마다 앞뒤에 넣을 것과 바꾸거나 뺄 것을 모아 한 번에 적용한다. 자리가 되는 줄이 빠져도 넣은 줄은 남는다.
 * - 수치: (기본 + 더하기 합) x (1 + 곱하기 합), 반올림은 한 번. 값 정하기가 있으면 그 값.
 * - 충돌하면 목록에서 뒤에 있는 것을 쓴다. 같은 업그레이드가 여러 번 있으면 수치 수정만 쌓인다.
 * - 가리킨 이름이 없으면 경고하고 그 줄만 건너뛴다.
 */
namespace SkillUpgradeMerge
{
	// 대상 스킬이 다른 업그레이드와 빈 칸은 무시한다
	SYNCHROPOST_API FFinalSkill Merge(const USkillDataAsset& BaseSkill, const TArray<TObjectPtr<const USkillUpgradeDataAsset>>& Upgrades);

	// 대상 스킬이 다르거나 같은 업그레이드면 None
	SYNCHROPOST_API ESkillUpgradeConflict FindConflict(const USkillUpgradeDataAsset& A, const USkillUpgradeDataAsset& B);
}
