#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "Core/BoarGameInstance.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"
#include "Player/BoarPlayerController.h"
#include "Title/BoarTitleFlow.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "UI/Common/BoarUIFlowComponent.h"
#include "UI/Menu/BoarControlsWidget.h"
#include "UI/Menu/BoarSettingsWidget.h"

namespace ControlsTests
{
	const TCHAR* ControlsWidgetPath = TEXT("/Game/REBoarGetch/BP/WBP/Menu/WBP_Controls_CRT.WBP_Controls_CRT_C");
	const TCHAR* SettingsWidgetPath = TEXT("/Game/REBoarGetch/BP/WBP/Menu/WBP_Settings_CRT.WBP_Settings_CRT_C");
	const TCHAR* PauseMenuWidgetPath = TEXT("/Game/REBoarGetch/BP/WBP/Menu/WBP_PauseMenu_CRT.WBP_PauseMenu_CRT_C");

	/** Axis2Dの移動と同じ割り当て：上はSwizzle、下はSwizzle＋Negate、左はNegate、右はそのまま。 */
	void MapDirection(UInputMappingContext* Context, const UInputAction* Action, const FKey& Key, int32 Direction)
	{
		FEnhancedActionKeyMapping& Mapping = Context->MapKey(Action, Key);
		if (Direction == 0 || Direction == 2)
			Mapping.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Context));
		if (Direction == 1 || Direction == 2)
			Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(Context));
	}

	FString Label(const UInputAction* Action, const UInputMappingContext* Context, bool bGamepad, const UInputAction* Hold = nullptr)
	{
		const TArray<const UInputAction*> Actions{Action};
		const TArray<const UInputMappingContext*> Contexts{Context};
		return UBoarInputDisplayLibrary::FormatControlLabel(Actions, Hold, Contexts, bGamepad).ToString();
	}

	FString KeyLabel(const FKey& Key) { return UBoarInputDisplayLibrary::GetKeyLabel(Key).ToString(); }

	/** イントロを終え、PRESS STARTで開始入力を待っている状態にする。 */
	void EnterWaitingForInput(FBoarTitleFlow& Flow)
	{
		Flow.BeginIntro();
		Flow.RequestLogo();
		Flow.NotifyLogoEntranceFinished();
		Flow.RequestBackgroundLoop();
		Flow.TryEnterWaitingForInput();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarControlsLabelTest, "REBoarGetch.Spec.Controls.InputLabel",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarControlsLabelTest::RunTest(const FString& Parameters)
{
	using namespace ControlsTests;
	auto* Context = NewObject<UInputMappingContext>();

	// 移動：WASDと矢印キー（Swizzle・Negateで方向を持つ割り当て）を「W」だけにせず、まとめて表記する。
	auto* Move = NewObject<UInputAction>();
	// 本番のIA_MoveはAxis2D。方向別の表記はAxis2DのActionにだけ付く（既定のBooleanでは方向なしのキーとして並ぶ）。
	Move->ValueType = EInputActionValueType::Axis2D;
	MapDirection(Context, Move, EKeys::W, 0);
	MapDirection(Context, Move, EKeys::S, 2);
	MapDirection(Context, Move, EKeys::A, 1);
	MapDirection(Context, Move, EKeys::D, 3);
	MapDirection(Context, Move, EKeys::Up, 0);
	MapDirection(Context, Move, EKeys::Down, 2);
	MapDirection(Context, Move, EKeys::Right, 3);
	MapDirection(Context, Move, EKeys::Left, 1);
	Context->MapKey(Move, EKeys::Gamepad_Left2D);
	TestEqual(TEXT("WASDと矢印キー"), Label(Move, Context, false), FString(TEXT("WASD / 矢印キー")));
	TestEqual(TEXT("ゲームパッドは左スティックだけ"), Label(Move, Context, true), KeyLabel(EKeys::Gamepad_Left2D));

	// 装備スロット：押しながら使うActionのキーを前に付け、4方向そろったD-padは1つの名前にまとめる。
	auto* Modifier = NewObject<UInputAction>();
	Context->MapKey(Modifier, EKeys::Gamepad_RightShoulder);
	Context->MapKey(Modifier, EKeys::LeftControl);
	const TPair<FKey, FKey> SlotKeys[] = {
		{EKeys::Gamepad_DPad_Up, EKeys::One}, {EKeys::Gamepad_DPad_Left, EKeys::Two},
		{EKeys::Gamepad_DPad_Right, EKeys::Three}, {EKeys::Gamepad_DPad_Down, EKeys::Four}};
	TArray<const UInputAction*> Slots;
	for (const TPair<FKey, FKey>& Keys : SlotKeys)
	{
		auto* Slot = NewObject<UInputAction>();
		Context->MapKey(Slot, Keys.Key);
		Context->MapKey(Slot, Keys.Value);
		Slots.Add(Slot);
	}
	const TArray<const UInputMappingContext*> Contexts{Context};
	TestEqual(TEXT("R1＋方向キー"), UBoarInputDisplayLibrary::FormatControlLabel(Slots, Modifier, Contexts, true).ToString(),
		KeyLabel(EKeys::Gamepad_RightShoulder) + TEXT(" + 方向キー"));
	TestEqual(TEXT("Ctrl＋1〜4"), UBoarInputDisplayLibrary::FormatControlLabel(Slots, Modifier, Contexts, false).ToString(),
		FString(TEXT("Ctrl + 1 / 2 / 3 / 4")));

	// 割り当ての無い操作は偽のキーを出さず「未設定」。
	const FString Unassigned = UBoarInputDisplayLibrary::GetUnassignedLabel().ToString();
	auto* Unmapped = NewObject<UInputAction>();
	TestEqual(TEXT("割り当て無し"), Label(Unmapped, Context, false), Unassigned);
	TestFalse(TEXT("キーが無いと判定"), UBoarInputDisplayLibrary::HasControlKeys(Slots, Unmapped, Contexts, true));
	TestEqual(TEXT("押しながら使うActionにキーが無ければ未設定"),
		UBoarInputDisplayLibrary::FormatControlLabel(Slots, Unmapped, Contexts, true).ToString(), Unassigned);
	auto* KeyboardOnly = NewObject<UInputAction>();
	Context->MapKey(KeyboardOnly, EKeys::LeftShift);
	TestEqual(TEXT("キーボードだけの操作はゲームパッドで未設定"), Label(KeyboardOnly, Context, true), Unassigned);
	auto* NoneKey = NewObject<UInputAction>();
	Context->MapKey(NoneKey, EKeys::Invalid);
	TestEqual(TEXT("空のキーの割り当ては数えない"), Label(NoneKey, Context, true), Unassigned);

	// 優先度：先のContextの割り当てを先に出し、同じキーは1回だけ。
	auto* Jump = NewObject<UInputAction>();
	auto* High = NewObject<UInputMappingContext>();
	auto* Low = NewObject<UInputMappingContext>();
	High->MapKey(Jump, EKeys::SpaceBar);
	Low->MapKey(Jump, EKeys::Enter);
	Low->MapKey(Jump, EKeys::SpaceBar);
	const TArray<const UInputAction*> JumpActions{Jump};
	const TArray<const UInputMappingContext*> Ordered{High, Low};
	TestEqual(TEXT("優先するContextが先・重複なし"),
		UBoarInputDisplayLibrary::FormatControlLabel(JumpActions, nullptr, Ordered, false).ToString(),
		KeyLabel(EKeys::SpaceBar) + TEXT(" / ") + KeyLabel(EKeys::Enter));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarControlsCatalogTest, "REBoarGetch.Spec.Controls.Catalog",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarControlsCatalogTest::RunTest(const FString& Parameters)
{
	using namespace ControlsTests;
	UClass* Class = LoadClass<UBoarControlsWidget>(nullptr, ControlsWidgetPath);
	if (!TestNotNull(TEXT("操作一覧のWidget"), Class))
		return false;
	const auto* Controls = GetDefault<UBoarControlsWidget>(Class);
	const TArray<FBoarControlsEntry>& Entries = Controls->GetEntries();
	if (!TestEqual(TEXT("移動4・ガチャメカ2・システム2"), Entries.Num(), 8))
		return false;

	// カテゴリの順（MOVEMENT → GADGET → SYSTEM）を崩さず、全項目がActionを持つ（キーをデータに直書きしない）。
	int32 PreviousCategory = 0;
	for (const FBoarControlsEntry& Entry : Entries)
	{
		TestTrue(TEXT("カテゴリ順"), static_cast<int32>(Entry.Category) >= PreviousCategory);
		PreviousCategory = static_cast<int32>(Entry.Category);
		TestFalse(TEXT("操作名がある"), Entry.Label.IsEmpty());
		TestTrue(TEXT("Actionを参照する"), !Entry.Actions.IsEmpty() && !Entry.Actions.Contains(nullptr));
	}

	// Titleと同じく、Controllerが無くてもGameplayの設定から入力表記を求められる。
	TArray<const UInputMappingContext*> Contexts;
	Controls->GetMappingContexts(Contexts);
	TestTrue(TEXT("Mapping Contextを取得"), Contexts.Num() >= 2);

	const FString Unassigned = UBoarInputDisplayLibrary::GetUnassignedLabel().ToString();
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const FBoarControlsEntry& Entry = Entries[Index];
		const TArray<const UInputAction*> Actions(Entry.Actions);
		for (const bool bGamepad : {true, false})
		{
			const FString Text = Controls->GetEntryInputLabel(Index, bGamepad).ToString();
			TestFalse(TEXT("空欄にしない"), Text.IsEmpty());
			// 割り当てが無い操作だけが「未設定」になる（偽のキーを出さない）。
			TestEqual(TEXT("未設定は割り当てが無いときだけ"), Text == Unassigned,
				!UBoarInputDisplayLibrary::HasControlKeys(Actions, Entry.HoldAction, Contexts, bGamepad));
		}
	}

	// 実際の割り当て（IMC_Default・IMC_Global・IMC_Facility）からの代表的な表記。
	TestEqual(TEXT("移動はWを単独で出さない"), Controls->GetEntryInputLabel(0, false).ToString(), FString(TEXT("WASD / 矢印キー")));
	TestEqual(TEXT("ジャンプ（ゲームパッド）"), Controls->GetEntryInputLabel(2, true).ToString(), KeyLabel(EKeys::Gamepad_FaceButton_Bottom));
	TestEqual(TEXT("ジャンプ（キーボード）"), Controls->GetEntryInputLabel(2, false).ToString(), KeyLabel(EKeys::SpaceBar));
	TestEqual(TEXT("ダッシュ（ゲームパッド）"), Controls->GetEntryInputLabel(3, true).ToString(), KeyLabel(EKeys::Gamepad_LeftShoulder));
	TestEqual(TEXT("ダッシュ（キーボード）"), Controls->GetEntryInputLabel(3, false).ToString(), KeyLabel(EKeys::LeftShift));
	TestEqual(TEXT("ガチャメカを使う（ゲームパッド）"), Controls->GetEntryInputLabel(4, true).ToString(), KeyLabel(EKeys::Gamepad_RightTrigger));
	TestEqual(TEXT("ガチャメカを使う（キーボード）"), Controls->GetEntryInputLabel(4, false).ToString(), KeyLabel(EKeys::LeftMouseButton));
	TestEqual(TEXT("インタラクト（キーボード）"), Controls->GetEntryInputLabel(7, false).ToString(), KeyLabel(EKeys::E));
	TestEqual(TEXT("インタラクト（ゲームパッド）"), Controls->GetEntryInputLabel(7, true).ToString(), KeyLabel(EKeys::Gamepad_FaceButton_Right));
	TestTrue(TEXT("ポーズはEscを含む"), Controls->GetEntryInputLabel(6, false).ToString().Contains(KeyLabel(EKeys::Escape)));
	TestFalse(TEXT("インタラクトは施設内だけと補足"), Entries[7].Note.IsEmpty());
	TestTrue(TEXT("範囲外は空"), Controls->GetEntryInputLabel(99, true).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarTitleControlsFlowTest, "REBoarGetch.Spec.TitleOptions.Controls",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarTitleControlsFlowTest::RunTest(const FString& Parameters)
{
	FBoarTitleFlow Flow;
	ControlsTests::EnterWaitingForInput(Flow);
	TestFalse(TEXT("パネルを開く前は開けない"), Flow.OpenControls());
	Flow.OpenOptions();

	TestTrue(TEXT("オプションから操作一覧を開く"), Flow.OpenControls());
	TestFalse(TEXT("連打しても開くのは1回だけ"), Flow.OpenControls());
	TestTrue(TEXT("操作一覧もオプションの表示中"), Flow.IsOptionsActive());
	TestTrue(TEXT("表示中の決定ではゲームを開始しない"), Flow.HandleConfirm() == EBoarTitleConfirmResult::Ignored);
	TestFalse(TEXT("操作一覧の表示中はパネルを閉じない"), Flow.CloseOptions());
	TestFalse(TEXT("操作一覧の表示中はリセット確認を開かない"), Flow.OpenResetConfirm());
	TestTrue(TEXT("操作一覧のまま"), Flow.GetState() == EBoarTitleState::Controls);

	TestTrue(TEXT("閉じるとパネルへ戻る"), Flow.CloseControls());
	TestFalse(TEXT("閉じるのは1回だけ"), Flow.CloseControls());
	TestTrue(TEXT("パネルの表示中"), Flow.GetState() == EBoarTitleState::Options);
	TestTrue(TEXT("パネルを閉じると入力待ち"), Flow.CloseOptions());
	TestTrue(TEXT("その後はゲームを開始できる"), Flow.HandleConfirm() == EBoarTitleConfirmResult::StartTransition);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarControlsMenuFlowTest, "REBoarGetch.Spec.Controls.PauseFlow",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarControlsMenuFlowTest::RunTest(const FString& Parameters)
{
	using namespace ControlsTests;
	// 検証用の世界には画面（Game Viewport）が無く、Widgetを画面へ足すたびに警告が出る。
	AddExpectedMessage(TEXT("No game viewport was found"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
	// 画面に出ていないWidgetは、入力モードのFocus先に渡した時に初めてSlateが作られ、その時点ではFocusを受けられない
	// （PauseMenuをUIFlowに登録しないためUI Onlyになり、Engineがエラーを出す）。本番では画面へ足した時に作られている。
	AddExpectedError(TEXT("Attempting to focus Non-Focusable widget"), EAutomationExpectedErrorFlags::Contains, 0);

	// Widgetの作成にはGameInstanceが要る。セーブ・設定ファイルには書き込まない（Widgetは画面に出ないため構築・破棄されない）。
	auto* Instance = NewObject<UBoarGameInstance>(GEngine);
	Instance->InitializeStandalone();
	UWorld* World = Instance->GetWorld();
	ON_SCOPE_EXIT
	{
		if (World->HasBegunPlay())
			World->EndPlay(EEndPlayReason::Quit);
		Instance->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	const FURL URL(nullptr, TEXT("?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	ACharacter* Pawn = World->SpawnActor<ACharacter>();
	if (!TestTrue(TEXT("検証用のController"), PC && Pawn))
		return false;
	PC->InitPlayerState();
	PC->SetAsLocalPlayerController();
	PC->SetPawn(Pawn);
	// CreateWidget(PC)はPlayerが付いたControllerにしか作らない。画面（Viewport）は無いまま、LocalPlayerだけを付ける。
	ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	LocalPlayer->PlayerController = PC;
	PC->Player = LocalPlayer;
	ON_SCOPE_EXIT
	{
		PC->Player = nullptr;
		LocalPlayer->PlayerController = nullptr;
	};
	UBoarUIFlowComponent* Flow = PC->GetUIFlow();
	PC->SettingsWidgetClass = LoadClass<UBoarSettingsWidget>(nullptr, SettingsWidgetPath);
	PC->ControlsWidgetClass = LoadClass<UBoarControlsWidget>(nullptr, ControlsWidgetPath);
	UClass* PauseMenuClass = LoadClass<UUserWidget>(nullptr, PauseMenuWidgetPath);
	if (!TestTrue(TEXT("UIFlowとWidgetの設定"), Flow && PC->SettingsWidgetClass && PC->ControlsWidgetClass && PauseMenuClass))
		return false;
	ON_SCOPE_EXIT { if (UGameplayStatics::IsGamePaused(PC)) PC->SetPause(false); };

	// Pause中（Pause Menuの停止理由を持つ）に、Pause Menuを親として設定画面を開く。
	// （UUserWidgetはAbstractで作れないため、本番のPause Menuを親に使う。UIFlowには登録しない）
	TestTrue(TEXT("Pause"), Flow->AcquirePause(EBoarPauseReason::PauseMenu));
	auto* PauseMenu = CreateWidget<UUserWidget>(PC, PauseMenuClass);
	if (!TestNotNull(TEXT("親のPause Menu"), PauseMenu))
		return false;
	PauseMenu->SetVisibility(ESlateVisibility::Visible);
	Flow->OpenSettingsMenu(PauseMenu, nullptr);
	UBoarSettingsWidget* Settings = Flow->SettingsWidget;
	if (!TestNotNull(TEXT("設定画面"), Settings))
		return false;
	Settings->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	auto* ReturnFocus = NewObject<UButton>(Settings);

	// 設定画面の［操作一覧］：UIFlowが子画面として開き、設定画面を隠す。停止理由には触れない。
	Settings->OnControlsRequested.Broadcast(ReturnFocus, true);
	UBoarControlsWidget* Controls = Flow->ControlsWidget;
	if (!TestNotNull(TEXT("操作一覧を開く"), Controls))
		return false;
	TestTrue(TEXT("開いた"), Flow->IsControlsOpen());
	TestTrue(TEXT("最初のタブは最後に使った機器"), Controls->IsShowingGamepad());
	TestEqual(TEXT("設定画面を隠す"), Settings->GetVisibility(), ESlateVisibility::Collapsed);
	TestTrue(TEXT("Pauseのまま"), UGameplayStatics::IsGamePaused(PC) && Flow->HoldsPause(EBoarPauseReason::PauseMenu));
	TestTrue(TEXT("Gameplay入力を止める"), Flow->BlocksGameplayInput());
	Settings->OnControlsRequested.Broadcast(ReturnFocus, false);
	TestTrue(TEXT("二重に開かない"), Flow->ControlsWidget == Controls && Controls->IsShowingGamepad());

	// 手動のタブ切替は、別の機器の入力があっても自動で戻らない（Widgetは機器の入力でタブを変えない）。
	Controls->SelectDevice(false);
	TestFalse(TEXT("手動でキーボードのタブへ"), Controls->IsShowingGamepad());

	// 戻る：操作一覧だけを閉じ、設定画面とPauseは残る。
	Flow->HandleMenuBack();
	TestFalse(TEXT("操作一覧を閉じた"), Flow->IsControlsOpen());
	TestTrue(TEXT("設定画面は開いたまま"), Flow->SettingsWidget == Settings);
	TestEqual(TEXT("設定画面を表示に戻す"), Settings->GetVisibility(), ESlateVisibility::SelfHitTestInvisible);
	TestTrue(TEXT("Pauseのまま（再開しない）"), UGameplayStatics::IsGamePaused(PC) && Flow->HoldsPause(EBoarPauseReason::PauseMenu));
	Flow->CloseControlsMenu();
	TestTrue(TEXT("二重に閉じても設定画面は残る"), Flow->SettingsWidget == Settings);

	// Widget側の戻る（×・Esc・ボタン）はUIFlowへ通知し、UIFlowが閉じる。閉じた後の通知は届かない。
	Settings->OnControlsRequested.Broadcast(ReturnFocus, false);
	UBoarControlsWidget* Second = Flow->ControlsWidget;
	if (!TestNotNull(TEXT("もう一度開く"), Second))
		return false;
	TestFalse(TEXT("今度はキーボードのタブ"), Second->IsShowingGamepad());
	// 画面の無いこのWorldでは、入力モード用に一時的に作られたSlateがすぐ破棄され、NativeDestructで操作一覧が非表示扱いになる
	// （RequestCloseは非表示の画面からは通知しない）。そのためWidgetの戻るの通知（OnClosed）を直接送る。
	Second->OnClosed.Broadcast();
	TestFalse(TEXT("Widgetの戻るで閉じる"), Flow->IsControlsOpen());
	Second->OnClosed.Broadcast();
	TestTrue(TEXT("閉じた後の戻るは設定画面を閉じない"), Flow->SettingsWidget == Settings);

	// 操作一覧を開いたまま設定画面を閉じても、操作一覧を残さない。
	Settings->OnControlsRequested.Broadcast(ReturnFocus, true);
	TestTrue(TEXT("3回目"), Flow->IsControlsOpen());
	Flow->CloseSettingsMenu();
	TestFalse(TEXT("設定画面と一緒に閉じる"), Flow->IsControlsOpen() || Flow->SettingsWidget != nullptr);
	TestTrue(TEXT("Pauseのまま"), UGameplayStatics::IsGamePaused(PC));

	// Level終了：開いたままでも片付ける。
	Flow->OpenSettingsMenu(PauseMenu, nullptr);
	if (Flow->SettingsWidget)
		Flow->SettingsWidget->OnControlsRequested.Broadcast(nullptr, true);
	Flow->Shutdown();
	TestFalse(TEXT("Shutdownで操作一覧を残さない"), Flow->IsControlsOpen());
	Flow->ReleasePause(EBoarPauseReason::PauseMenu, true);
	return true;
}

#endif
