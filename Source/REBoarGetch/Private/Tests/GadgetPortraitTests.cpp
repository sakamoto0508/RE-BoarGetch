#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Core/BoarGameInstance.h"
#include "Core/BoarFacilityGameMode.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "GadgetDataAsset.h"
#include "Save/BoarSaveGame.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/Facility/BoarGadgetPortraitImage.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "Player/BoarPlayerController.h"
#include "Player/BoarPlayerCharacter.h"

// ガジェット紹介画像の3つの見え方（シルエット・ホログラム・カラー）の回帰テスト。
// 状態は既存の解放情報とギアチップから決まり（UIは独自の解放フラグを持たない）、保存に失敗したらカラーにしない。
// ユーザーのセーブに触れないよう、存在しない専用スロットを使い、書き込みも失敗させる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetPortraitPresenterTest, "REBoarGetch.Spec.GadgetPortrait.Presenter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarGadgetPortraitImageTest, "REBoarGetch.Spec.GadgetPortrait.Image",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	const TCHAR* PortraitNetPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_NetGadget.BP_NetGadget_C");
	const TCHAR* PortraitRadarPath = TEXT("/Game/REBoarGetch/BP/Gadget/BP_BoarRadarGadget.BP_BoarRadarGadget_C");
	const TCHAR* PortraitMaterialPath = TEXT("/Game/REBoarGetch/UI/GadgetPortrait/MI_UI_GadgetPortrait.MI_UI_GadgetPortrait");
	const TCHAR* PlaceholderPath = TEXT("/Game/REBoarGetch/UI/GadgetPortrait/T_GadgetPortrait_Placeholder.T_GadgetPortrait_Placeholder");

	float PortraitScalar(const UBoarGadgetPortraitImage* Image, FName Name)
	{
		const auto* Material = Cast<UMaterialInstanceDynamic>(Image->GetBrush().GetResourceObject());
		float Value = -1.f;
		if (Material)
			Material->GetScalarParameterValue(FMaterialParameterInfo(Name), Value);
		return Value;
	}
}

