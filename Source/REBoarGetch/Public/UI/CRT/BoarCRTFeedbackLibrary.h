#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BoarCRTFeedbackLibrary.generated.h"

class UUserWidget;

/** 画面のC++からPlayCRTFeedbackへ送るタグ。WBPのFeedbackTagsと同じ名前にします。 */
namespace CRTFeedbackTags
{
	/** 選択している項目・表示している情報が切り替わった。 */
	inline const FName Select(TEXT("Select"));
	/** 解放・登録などが成功した（ゴールドの発光に使います）。 */
	inline const FName Unlock(TEXT("Unlock"));
	/** 展示枠などへ設定した。 */
	inline const FName Assign(TEXT("Assign"));
	/** 装備を変更した。 */
	inline const FName Equip(TEXT("Equip"));
	/** 設定値を変更した（連続して変わるので、発光だけに使い信号の乱れには使いません）。 */
	inline const FName Change(TEXT("Change"));
	/** Tutorialの説明の表示開始・終了（研究所からの通信の受信と切断）。 */
	inline const FName TutorialSignal(TEXT("TutorialSignal"));

	/**
	 * 画面のC++が送るタグか。WBPのFeedbackTagsがこれ以外なら、打ち間違いとして警告します。
	 * 「Change.BGM」のように、既知のタグの後ろへ「.」で行の名前を付けた形も受け付けます（同じ画面の行ごとに光らせるため）。
	 */
	inline bool IsKnown(FName Tag)
	{
		FString Base = Tag.ToString();
		FString Left;
		if (Base.Split(TEXT("."), &Left, nullptr))
			Base = Left;
		const FName BaseName(*Base);
		return BaseName == Select || BaseName == Unlock || BaseName == Assign || BaseName == Equip || BaseName == Change
			|| BaseName == TutorialSignal;
	}
}

/**
 * 画面の出来事（選択の切替・解放・展示の設定など）を、名前で指定したタグでCRT演出へ伝えるための関数です。
 * 画面のC++はタグを送るだけで、どの部品をどう光らせるかはWBP上のUBoarCRTImage / UBoarCRTScreenのFeedbackTagsで決めます。
 * Widget名をClass Defaultsへ書き並べる方式と違い、部品の改名や削除で演出だけが黙って止まることがありません。
 */
UCLASS()
class REBOARGETCH_API UBoarCRTFeedbackLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Widget内でFeedbackTagsにTagを持つUBoarCRTScreenへ信号演出、UBoarCRTImageへ発光を、それぞれのFeedbackSignalで再生します。
	 * Named Slotの中身も対象です。CRTがOFFなら何も光りません。反応した部品の数を返します（0なら演出部品が無い画面）。
	 * 中に置いた別のUser Widget（一覧の行・カードなど）の部品は対象外です。行ごとに光らせるときは、その行のWidgetを渡してください
	 * （画面全体へ送ったタグで全部の行が一斉に光らないようにするためです）。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	static int32 PlayCRTFeedback(UUserWidget* Widget, FName Tag);

	/**
	 * FeedbackTagsに既知でないタグ（打ち間違いなど）があれば警告ログを出します。CRT部品の表示時に呼ばれます。
	 * @param Owner 警告に出す部品。
	 */
	static void WarnUnknownTags(const UObject* Owner, const TArray<FName>& Tags);

	/** Widget内のCRT演出（再生中・待機中の信号と発光）をすべて止めます。中に置いた別のUser Widget（行・カード）の演出も止めます。画面を閉じるときに使います。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|CRT")
	static void StopCRTFeedback(UUserWidget* Widget);
};
