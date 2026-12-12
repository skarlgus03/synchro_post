
#pragma once

#include "CoreMinimal.h"
#include "Types/SPGameplayTags.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "Tile.generated.h"

class AUnit;

UENUM()
enum class ETileType : uint8
{
	Normal UMETA(DisplayName = "Normal"),
	SpawnPoint UMETA(DisplayName = "Spawn Point"),
	EnemySpawnPoint UMETA(DisplayName = "Enemy Spawn Point"),
};

USTRUCT(BlueprintType)
struct FTileEffectEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile", meta = (Categories = "Tile.Effect"))
	FGameplayTag EffectTag;

	// -1 means infinite duration
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	int32 RemainingDuration = -1;

	FTileEffectEntry() {}
	FTileEffectEntry(const FGameplayTag& InTag, int32 InDuration) : EffectTag(InTag), RemainingDuration(InDuration) {}
};

USTRUCT(BlueprintType)
struct FTile : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	FIntPoint Coordinate = FIntPoint::ZeroValue;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	ETileType TileType = ETileType::Normal;

	UPROPERTY(BlueprintReadOnly, Category = "Tile")
	TObjectPtr<AActor> OccupyingActor = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tile")
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Tile")
	TArray<FTileEffectEntry> TileEffects;

	bool HasEffectTag(const FGameplayTag& Tag) const
	{
		return TileEffects.ContainsByPredicate([&Tag](const FTileEffectEntry& Entry) {
			return Entry.EffectTag == Tag;
			});
	}
	bool IsOccupied() const { return OccupyingActor != nullptr;	}
	bool IsWalkable() const { return IsOccupied() == false && HasEffectTag(SPTags::Tile::Effect::Wall) == false; }
};

USTRUCT(BlueprintType)
struct FTileGrid : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTile> Entries;

	// 주의 : FastARraySerializer는 Entries  만 직렬화함.
	// 아래 세 필드는 복제되지 않으며, 클라이언트에서는 UGridStateComponent가 주입함.


private:
	int32 GridWidth = 0;
	int32 GridHeight = 0;
	float GridTileSize = 150.0f;
	FVector GridOrigin = FVector::ZeroVector; // 타일 (0,0)의 중심 위치

	// 칸 번호(Y*W+X) → Entries 위치. 클라는 Entries 순서가 서버와 다를 수 있어서 이 표로 찾는다.
	// FastArray는 클라 배열 순서를 보장하지 않는다: 새 항목은 끝에 붙이고 지운 자리는 RemoveAtSwap으로 채운다
	// (FastArraySerializer.h 상단 주석, 읽기 경로의 AddDefaulted_GetRef·RemoveAtSwap).
	// 그리드를 다시 만들면(스테이지 전환) 클라 배열이 역순이 된다. 복제하지 않는 캐시다.
	mutable TArray<int32> EntryIndexByTileIndex;
	mutable bool bEntryIndexDirty = true;