bool FBoarGadgetPortraitPresenterTest::RunTest(const FString& Parameters)
{
	const auto NetClass = LoadClass<AGadgetBase>(nullptr, PortraitNetPath);
	const auto RadarClass = LoadClass<AGadgetBase>(nullptr, PortraitRadarPath);
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	if (!TestTrue(TEXT("本編のガジェットとPlayer"), NetClass && RadarClass && PlayerClass))
		return false;
	auto* NetDef = const_cast<UGadgetDataAsset*>(NetClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition());
	auto* RadarDef = const_cast<UGadgetDataAsset*>(RadarClass->GetDefaultObject<AGadgetBase>()->GetGadgetDefinition());
	if (!TestTrue(TEXT("ガジェット定義"), NetDef && RadarDef))
		return false;
	TestNotNull(TEXT("本編の定義に紹介画像が登録されている（アミ）"), NetDef->PortraitImage.Get());
	TestNotNull(TEXT("本編の定義に紹介画像が登録されている（ボアレーダー）"), RadarDef->PortraitImage.Get());
	const FName NetId = NetDef->GadgetId;
	const FName RadarId = RadarDef->GadgetId;

	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	Instance->SaveSlotName = TEXT("REBoarGetch_Automation_") + FGuid::NewGuid().ToString();
	Instance->GadgetCatalog = {NetClass, RadarClass};
	Instance->InitializeStandalone();
	Instance->bSaveLoadFailed = true;
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	// 必要枚数・短い説明はメモリ上だけ変える（スコープを抜けると戻る。Packageは保存しない）。
	TGuardValue<int32> RadarNeed(RadarDef->RequiredSpecialCoinCount, 1);
	TGuardValue<FText> RadarTeaser(RadarDef->TeaserText, FText::FromString(TEXT("探索を補助するギア")));
	Instance->Progress->UnlockedGadgetIds = {NetId};
	Instance->Progress->SpecialCoinIds.Reset();

	World->SetGameMode(FURL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarFacilityGameMode"), TRAVEL_Absolute));
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass);
	auto* Gadgets = Instance->GetSubsystem<UBoarGadgetSubsystem>();
	if (!TestTrue(TEXT("Lab・Controller・Player"), PC && Player && Gadgets))
		return false;
	PC->Possess(Player);
	Player->GetGadgetComponent()->InitializeResolvedLoadout({NetClass, nullptr, nullptr, nullptr}, Gadgets, true);

	auto* Presenter = NewObject<UBoarLoadoutPresenter>();
	if (!TestTrue(TEXT("Labで接続"), Presenter->Initialize(PC, true)))
		return false;
	TestTrue(TEXT("解放タブへ"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Unlock)));
	const int32 RadarIndex = Presenter->FindCandidate(RadarId);

	// 未解放・条件未達成：シルエット。名前と大まかな用途だけを公開し、状態はラベルでも示す。
	const FBoarLoadoutEntryViewData Locked = Presenter->GetCandidate(RadarIndex);
	TestTrue(TEXT("未解放・条件未達成"), Locked.UnlockState == EBoarGadgetUnlockState::Locked);
	TestEqual(TEXT("未解放のラベル"), Locked.Badge.ToString(), FString(TEXT("未解放")));
	TestTrue(TEXT("名前は公開する"), Locked.Name.EqualTo(RadarDef->DisplayName));
	TestEqual(TEXT("説明は大まかな用途だけ"), Locked.Description.ToString(), FString(TEXT("探索を補助するギア")));
	TestTrue(TEXT("必要枚数と現在の枚数"), Locked.State.ToString().Contains(TEXT("0")) && Locked.State.ToString().Contains(TEXT("必要 1枚")));
	TestTrue(TEXT("画像は定義の紹介画像"), Locked.Portrait == RadarDef->PortraitImage.Get());

	// 未解放・条件達成：ホログラム。条件を満たしただけでは解放済み（カラー）にしない。
	Instance->Progress->SpecialCoinIds = {TEXT("C1")};
	const FBoarLoadoutEntryViewData Ready = Presenter->GetCandidate(RadarIndex);
	TestTrue(TEXT("解放可能"), Ready.UnlockState == EBoarGadgetUnlockState::Unlockable);
	TestEqual(TEXT("解放可能のラベル"), Ready.Badge.ToString(), FString(TEXT("解放可能")));
	TestFalse(TEXT("条件達成だけでは解放されない"), Gadgets->IsGadgetUnlocked(RadarId));

	// 保存に失敗した解放は、解放済みの見え方へ切り替えない。
	AddExpectedError(TEXT("\\[Save\\] Progress could not be saved\\."), EAutomationExpectedErrorFlags::Contains, 1);
	const FBoarLoadoutActionResult Failed = Presenter->ChooseCandidate(RadarIndex);
	TestTrue(TEXT("保存失敗は成功に見せない"), Failed.bError && !Failed.bUnlocked);
	TestTrue(TEXT("保存失敗のあともホログラムのまま"), Presenter->GetCandidate(RadarIndex).UnlockState == EBoarGadgetUnlockState::Unlockable);

	// 解放済み：カラー。詳しい説明を出す。
	Instance->Progress->UnlockedGadgetIds.Add(RadarId);
	const FBoarLoadoutEntryViewData Unlocked = Presenter->GetCandidate(RadarIndex);
	TestTrue(TEXT("解放済み"), Unlocked.UnlockState == EBoarGadgetUnlockState::Unlocked);
	TestEqual(TEXT("解放済みのラベル"), Unlocked.Badge.ToString(), FString(TEXT("解放済み")));
	TestTrue(TEXT("解放後は詳しい説明"), Unlocked.Description.EqualTo(RadarDef->Description));

	// 装備タブ：解放済みだけで、状態ラベルは出さない（未解放のシルエットを候補に足さない）。
	TestTrue(TEXT("装備タブへ"), Presenter->ChooseLabMode(static_cast<int32>(EBoarLabMode::Equip)));
	for (int32 Index = 0; Index < Presenter->GetCandidateCount(); ++Index)
	{
		const FBoarLoadoutEntryViewData Equip = Presenter->GetCandidate(Index);
		TestTrue(TEXT("装備タブの候補は解放済みだけ"), Equip.UnlockState == EBoarGadgetUnlockState::Unlocked);
		TestTrue(TEXT("装備タブでは状態ラベルなし"), Equip.Badge.IsEmpty());
	}

	// 紹介画像が無い定義：表示アイコン、それも無ければnullptr（表示側が共通のPlaceholderを出す）。
	{
		TGuardValue<TObjectPtr<UTexture2D>> NoNetPortrait(NetDef->PortraitImage, nullptr);
		TestTrue(TEXT("紹介画像が無ければ表示アイコン"), Presenter->GetCandidate(Presenter->FindCandidate(NetId)).Portrait == NetDef->DisplayIcon.Get());
	}
	{
		TGuardValue<TObjectPtr<UTexture2D>> NoRadarPortrait(RadarDef->PortraitImage, nullptr);
		TGuardValue<TObjectPtr<UTexture2D>> NoRadarIcon(RadarDef->DisplayIcon, nullptr);
		TestNull(TEXT("どちらも無ければnullptr"), Presenter->GetCandidate(Presenter->FindCandidate(RadarId)).Portrait);
	}
	return true;
}

