#pragma once

#include "CoreMinimal.h"
#include "GadgetPreviewClip.generated.h"

class UTexture2D;

/**
 * 研究所の試用タブで流す、ガジェットの短い実演（無音のループ映像）です。
 * 映像ファイルではなく、コマを左上から横へ並べた1枚の画像をUI Materialが順番に映します。
 * 制作手順は SourceArt/GadgetPreview/README.md を参照してください。
 */
USTRUCT(BlueprintType)
struct REBOARGETCH_API FBoarGadgetPreviewClip
{
	GENERATED_BODY()

	/** コマを並べた画像です。空なら映像の代わりに紹介画像を出します。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview")
	TObjectPtr<UTexture2D> Sheet;

	/** 横に並ぶコマの数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "1"))
	int32 Columns = 1;

	/** 縦に並ぶコマの数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "1"))
	int32 Rows = 1;

	/** 映すコマの総数です（最後の行に空きがあるときは 横×縦 より少なくします）。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "1"))
	int32 FrameCount = 1;

	/** 1秒に映すコマの数です。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Preview", meta = (ClampMin = "0.1"))
	float FramesPerSecond = 12.f;

	/** 映せる設定か（画像があり、コマ数が並びに収まる）。 */
	bool IsPlayable() const
	{
		return Sheet && Columns > 0 && Rows > 0 && FrameCount > 0 && FrameCount <= Columns * Rows && FramesPerSecond > 0.f;
	}
};