public:

	// 치수 주입
	void SetDimensions(int32 InWidth, int32 InHeight, float InTileSize, FVector InGridOrigin)
	{
		GridWidth = InWidth;
		GridHeight = InHeight;
		GridTileSize = InTileSize;
		GridOrigin = InGridOrigin;
		bEntryIndexDirty = true;
	}

	// 치수가 왔고 칸이 전부 도착했나. 클라는 치수와 Entries가 따로 도착한다
	bool IsComplete() const
	{
		return IsInitialized() && Entries.Num() == GridWidth * GridHeight;
	}

	FVector CoordToWorld(const FIntPoint& Coord) const
	{
		return GridOrigin + FVector(Coord.X * GridTileSize, Coord.Y * GridTileSize, 0.0f);
	}

	FIntPoint WorldToCoord(const FVector& World) const
	{
		const FVector Local = World - GridOrigin;
		return FIntPoint(FMath::RoundToInt(Local.X / GridTileSize), FMath::RoundToInt(Local.Y / GridTileSize));
	}

	bool IsInitialized() const
	{
		return GridWidth > 0 && GridHeight > 0 && GridTileSize > 0.0f;
	}

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FTile>(Entries, DeltaParms, *this);
	}

	// 받는 쪽에서 추가·삭제 정리가 끝난 뒤 불린다 (FastArrayDeltaSerialize의 PostReceiveCleanup 다음, Iris도 같음).
	// 컴포넌트의 OnRep보다 먼저라 OnRep 구독자가 Find를 불러도 표가 맞다
	void PostReplicatedReceive(const FFastArraySerializer::FPostReplicatedReceiveParameters& Parameters)
	{
		bEntryIndexDirty = true;
	}
	
	// 좌표가 올바른 지 확인하는 함수. 그리드의 범위를 벗어나면 false를 반환한다.
	bool IsValidCoord(const FIntPoint& Coord) const
	{
		return Coord.X >= 0 && Coord.X < GridWidth && Coord.Y >= 0 && Coord.Y < GridHeight;
	}

	// 좌표를 인덱스로 변환하는 함수. 그리드의 가로 길이를 고려하여 계산한다.
	int32 CoordToIndex(const FIntPoint& Coord) const
	{
		return Coord.Y * GridWidth + Coord.X;
	}

	// == 조회 ==

	FTile* Find(const FIntPoint& Coord)
	{
		const int32 EntryIndex = FindEntryIndex(Coord);
		return EntryIndex != INDEX_NONE ? &Entries[EntryIndex] : nullptr;
	}

	const FTile* Find(const FIntPoint& Coord) const
	{
		const int32 EntryIndex = FindEntryIndex(Coord);
		return EntryIndex != INDEX_NONE ? &Entries[EntryIndex] : nullptr;
	}

	// 좌표의 칸이 Entries 몇 번째에 있나. 아직 도착하지 않았으면 INDEX_NONE
	int32 FindEntryIndex(const FIntPoint& Coord) const
	{
		if (IsValidCoord(Coord) == false)
		{
			return INDEX_NONE;
		}

		// 서버와 빈 배열에 한 번에 받은 클라는 순서가 그대로라 바로 맞는다
		const int32 TileIndex = CoordToIndex(Coord);
		if (Entries.IsValidIndex(TileIndex) && Entries[TileIndex].Coordinate == Coord)
		{
			return TileIndex;
		}

		if (bEntryIndexDirty)
		{
			RebuildEntryIndex();
		}
		const int32 EntryIndex = EntryIndexByTileIndex.IsValidIndex(TileIndex) ? EntryIndexByTileIndex[TileIndex] : INDEX_NONE;
		if (Entries.IsValidIndex(EntryIndex) && Entries[EntryIndex].Coordinate == Coord)
		{
			return EntryIndex;
		}
		return INDEX_NONE;
	}

	// 그리드를 초기화한다. 모든 타일을 Normal타일로 초기화한다.
	// 직접 부르면 컴포넌트의 복제 프로퍼티가 갱신되지 않아 클라이언트에 반영되지 않는다. 
	// 반드시 UGridStateComponent::S_InitializeGrid()에서 호출해야 한다.
	void InitializeGrid(int32 Width, int32 Height, float TileSize ,const FVector& Origin)
	{
		SetDimensions(Width, Height, TileSize, Origin);

		Entries.Empty();
		Entries.Reserve(Width * Height);

		for (int32 Y = 0; Y < Height; ++Y)
		{
			for (int32 X = 0; X < Width; ++X)
			{
				FTile NewTile;
				NewTile.Coordinate = FIntPoint(X, Y);
				NewTile.TileType = ETileType::Normal;
				NewTile.WorldLocation = CoordToWorld(FIntPoint(X, Y));
				Entries.Add(NewTile);
			}
		}

		MarkArrayDirty();
		bEntryIndexDirty = true;
	}

	// 좌표에 액터(유닛 또는 장애물)를 점유시킨다.
	bool SetOccupantAt(const FIntPoint& Coord, AActor* Occupant)
	{
		FTile* Tile = Find(Coord);
		if (Tile == nullptr)
		{
			return false;
		}

		Tile->OccupyingActor = Occupant;
		MarkItemDirty(*Tile);
		return true;
	}

	// 특정 타일에서 점유 액터를 제거한다.
	bool ClearOccupantAt(const FIntPoint& Coord)
	{
		FTile* Tile = Find(Coord);
		if (Tile == nullptr)
		{
			return false;
		}

		Tile->OccupyingActor = nullptr;
		MarkItemDirty(*Tile);
		return true;
	}
	
	// 특정 타일의 타입을 변경한다. 성공하면 true, 실패하면 false를 반환한다.
	bool SetTileType(const FIntPoint& Coord, ETileType NewType)
	{
		FTile* Tile = Find(Coord);
		if (Tile == nullptr)
		{
			return false;
		}

		Tile->TileType = NewType;
		MarkItemDirty(*Tile);
		return true;
	}

	// 특정 좌표에서 특정 태그의 타일 이펙트를 추가한다. 이미 존재하면 추가하지 않는다. Duration이 -1이면 무한 지속 이펙트로 간주한다.
	bool AddTileEffect(const FIntPoint& Coord, const FGameplayTag& EffectTag, int32 Duration = -1)
	{
		FTile* Tile = Find(Coord);
		if (Tile == nullptr)
		{
			return false;
		}

		if (Tile->HasEffectTag(EffectTag) == false)
		{
			Tile->TileEffects.Add(FTileEffectEntry(EffectTag, Duration));
			MarkItemDirty(*Tile);
		}
		return true;
	}
	// 특정 좌표에서 특정 태그의 타일 이펙트를 제거한다.
	bool RemoveTileEffect(const FIntPoint& Coord, const FGameplayTag& EffectTag)
	{
		FTile* Tile = Find(Coord);
		if (Tile == nullptr)
		{
			return false;
		}

		const int32 RemovedCount = Tile->TileEffects.RemoveAll([&EffectTag](const FTileEffectEntry& Entry) {
			return Entry.EffectTag == EffectTag;
			});
		if (RemovedCount > 0)
		{
			MarkItemDirty(*Tile);
		}
		return true;
	}

	int32 GetGridWidth() const { return GridWidth; }
	int32 GetGridHeight() const { return GridHeight; }
	float GetGridTileSize() const { return GridTileSize; }
	const FVector& GetGridOrigin() const { return GridOrigin; }

private:
	void RebuildEntryIndex() const
	{
		EntryIndexByTileIndex.Init(INDEX_NONE, FMath::Max(GridWidth * GridHeight, 0));
		for (int32 EntryIndex = 0; EntryIndex < Entries.Num(); ++EntryIndex)
		{
			const FIntPoint& Coord = Entries[EntryIndex].Coordinate;
			if (IsValidCoord(Coord))
			{
				EntryIndexByTileIndex[CoordToIndex(Coord)] = EntryIndex;
			}
		}
		bEntryIndexDirty = false;
	}
};

template<>
struct TStructOpsTypeTraits<FTileGrid> : public TStructOpsTypeTraitsBase2<FTileGrid>
{
	enum
	{
		WithNetDeltaSerializer = true,
	};
};