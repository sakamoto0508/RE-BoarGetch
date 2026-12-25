#pragma once

#include "CoreMinimal.h"
#include "Gadget/GadgetPreviewClip.h"
#include "UI/Facility/BoarLoadoutTexts.h"
#include "UObject/Object.h"
#include "BoarLoadoutPresenter.generated.h"

class UGadgetComponent;
class UBoarGadgetSubsystem;
class AGadgetBase;
class APlayerController;
class UTexture2D;

/** ガジェットの解放状態です。解放タブの一覧・詳細で3つを見分けます（見た目の差し替えは表示側が行います）。 */
enum class EBoarGadgetUnlockState : uint8
{
	/** 解放済み。 */
	Unlocked,
	/** 未解放で、累計ギアチップが条件を満たしている（研究所で解放できる）。 */
	Unlockable,
	/** 未解放で、累計ギアチップが足りない。 */
	Locked,
};

/** Viewへ渡す表示データ。装備定義やSaveDataの参照・判断はPresenter内で行います。 */
struct FBoarLoadoutEntryViewData
{
	/** 装備枠または候補の一覧に表示する文言。 */
	FText Label;
	/** 詳細欄に表示するガジェット名。 */
	FText Name;
	/** 詳細欄に表示するガジェットの役割。 */
	FText Role;
	/** 詳細欄に表示する状態（解放条件・装備中のスロットなど）。無ければ空。 */
	FText State;
	/** 詳細欄に表示するガジェットの説明。 */
	FText Description;
	/** ガジェット定義が所有する詳細表示用の借用アイコン。 */
	UTexture2D *Icon = nullptr;
	/** 詳細欄の紹介画像（借用）。定義の紹介画像、無ければアイコン。どちらも無ければnullptr（表示側が共通の画像を出す）。 */
	UTexture2D *Portrait = nullptr;
	/** 試用タブの左列で映す実演。映像が未設定のガジェットでは、表示側がPortraitを代わりに出す。 */
	FBoarGadgetPreviewClip PreviewClip;
	/** 左列に試用プレビューを出すか（試用タブのガジェットの行だけtrue。解除の行・他のタブではfalse）。 */
	bool bShowPreview = false;
	/** 映像の代わりに砂嵐を出すか（未解放のガジェット。中身を明かさないため、PreviewClipも渡さない）。 */
	bool bPreviewNoSignal = false;
	/** プレビューを出している間の、左列の見出しと映像の下の1行。 */
	FText PreviewTitle;
	FText PreviewCaption;
	/** 紹介画像に重ねる状態ラベル（解放タブだけ。「未解放」「解放可能」「解放済み」）。他のタブでは空。 */
	FText Badge;
	/**
	 * 一覧の印を出すか。装備枠は「編集中のスロット」、装備の候補は「編集中のスロットに装備中」、
	 * Test対象の候補は「現在のTest対象」、解放の候補は「解放済み」を表します。
	 */
	bool bSelected = false;
	/** 解放状態。空の候補（解除）と装備枠では Unlocked です。 */
	EBoarGadgetUnlockState UnlockState = EBoarGadgetUnlockState::Unlocked;
};

/** 操作後の状態文と、候補再描画・スロットへのフォーカス復帰の指示です。 */
struct FBoarLoadoutActionResult
{
	/** 編成操作の結果として画面に表示する文言。 */
	FText Status;
	/** 結果文言をエラーとして表示するか。 */
	bool bError = false;
	/** 編成操作の後に候補一覧の表示（印・ラベル）を更新する必要があるか。 */
	bool bRefreshCandidates = false;
	/** 編成操作の後に装備枠へフォーカスを戻すか。 */
	bool bFocusSlots = false;
	/** Gadget Labでガジェットの解放と保存に成功したか（演出のきっかけにだけ使います）。 */
	bool bUnlocked = false;
	/** 解放と保存に成功したガジェットのGadgetId（成功時だけ）。解放演出を後から付けるときの対象です。 */
	FName UnlockedGadgetId;
	/** 装備の変更と保存に成功したか（演出のきっかけにだけ使います）。 */
	bool bEquipped = false;
};

/** 表示側がPresenterの装備・候補データを読み直す契機を伝える通知。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLoadoutViewChanged);

/** Gadget Labでの操作の種類（画面のタブ）です。値はタブの並び順（0〜2）と同じです。 */
enum class EBoarLabMode : uint8
{
	/** 装備の変更。 */
	Equip = 0,
	/** ガジェットの解放。 */
	Unlock = 1,
	/** Test対象の選択。 */
	Test = 2,
};

/** 画面を開いている間の選択状態と操作要求を担当します。永続進捗はSubsystemが管理します。 */
UCLASS()
class REBOARGETCH_API UBoarLoadoutPresenter : public UObject
{
	GENERATED_BODY()

  public:
	/** モデルの取得に失敗した場合はfalseを返し、Viewに利用不能状態を表示させます。 */
	bool Initialize(APlayerController *Owner, bool bRequestedLabContext);
	void Shutdown();
	/** 画面に出す文を渡します。表示データを取得する前に呼んでください。渡さなければ既定の文を使います。 */
	void SetTexts(const FBoarLoadoutTexts& InTexts) { Texts = InTexts; }