bool FBoarGadgetPortraitImageTest::RunTest(const FString& Parameters)
{
	auto* Material = LoadObject<UMaterialInterface>(nullptr, PortraitMaterialPath);
	auto* Placeholder = LoadObject<UTexture2D>(nullptr, PlaceholderPath);
	auto* Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/REBoarGetch/UI/GadgetPortrait/T_GadgetPortrait_BoarRadar.T_GadgetPortrait_BoarRadar"));
	if (!TestTrue(TEXT("共通Material・Placeholder・紹介画像"), Material && Placeholder && Texture))
		return false;

	auto MakeImage = [&]()
	{
		auto* Image = NewObject<UBoarGadgetPortraitImage>(GetTransientPackage());
		Image->PortraitMaterial = Material;
		Image->PlaceholderTexture = Placeholder;
		return Image;
	};
	UBoarGadgetPortraitImage* A = MakeImage();
	UBoarGadgetPortraitImage* B = MakeImage();

	A->SetPortrait(Texture, EBoarGadgetUnlockState::Locked);
	B->SetPortrait(Texture, EBoarGadgetUnlockState::Unlocked);
	TestEqual(TEXT("シルエット：ホログラム0"), PortraitScalar(A, TEXT("HologramAmount")), 0.f);
	TestEqual(TEXT("シルエット：カラー0"), PortraitScalar(A, TEXT("ColorAmount")), 0.f);
	TestEqual(TEXT("カラー：カラー1"), PortraitScalar(B, TEXT("ColorAmount")), 1.f);
	TestTrue(TEXT("画像ごとに別のInstance（他の画像の見え方を変えない）"),
		A->GetBrush().GetResourceObject() != B->GetBrush().GetResourceObject());

	A->SetPortrait(Texture, EBoarGadgetUnlockState::Unlockable);
	TestEqual(TEXT("ホログラム：ホログラム1"), PortraitScalar(A, TEXT("HologramAmount")), 1.f);
	TestEqual(TEXT("ホログラム：カラー0"), PortraitScalar(A, TEXT("ColorAmount")), 0.f);
	TestEqual(TEXT("Aを変えてもBはカラーのまま"), PortraitScalar(B, TEXT("ColorAmount")), 1.f);

	// 解放演出用の入口：下からの形成・カラー化の範囲を直接指定できる。
	A->SetPortraitBlend(1.f, 1.f, 0.4f, 0.7f);
	TestEqual(TEXT("ColorReveal"), PortraitScalar(A, TEXT("ColorReveal")), 0.4f);
	TestEqual(TEXT("FormProgress"), PortraitScalar(A, TEXT("FormProgress")), 0.7f);

	// 画像が無ければ共通のPlaceholder。Placeholderも無ければ非表示（操作は止めない）。
	A->SetPortrait(nullptr, EBoarGadgetUnlockState::Locked);
	TestTrue(TEXT("画像が無ければPlaceholder"), A->GetDisplayedTexture() == Placeholder && A->GetVisibility() != ESlateVisibility::Hidden);
	UBoarGadgetPortraitImage* C = MakeImage();
	C->PlaceholderTexture = nullptr;
	C->SetPortrait(nullptr, EBoarGadgetUnlockState::Unlocked);
	TestEqual(TEXT("何も無ければ非表示"), C->GetVisibility(), ESlateVisibility::Hidden);
	return true;
}
#endif
