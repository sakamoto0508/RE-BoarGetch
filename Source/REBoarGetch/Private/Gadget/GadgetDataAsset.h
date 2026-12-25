#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Gadget/GadgetPreviewClip.h"
#include "GadgetDataAsset.generated.h"

class UTexture2D;
class UStreamableRenderAsset;

/**
 * 研究所の展示台に試用対象を3Dホログラムで出すときの、表示専用のモデルと置き方です（ゲームプレイには使いません）。
 * 展示側はMeshの大きさ（Bounds）から展示枠へ収まる倍率と回転の中心を自動で求め、ここの値で補正します。
 */
USTRUCT(BlueprintType)
struct FBoarGadgetHologramSettings
{
	GENERATED_BODY()

	/** 展示するモデル（Static MeshまたはSkeletal Mesh）。ガジェット本体と同じモデルを指定します。空なら展示しません。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram", meta = (AllowedClasses = "/Script/Engine.StaticMesh,/Script/Engine.SkeletalMesh"))
	TSoftObjectPtr<UStreamableRenderAsset> Mesh;

	/** モデル自体の置き方（Meshの原点からの位置・向き・大きさ）。手に持つ向きで作られたMeshを立てるときなどに使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram")
	FTransform MeshTransform;

	/** 有効なら、モデル全体が展示台の展示枠（展示側のFitSize）に収まる倍率へ自動で合わせ、Boundsの中心を回転の中心にします。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram")
	bool bFitToBounds = true;

	/** 自動の倍率に掛ける表示スケール（bFitToBoundsが無効なら倍率そのもの）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram", meta = (ClampMin = "0.01"))
	float Scale = 1.f;

	/** 展示の基準位置からの位置補正（cm、Zが高さ）。浮遊・回転はこの位置を中心に行います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram", meta = (Units = "cm"))
	FVector Offset = FVector::ZeroVector;

	/** 展示を始めるときの向き（回転を始める前の姿勢。傾けて見せるときはPitch・Roll）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram")
	FRotator InitialRotation = FRotator::ZeroRotator;

	/** 回転の中心の補正（cm、展示の向きでの位置）。自動で求めた中心がずれて見えるときだけ使います。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hologram", meta = (Units = "cm"))
	FVector PivotOffset = FVector::ZeroVector;
};

/** 装備選択に表示する名前・役割・アイコン、解放条件、試用マップをガジェットごとに設定します。 */
UCLASS(BlueprintType)
class UGadgetDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** 装備選択画面に表示するガジェット名です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Display")
	FText DisplayName;

	/** 装備選択画面で名前と一緒に表示する、用途や役割の短い説明です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Display")
	FText RoleText;

	/** 装備選択画面の詳細欄に表示する説明文です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Display", meta = (MultiLine = "true"))
	FText Description;

	/** 解放・装備の保存に使う固定IDです。ガジェットごとに一意にし、リリース後も維持します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Progress")
	FName GadgetId;

	/** 有効にすると進行データの初期化時に解放済みになります。初期装備のアミ・剣に使用します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Progress")
	bool bInitiallyUnlocked = false;

	/** 手動解放に必要なギアチップの累計取得数です。0ならギアチップを取得する前から解放操作ができます。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Progress", meta = (ClampMin = "0"))
	int32 RequiredSpecialCoinCount = 0;

	/** 解放済みのガジェットを選んで試用するときの移動先マップです。None では試用先を提供しません。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Test")
	TSoftObjectPtr<UWorld> TestLevel;

	/** 研究所の試用タブで、カーソルを合わせたときに流す短い実演です。未設定なら紹介画像を出します。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Test")
	FBoarGadgetPreviewClip PreviewClip;

	/** HUDなどで使用するガジェットの表示アイコンです。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Display")
	TObjectPtr<UTexture2D> DisplayIcon;

	/**
	 * 装備画面・ガジェット研究所の詳細欄に大きく出す紹介画像です（背景透過のカラー画像、正方形）。
	 * 未解放のシルエット・ホログラムもこの1枚から作ります。未設定ならDisplayIconを、それも無ければ共通のPlaceholderを表示します。
	 * 制作手順は SourceArt/GadgetPortrait/README.md を参照してください。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Display")
	TObjectPtr<UTexture2D> PortraitImage;

	/** 未解放のときに名前と一緒に公開する、大まかな用途の短い説明です（例：周囲の探索を補助するギア）。空ならRoleTextを使います。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Display")
	FText TeaserText;

	/** 研究所の展示台で、試用対象としてホログラム表示するときのモデルと置き方です。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Gadget|Hologram")
	FBoarGadgetHologramSettings HologramDisplay;
};
