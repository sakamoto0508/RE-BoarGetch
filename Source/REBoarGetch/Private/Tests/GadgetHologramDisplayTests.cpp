#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarFacilityGameMode.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "GadgetDataAsset.h"
#include "Save/BoarSaveGame.h"
#include "Stage/BoarGadgetHologramDisplay.h"
#include "Stage/FacilitySign.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

// 研究所の試用対象ホログラム展示の回帰テスト。
// 展示は試用対象の正本（UBoarGadgetSubsystem）の変更通知だけで切り替わり、同じ対象の再選択では切り替えない。
// 連続した変更は最新の対象で終わり、無効な対象では何も展示しない。展示は進行・装備・セーブを変えず、EndPlayで購読を外す。
// セーブは専用のスロットを使い、終了時に消す（ユーザーのセーブには触れない）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetHologramDisplayTest, "REBoarGetch.Spec.GadgetHologramDisplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	const TCHAR* HoloNetPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C");
	const TCHAR* HoloRadarPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C");
	const TCHAR* HoloDisplayPath = TEXT("/Game/REBoarGetch/BP/GadgetLab/BP_GadgetHologramDisplay.BP_GadgetHologramDisplay_C");
}

bool FBoarGadgetHologramDisplayTest::RunTest(const FString& Parameters)
{
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, HoloNetPath);
	const auto RadarClass = LoadClass<AGadgetBase>(nullptr, HoloRadarPath);
	const auto DisplayClass = LoadClass<ABoarGadgetHologramDisplay>(nullptr, HoloDisplayPath);
	if (!TestTrue(TEXT("本編のガジェット・展示BP"), NetClass && RadarClass && DisplayClass))
		return false;
	const UGadgetDataAsset* NetDef = NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition();
	const UGadgetDataAsset* RadarDef = RadarClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition();
	if (!TestTrue(TEXT("ガジェット定義"), NetDef && RadarDef))
		return false;
	TestFalse(TEXT("アミに展示用Meshがある"), NetDef->HologramDisplay.Mesh.IsNull());
	TestFalse(TEXT("ボアレーダーに展示用Meshがある"), RadarDef->HologramDisplay.Mesh.IsNull());
	TestNotNull(TEXT("展示BPにホログラムのMaterialがある"), DisplayClass->GetDefaultObject<ABoarGadgetHologramDisplay>()->HologramMaterial.Get());
	const FName NetId = NetDef->GadgetId;
	const FName RadarId = RadarDef->GadgetId;
	// 読み込み待ちを挟まず切り替えの段階だけを確かめるため、展示用Meshは先に読んでおく。
	NetDef->HologramDisplay.Mesh.LoadSynchronous();
	RadarDef->HologramDisplay.Mesh.LoadSynchronous();

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	const FString SlotName = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	Instance->SaveSlotName = SlotName;
	Instance->GadgetCatalog = {NetClass, RadarClass};
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		UGameplayStatics::DeleteGameInSlot(SlotName, 0);
	};

	Instance->Progress->UnlockedGadgetIds = {NetId, RadarId};
	Instance->Progress->GadgetLoadout = {NetId, NAME_None, NAME_None, NAME_None};
	const TSet<FName> UnlockedBefore = Instance->Progress->UnlockedGadgetIds;
	const TArray<FName> LoadoutBefore = Instance->Progress->GadgetLoadout;
	const TSet<FName> CoinsBefore = Instance->Progress->SpecialCoinIds;

	World->SetGameMode(FURL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarFacilityGameMode"), TRAVEL_Absolute));
	auto* Gadgets = Instance->GetSubsystem<UBoarGadgetSubsystem>();
	if (!TestTrue(TEXT("研究所の試用対象を選べる"), Gadgets && Gadgets->IsInGadgetLab()))
		return false;

	// 入場時：選択済みの試用対象を演出なしで展示する。
	TestTrue(TEXT("アミを試用対象にする"), Gadgets->SelectTestGadget(NetId));
	auto* Display = World->SpawnActor<ABoarGadgetHologramDisplay>(DisplayClass);
	if (!TestNotNull(TEXT("展示Actor"), Display))
		return false;
	Display->SetActorHiddenInGame(true);
	Display->DispatchBeginPlay();
	TestFalse(TEXT("配置側に非表示の設定が残っていても、ゲームでは表示する"), Display->IsHidden());
	auto Settle = [Display]()
	{
		for (int32 i = 0; i < 60; ++i)
			Display->Tick(0.05f);
	};
	TestEqual(TEXT("初期：アミを展示"), Display->GetDisplayedGadgetId(), NetId);
	TestTrue(TEXT("初期：演出なしで展示中"), Display->GetPhase() == EBoarHologramDisplayPhase::Showing);
	TestTrue(TEXT("初期：アミはSkeletal Meshで描く"), Display->SkeletalModel->IsVisible() && !Display->StaticModel->IsVisible());
	TestTrue(TEXT("初期：深度用の写しは画面に描かない"), !Display->SkeletalDepth->bRenderInMainPass && Display->SkeletalDepth->bRenderCustomDepth);
	TestTrue(TEXT("展示は当たり判定を持たない"), Display->SkeletalModel->GetCollisionEnabled() == ECollisionEnabled::NoCollision
		&& Display->StaticModel->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("モデルは展示台の渦（優先度0）より後に描く"), Display->SkeletalModel->TranslucencySortPriority > 0
		&& Display->StaticModel->TranslucencySortPriority > 0);
	TestFalse(TEXT("展示は影を落とさない"), Display->SkeletalModel->CastShadow);
	UMaterialInstanceDynamic* MID = Display->HologramMID;
	TestNotNull(TEXT("Dynamic Material Instanceを1つ作る"), MID);
	TestTrue(TEXT("展示にホログラムのMaterialを付ける"), MID && Display->SkeletalModel->GetMaterial(0) == MID);
	AFacilitySign* Sign = Display->GetSign();
	if (TestNotNull(TEXT("名前表示"), Sign))
	{
		TestTrue(TEXT("名前表示：定義の名前"), Display->SignTitle.EqualTo(NetDef->DisplayName) && !Display->bSignDimmed);
		TestTrue(TEXT("名前表示：現在の試用対象"), Sign->Subtitle.EqualTo(Display->SignSubtitle));
	}
	const int32 InitialSwitches = Display->SwitchCount;

	// 同じ対象の再選択（Subsystemは通知する）：切り替えない。
	TestTrue(TEXT("アミを選び直す"), Gadgets->SelectTestGadget(NetId));
	TestEqual(TEXT("再選択では切り替えない"), Display->SwitchCount, InitialSwitches);
	TestTrue(TEXT("再選択でも展示中のまま"), Display->GetPhase() == EBoarHologramDisplayPhase::Showing);

	// 変更：消去→Mesh差し替え→形成→展示中。
	TestTrue(TEXT("ボアレーダーを試用対象にする"), Gadgets->SelectTestGadget(RadarId));
	TestTrue(TEXT("変更：前のホログラムを消す"), Display->GetPhase() == EBoarHologramDisplayPhase::Dissolving);
	TestEqual(TEXT("変更：切り替えの行き先"), Display->GetTargetGadgetId(), RadarId);
	Display->Tick(Display->DissolveDuration + 0.01f);
	TestTrue(TEXT("変更：消去の後は形成"), Display->GetPhase() == EBoarHologramDisplayPhase::Forming);
	TestTrue(TEXT("変更：ボアレーダーはStatic Meshで描く"), Display->StaticModel->IsVisible() && !Display->SkeletalModel->IsVisible());
	Settle();
	TestTrue(TEXT("変更：形成の後は展示中"), Display->GetPhase() == EBoarHologramDisplayPhase::Showing);
	TestEqual(TEXT("変更：ボアレーダーを展示"), Display->GetDisplayedGadgetId(), RadarId);
	TestTrue(TEXT("変更：Dynamic Material Instanceを作り直さない"), Display->HologramMID == MID && Display->StaticModel->GetMaterial(0) == MID);
	if (Sign)
		TestTrue(TEXT("変更：名前表示が新しい対象"), Display->SignTitle.EqualTo(RadarDef->DisplayName));

	// 連続した変更：途中の対象を経ず、最後に確定した対象で終わる。
	TestTrue(TEXT("連続変更1"), Gadgets->SelectTestGadget(NetId));
	Display->Tick(0.05f);
	TestTrue(TEXT("連続変更2"), Gadgets->SelectTestGadget(RadarId));
	TestTrue(TEXT("連続変更3"), Gadgets->SelectTestGadget(NetId));
	TestEqual(TEXT("連続変更：行き先は最新"), Display->GetTargetGadgetId(), NetId);
	Settle();
	TestEqual(TEXT("連続変更：最新の対象を展示"), Display->GetDisplayedGadgetId(), NetId);
	TestTrue(TEXT("連続変更：展示中で終わる"), Display->GetPhase() == EBoarHologramDisplayPhase::Showing);
	TestTrue(TEXT("連続変更：アミのMeshで終わる"), Display->SkeletalModel->IsVisible() && !Display->StaticModel->IsVisible());

	// 古い読み込みの完了は使わない：通し番号は切り替えごとに進む。
	const uint32 SerialBefore = Display->LoadSerial;
	TestTrue(TEXT("読み込みの通し番号を進める変更"), Gadgets->SelectTestGadget(RadarId));
	TestTrue(TEXT("切り替えで通し番号が進む"), Display->LoadSerial > SerialBefore);
	Settle();

	// 無効な対象：未登録のIdは選べず、展示は変わらない。直接渡しても何も展示しない（落ちない）。
	TestFalse(TEXT("未登録のIdは選べない"), Gadgets->SelectTestGadget(TEXT("HologramTest_Unknown")));
	TestEqual(TEXT("未登録のIdでは展示は変わらない"), Display->GetDisplayedGadgetId(), RadarId);
	Display->SwitchTo(TEXT("HologramTest_Unknown"), true);
	TestTrue(TEXT("無効な対象：展示なし"), Display->GetPhase() == EBoarHologramDisplayPhase::Hidden);
	TestTrue(TEXT("無効な対象：展示中のIdなし"), Display->GetDisplayedGadgetId().IsNone());
	TestTrue(TEXT("無効な対象：Meshを描かない"), !Display->StaticModel->IsVisible() && !Display->SkeletalModel->IsVisible());
	Display->SwitchTo(RadarId, true);
	TestEqual(TEXT("無効な対象の後も正しい対象へ戻せる"), Display->GetDisplayedGadgetId(), RadarId);

	// 未選択へ：消してから展示なし。名前表示は「未選択」。
	Gadgets->ClearTestGadget();
	Settle();
	TestTrue(TEXT("未選択：展示なし"), Display->GetPhase() == EBoarHologramDisplayPhase::Hidden);
	TestTrue(TEXT("未選択：Meshを描かない"), !Display->StaticModel->IsVisible() && !Display->SkeletalModel->IsVisible());
	if (Sign)
		TestTrue(TEXT("未選択：名前表示は未選択（減光）"), Display->SignTitle.EqualTo(Display->NoTargetTitle) && Display->bSignDimmed);

	// 展示は進行・装備・セーブを変えない。
	TestTrue(TEXT("解放状態は変わらない"), Instance->Progress->UnlockedGadgetIds.Num() == UnlockedBefore.Num()
		&& Instance->Progress->UnlockedGadgetIds.Includes(UnlockedBefore));
	TestTrue(TEXT("保存した装備は変わらない"), Instance->Progress->GadgetLoadout == LoadoutBefore);
	TestTrue(TEXT("ギアチップは変わらない"), Instance->Progress->SpecialCoinIds.Num() == CoinsBefore.Num());
	TestFalse(TEXT("展示はセーブを書かない"), UGameplayStatics::DoesSaveGameExist(SlotName, 0));

	// EndPlay：購読を外し、Tickを止める。以後の変更通知で展示は動かない。
	TestTrue(TEXT("EndPlay前は購読中"), Gadgets->OnTestGadgetChanged.IsAlreadyBound(Display, &ABoarGadgetHologramDisplay::RefreshFromTestTarget));
	const int32 SwitchesBeforeEnd = Display->SwitchCount;
	Display->RouteEndPlay(EEndPlayReason::Destroyed);
	TestFalse(TEXT("EndPlayで購読を外す"), Gadgets->OnTestGadgetChanged.IsAlreadyBound(Display, &ABoarGadgetHologramDisplay::RefreshFromTestTarget));
	TestFalse(TEXT("EndPlayでTickを止める"), Display->IsActorTickEnabled());
	TestFalse(TEXT("EndPlayで読み込み要求を残さない"), Display->LoadHandle.IsValid());
	TestTrue(TEXT("EndPlay後の変更通知"), Gadgets->SelectTestGadget(NetId));
	TestEqual(TEXT("EndPlay後は切り替えない"), Display->SwitchCount, SwitchesBeforeEnd);
	Display->Destroy();
	return true;
}
#endif
