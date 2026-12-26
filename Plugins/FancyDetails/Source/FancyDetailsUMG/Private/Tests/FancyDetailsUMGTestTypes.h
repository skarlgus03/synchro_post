#pragma once

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/Texture2D.h"
#include "Widgets/FancyDetailsWidgetBase.h"

#include "FancyDetailsUMGTestTypes.generated.h"

/**
 * IFancyPreviewWidget을 구현하지 않은 일반 런타임 게임 WBP 모사 클래스(호스팅 거부 검증용).
 */
UCLASS(Transient)
class UFancyTestRuntimeOnlyWidget : public UUserWidget
{
	GENERATED_BODY()
};

/**
 * 중첩 UUserWidget의 RF_Transient 재귀 마킹 검증용 자식 위젯.
 */
UCLASS(Transient)
class UFancyTestNestedChildWidget : public UUserWidget
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override
	{
		if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
		{
			UTextBlock* LeafText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("NestedLeafText"));
			WidgetTree->RootWidget = LeafText;
		}
		return Super::RebuildWidget();
	}
};

/**
 * IFancyPreviewWidget 계약을 준수하는 테스트용 프리뷰/탭/풀커스텀 위젯.
 * 내부에 일반 UWidget(UVerticalBox, UTextBlock) + UPanelSlot + 중첩 UUserWidget을 직접 구성해
 * RF_Transient 전체 재귀 마킹과 SetPreviewData / NotifyTargetDataEdited 호출을 검증한다.
 */
UCLASS(Transient, Blueprintable)
class UFancyTestPreviewWidget : public UFancyDetailsWidgetBase
{
	GENERATED_BODY()

	// ========================================= FUNCTIONS ========================================
public:
	virtual void SetPreviewData_Implementation(UObject* InTargetObject, FName InSubContext) override
	{
		Super::SetPreviewData_Implementation(InTargetObject, InSubContext);
		++PreviewDataCallCount;
		LastReceivedTarget = InTargetObject;
		LastReceivedSubContext = InSubContext;

		// BP_OnTargetObjectChanged 내부에서 동적으로 자식 위젯을 추가하는 실전 케이스 모사
		if (DynamicChildText == nullptr && WidgetTree != nullptr)
		{
			if (UVerticalBox* RootBox = Cast<UVerticalBox>(WidgetTree->RootWidget))
			{
				DynamicChildText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DynamicDataChild"));
				RootBox->AddChildToVerticalBox(DynamicChildText);
			}
		}
	}

	UTextBlock* GetInnerTextBlock() const { return InnerTextBlock; }
	UTextBlock* GetDynamicChildText() const { return DynamicChildText; }
	UFancyTestNestedChildWidget* GetNestedChildWidget() const { return NestedChildWidget; }

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override
	{
		if (WidgetTree != nullptr && WidgetTree->RootWidget == nullptr)
		{
			UVerticalBox* RootBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RootVBox"));
			WidgetTree->RootWidget = RootBox;

			InnerTextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("InnerLabel"));
			RootBox->AddChildToVerticalBox(InnerTextBlock);

			NestedChildWidget = WidgetTree->ConstructWidget<UFancyTestNestedChildWidget>(
				UFancyTestNestedChildWidget::StaticClass(),
				TEXT("NestedChild"));
			RootBox->AddChildToVerticalBox(NestedChildWidget);
		}
		return Super::RebuildWidget();
	}

	// ======================================== PROPERTIES ========================================
public:
	int32 PreviewDataCallCount = 0;

	UPROPERTY(Transient)
	TWeakObjectPtr<UObject> LastReceivedTarget;

	FName LastReceivedSubContext = NAME_None;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> InnerTextBlock;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> DynamicChildText;

	UPROPERTY(Transient)
	TObjectPtr<UFancyTestNestedChildWidget> NestedChildWidget;
};

USTRUCT()
struct FFancyTestUMGEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Entry")
	FString DisplayName;

	UPROPERTY(EditAnywhere, Category = "Entry")
	int32 Power = 10;
};

/**
 * UCLASS 메타(FancyPreviewWidget) 및 카테고리·Master-Detail·2D 프리뷰를 함께 보유한 테스트용 DataAsset.
 */
UCLASS(Transient, meta = (FancyPreviewWidget = "/Script/FancyDetailsUMG.FancyTestPreviewWidget"))
class UFancyTestUMGTargetAsset : public UDataAsset
{
	GENERATED_BODY()

	// ======================================== PROPERTIES ========================================
public:
	UPROPERTY(EditAnywhere, Category = "VisibleCat")
	FString Title = TEXT("Hero");

	UPROPERTY(EditAnywhere, Category = "HiddenCat")
	int32 SecretValue = 42;

	UPROPERTY(EditAnywhere, Category = "Preview")
	TObjectPtr<UTexture2D> IconTexture;

	UPROPERTY(EditAnywhere, Category = "Entries")
	TArray<FFancyTestUMGEntry> Entries;
};

/**
 * 클래스 계층 오버라이드 병합(부모 PreviewWidget + 자식 ExtraTab) 검증용 파생 클래스.
 */
UCLASS(Transient)
class UFancyTestUMGChildTargetAsset : public UFancyTestUMGTargetAsset
{
	GENERATED_BODY()
};