	/** 装備枠の表示データが変わったことを画面へ通知する。 */
	UPROPERTY()
	FOnLoadoutViewChanged OnSlotsChanged;

	/** 候補一覧の表示データが変わったことを画面へ通知する。 */
	UPROPERTY()
	FOnLoadoutViewChanged OnCandidatesChanged;

	bool IsLabContext() const
	{
		return bLabContext;
	}
	int32 GetSelectedSlot() const
	{
		return SelectedSlot;
	}
	/** この画面でスロットを決定済みか（決定済みなら、そのスロットを「編集中」として示します）。 */
	bool IsSlotChosen() const
	{
		return bSlotChosen;
	}
	EBoarLabMode GetLabMode() const
	{
		return LabMode;
	}
	/** タブの数です。 */
	static constexpr int32 LabModeCount = 3;
	/** タブに表示する名前です。 */
	FText GetLabModeLabel(EBoarLabMode Mode) const;
	int32 GetSlotCount() const;
	int32 GetCandidateCount() const
	{
		return Candidates.Num();
	}
	/** 今のタブで一覧に出す候補を作り直します。装備・Test対象は解放済みだけ、解放はカタログのすべてです。 */
	void RebuildCatalog();
	FBoarLoadoutEntryViewData GetSlot(int32 Index) const;
	FBoarLoadoutEntryViewData GetCandidate(int32 Index) const;
	/** 候補のGadgetId。空の候補（解除）・範囲外・定義の無いガジェットはNone。 */
	FName GetCandidateGadgetId(int32 Index) const;
	/** GadgetIdの候補の添字。一覧に無ければINDEX_NONE。 */
	int32 FindCandidate(FName GadgetId) const;
	/** 一覧の見出し（左列の装備枠・右列の候補）。タブごとに変わります。 */
	FText GetCandidatesCaption() const;
	/** 解放タブ・Test対象タブの左列に出す情報（累計ギアチップ・現在のTest対象など）。 */
	FText GetInfoTitle() const;
	FText GetInfoBody() const;
	int32 ChooseSlot(int32 Index);
	/** タブの添字（EBoarLabModeの値）で操作を切り替えます。Lab以外の画面と範囲外の添字は拒否します。 */
	bool ChooseLabMode(int32 Index);
	FText GetLabModeStatus() const;
	FBoarLoadoutActionResult ChooseCandidate(int32 Index);
	/** スロットより先に選ばれ、装備先のスロットを待っている候補の添字。無ければINDEX_NONE。 */
	int32 GetPendingCandidate() const
	{
		return PendingCandidate;
	}
	/** 装備先待ちを取り消します（戻る操作）。待っていなければfalse。 */
	bool CancelPendingCandidate();

  private:
	/** 画面に出す文。正本はWBPのClass Defaultsで、ここには画面を開くときに受け取ったコピーを持つ。 */
	UPROPERTY(Transient)
	FBoarLoadoutTexts Texts;

	FBoarLoadoutEntryViewData BuildDetails(TSubclassOf<AGadgetBase> Class) const;
	EBoarGadgetUnlockState GetUnlockState(TSubclassOf<AGadgetBase> Class) const;
	/** 解放条件の文（必要枚数・現在の累計枚数・足りない枚数）。 */
	FText GetRequirementText(TSubclassOf<AGadgetBase> Class) const;
	/** そのガジェットを装備しているスロットの番号の一覧（例：「1・3」）。どこにも無ければ空。 */
	FText GetEquippedSlotsText(TSubclassOf<AGadgetBase> Class) const;

	UFUNCTION()
	void HandleSlotsChanged();

	UFUNCTION()
	void HandleCandidatesChanged();

	/** 編成対象のガジェット一覧を取得するサブシステム。 */
	UPROPERTY(Transient)
	TObjectPtr<UGadgetComponent> Gadgets;

	/** 解放・保存済み装備を取得する永続進行の参照。 */
	UPROPERTY(Transient)
	TObjectPtr<UBoarGadgetSubsystem> Progress;

	/** 現在のタブで画面に提示する候補ガジェットの一覧。nullptrは「空にする・解除」の行です。 */
	UPROPERTY(Transient)
	TArray<TSubclassOf<AGadgetBase>> Candidates;

	/** 現在編集している装備枠の添字。 */
	int32 SelectedSlot = 0;
	/** この画面でスロットを一度でも決定したか。決める前に候補を選んだら、装備先を勝手に決めずにスロットを選ばせます。 */
	bool bSlotChosen = false;
	/** 装備先のスロットを待っている候補の添字（INDEX_NONEなら無し）。 */
	int32 PendingCandidate = INDEX_NONE;
	/** 研究所での操作モード。 */
	EBoarLabMode LabMode = EBoarLabMode::Equip;
	/** 研究所の解放・試用操作を表示できる画面か。 */
	bool bLabContext = false;
};
