#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Components/Widget.h"
#include "UI/CRT/BoarCRTSettings.h"
#include "Tutorial/BoarTutorialTypes.h"
#include "BoarUIAuthoringLibrary.generated.h"

class UWidgetBlueprint;
class UPanelWidget;
class UUserWidget;
class UGameInstance;

// Editor専用：Widget BlueprintへTextBlockとUMGアニメーションを追加する自動化用関数です。
// PythonからResult画面の順表示アニメを再現可能に作成するために使用し、ゲーム実行時には含まれません。
/** EditorでWidget Blueprintに表示要素やアニメーションを追加する。 */
UCLASS()
class REBOARGETCH_API UBoarUIAuthoringLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	/** Widget Tree（名前・Class・Slot・Text）とアニメーション名を文字列で返します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static FString DescribeWidgetBlueprint(UObject* WidgetBlueprint);

	/** 指定PanelへTextBlockを追加（既存なら更新）します。StyleSourceのFont/色を複製しFontSizeだけ上書きします。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool EnsureTextBlock(UObject* WidgetBlueprint, FName WidgetName, FName ParentPanelName, int32 InsertIndex,
		FName StyleSourceName, const FText& Text, int32 FontSize, FLinearColor Color);

	/** 既存TextBlockの文字・書体（Typeface名、例 "Bold"）・色・アウトライン・影を設定します。FontSize<=0は維持します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool ConfigureTextBlockStyle(UObject* WidgetBlueprint, FName WidgetName, const FText& Text, int32 FontSize, FName Typeface,
		FLinearColor Color, int32 OutlineSize, FLinearColor OutlineColor, FVector2D ShadowOffset, FLinearColor ShadowColor);

	/** 指定Class・名前のWidgetを取得し、無ければ作成します。ParentPanelNameがNoneで木が空ならRootにします。bIsVariableでC++のBindWidget対象にします。返り値のPropertyはPythonから設定します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static UWidget* EnsureWidget(UObject* WidgetBlueprint, TSubclassOf<UWidget> WidgetClass, FName WidgetName, FName ParentPanelName, bool bIsVariable);

	/**
	 * 既存Widgetを新しいPanel（WrapperClass）で包みます。WrapperはWidgetが入っていたSlot（位置・Anchor・ZOrder）を引き継ぎ、
	 * Widgetはその唯一の子になります。既に同名のWrapperで包まれていれば何もせずtrueを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool WrapWidget(UObject* WidgetBlueprint, FName WidgetName, TSubclassOf<UPanelWidget> WrapperClass, FName WrapperName, bool bIsVariable);

	/**
	 * 検証用：Widgetを透明背景のRender Targetへ描き、PNGで保存します（PIEを使わずにUIを比較するため）。
	 * Frames回、Core TickerをDeltaTime秒ずつ進めてから描くので、CRTの信号演出の途中も撮影できます。
	 * BackgroundPngを指定すると、その画像（ゲーム画面のスクリーンショットなど）の上にWidgetを重ねて描きます。
	 * ScaleはDPI Scale（例：720pでは0.667）で、Sizeはその後の物理ピクセル数です。
	 */
	/** 検証用：Widget内のすべてのUBoarCRTScreenへ信号演出を送ります（Editor Worldでも動きます）。送った数を返します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static int32 PlayCRTSignalOnWidget(UUserWidget* Widget, EBoarCRTSignal Signal);

	/**
	 * 検証用：Result画面へ、確定済みの体裁にした仮のRunを渡します（オフスクリーン撮影専用。Gameplay・Saveには触れません）。
	 * StageConfigのStageIdとBoarUniqueIdを指定すると、NEWカードの名前・番号もStageConfigから解決されます。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool InitializeVerificationResult(UUserWidget* ResultWidget, FName StageId, const TArray<FName>& NewBoarUniqueIds,
		int32 SpecialCoinCount, int32 HousedCount, int32 TargetCount, float ClearTimeSeconds);

	/**
	 * 検証用：指定したカメラから見た位置に目的地マーカーを出します（オフスクリーン撮影専用）。Widgetはマーカー自体か、それを含むHUDです。
	 * 置き方の計算はゲームと同じものを使い、投影だけを水平画角から求めます。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool ShowVerificationDestinationMarker(UUserWidget* Widget, const FText& Label, FVector Target, FVector ViewLocation,
		FRotator ViewRotation, float HorizontalFOV, FVector2D ViewSize);

	/**
	 * 検証用：Editor Worldへ、指定した個体だけを捕獲済みにした仮の進行データを持つGameInstanceを一時的に設定します。
	 * 図鑑・展示選択のように、GameInstanceの進行データを読む画面をオフスクリーンで撮影するためのものです。
	 * ディスクのセーブは読み書きしません（GameInstanceのInitも呼びません）。CapturedBoarUniqueIdsの末尾が直近の捕獲になります。
	 * StageCatalogを渡すと、仮のGameInstanceのStageCatalogだけをそれに置き換えます（空ならGameInstance Classの設定のまま）。
	 * 撮影後は必ずEndVerificationProgressで外してください。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool BeginVerificationProgress(TSubclassOf<UGameInstance> GameInstanceClass, const TArray<FName>& CapturedBoarUniqueIds,
		const TArray<class UStageConfig*>& StageCatalog);

	/**
	 * 検証用：Editor Worldへ一時的なPlayerControllerを置き、WidgetのOwning Playerにします。
	 * 一覧の行などをGetOwningPlayer()で生成する画面を、オフスクリーンで描くためのものです。EndVerificationProgressで消します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool AttachVerificationPlayer(UUserWidget* Widget);

	/** 検証用：BeginVerificationProgressで設定したGameInstanceと、AttachVerificationPlayerで置いたPlayerControllerを外します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static void EndVerificationProgress();

	/** 検証用：int32の引数を1つだけ取るUFUNCTION（一覧の項目選択など）を名前で呼びます。該当しなければfalseを返します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool CallVerificationFunctionWithInt(UObject* Target, FName FunctionName, int32 Value);

	/** 検証用：Editor WorldでUser Widgetを生成します（Viewportへは追加しません）。RenderWidgetToPngと組み合わせて使います。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static UUserWidget* CreateVerificationWidget(TSubclassOf<UUserWidget> WidgetClass);

	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool RenderWidgetToPng(UUserWidget* Widget, FVector2D Size, const FString& AbsolutePngPath, float DeltaTime, int32 Frames, const FString& BackgroundPng, float Scale = 1.f);

	/**
	 * 配置済みのUser Widget（OldName）を、別のUser Widget Class（NewClass）の新しいWidget（NewName）へ置き換えます。
	 * 親のSlot（位置・Anchor・ZOrder）と、Named Slotへ入れた中身（ボタンなど）はそのまま引き継ぎます。旧Widgetは木から外します。
	 * すでにNewNameのWidgetがあれば何もせずtrueを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool ReplaceUserWidget(UObject* WidgetBlueprint, FName OldName, TSubclassOf<UUserWidget> NewClass, FName NewName);

	/**
	 * 検証用：選択表示だけを切り替えます（フォーカスを使えないオフスクリーン撮影用）。
	 * GameOverは0=Retry/1=Lobby、CRTメニュー項目を持つ画面は上から順の番号です。切り替えた場合true。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SetVerificationSelection(UUserWidget* Widget, int32 Index);

	/**
	 * 既存Widget（ボタンなど）を、User Widget（UserWidgetClass）のNamed Slot（SlotName）へ入れて包みます。
	 * User Widgetは元のSlot（位置・並び）を引き継ぎ、中身は親画面のWidget Treeに属したままなので、親のC++は同じ名前で探せます。
	 * すでにWrapperNameがあれば何もせずtrueを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool WrapWidgetInUserWidget(UObject* WidgetBlueprint, FName WidgetName, TSubclassOf<UUserWidget> UserWidgetClass, FName WrapperName, FName SlotName);

	/**
	 * 同じCanvasPanelにある複数の子（Anchorが中央(0.5,0.5)のもの）を、新しいCanvasPanel（GroupName）へまとめます。
	 * グループは中央Anchorで、画面中央からの矩形（RectCenterOffset＝左上、RectSize＝大きさ）に置き、子の見た目の位置は変えません。
	 * すでにGroupNameがあれば何もせずtrueを返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool GroupCanvasChildren(UObject* WidgetBlueprint, const TArray<FName>& ChildNames, FName GroupName, FVector2D RectCenterOffset, FVector2D RectSize);

	/**
	 * アセット（Package内の全Object）が参照しているOldObjectをNewObjectへ置き換えます。フォントの差し替えなどに使います。
	 * Blueprintなら再コンパイルが必要です（保存は呼び出し側）。置き換えた参照の数を返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static int32 ReplaceObjectReferencesInAsset(UObject* Asset, UObject* OldObject, UObject* NewObject);

	/** 検証用：Stage Select画面（UBoarLobbyWidget）へカタログを渡して表示します（オフスクリーン撮影用）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool ShowVerificationStageSelect(UUserWidget* Widget, const TArray<class UStageConfig*>& Stages, class UStageConfig* FallbackStage);

	/** 検証用：表示中のWidgetのTextBlockへ文字を入れます（ゲームの進行データが無いEditor Worldで、見た目を比べるため）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SetVerificationText(UUserWidget* Widget, FName TextName, const FText& Text);

	/**
	 * 検証用：表示中のWidgetのProgress Bar・Sliderへ量（0～1）を入れます。見つからなければfalse。
	 * Sliderは操作できる表示にします（Editor WorldにはAudioSubsystemが無く、設定画面のSliderが無効の見た目になるため）。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SetVerificationPercent(UUserWidget* Widget, FName BarName, float Percent);

	/**
	 * 検証用：檻HPゲージ（UCageHealthWidget）へ表示値を渡します。HP本体は持たないので、Editor Worldでも通常・被弾・低HPの見た目を撮影できます。
	 * 色は呼び出し側（UCageVisualComponentと同じ閾値・色）で決めて渡します。ゲージでなければfalse。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SetVerificationCagePresentation(UUserWidget* Widget, float Fraction, float Trail, FLinearColor Color, float Flash, float Pulse);

	/**
	 * 検証用：World SpaceのWidget Componentを、その場で1回Render Targetへ描きます。
	 * オフスクリーンのEditorではWidget ComponentがTickされず文字面が空のままになるため、固定カメラ撮影の直前に呼びます。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool DrawVerificationWidgetComponent(class UWidgetComponent* Component);

	/**
	 * 検証用：Boarの発見アイコンを、表示開始からElapsed秒の見た目で止めて表示します（Tickしない撮影用のWorld向け）。
	 * 再表示間隔は無視します。表示できなければfalse。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool PreviewVerificationDiscoveryIcon(class UBoarDiscoveryIconComponent* Component, float Elapsed);

	/**
	 * 検証用：-game の撮影中に、Pythonから任意のActor（撮影用のCameraActor等）をWorldへ出します。重なりは無視して必ず出します。
	 * PythonにはゲームWorldへActorを出すAPIが無いため使います。Mapは保存しません。出せなければnullptr。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification", meta = (WorldContext = "WorldContextObject"))
	static AActor* SpawnVerificationActor(const UObject* WorldContextObject, TSubclassOf<AActor> ActorClass, FTransform Transform);

	/**
	 * Curve FloatのKeyを、渡した(時刻, 値)の並びで丸ごと置き換えます（直線補間）。PythonからはRichCurveのKeyを編集できないため使います。
	 * 保存はしません。Curveが無ければfalse。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool SetCurveFloatKeys(class UCurveFloat* Curve, const TArray<FVector2D>& Keys);

	/**
	 * 検証用：一覧のPanel（PanelName）へ行Widget（UBoarLoadoutEntryの派生）を追加し、ラベル・選択・操作可否を設定します。
	 * Gadget Lab・図鑑の一覧を、進行データの無いEditor Worldでも見た目だけ再現するために使います。追加した数を返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static int32 AddVerificationEntries(UUserWidget* Widget, FName PanelName, TSubclassOf<UUserWidget> EntryClass,
		const TArray<FText>& Labels, int32 SelectedIndex, const TArray<bool>& Available);

	/** 検証用：PlayCRTFeedbackと同じタグ演出を再生します（画面の操作を経由せずに演出を撮影するため）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static int32 PlayVerificationFeedback(UUserWidget* Widget, FName Tag);

	/** 確認用：操作一覧を表示状態にします（bGamepadは最初のタブ）。オフスクリーン撮影用です。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI Authoring")
	static bool ShowVerificationControls(UUserWidget* Widget, bool bGamepad);

	/** 確認用：操作一覧の終了演出を始めます（撮影で出現から終了までを連続で描くため）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI Authoring")
	static bool DismissVerificationControls(UUserWidget* Widget);

	/**
	 * 確認用：Widgetの中の部品の有効・無効を切り替えます。Editorの撮影ではGameInstanceが無く、
	 * 設定値を持たない行（Tutorial ON/OFFなど）が無効表示になるため、実行時と同じ見た目で撮るために使います。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI Authoring")
	static bool SetVerificationWidgetEnabled(UUserWidget* Widget, FName WidgetName, bool bEnabled);

	/** 確認用：Widgetの中の部品の表示・非表示を切り替えます（進行データが無い撮影で、実行時に表示を切り替える欄を再現するため）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SetVerificationVisible(UUserWidget* Widget, FName WidgetName, bool bVisible);

	/** 確認用：Widgetの中のTextBlockの文字色を変えます（実行時に状態で色を変える欄を再現するため）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SetVerificationTextColor(UUserWidget* Widget, FName TextName, FLinearColor Color);

	/** 確認用：キー名（例 Gamepad_LeftShoulder）の表記を、ゲームと同じ表記関数で返します（PythonではFKeyを作れないため）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static FText GetVerificationKeyLabel(FName KeyName);

	/**
	 * 検証用：装備画面（UBoarLoadoutWidget）を、仮の進行で開きます（オフスクリーン撮影専用）。
	 * 自動テストと同じく、メモリ上だけのGameInstance（ディスクのセーブは読み書きしない）・施設のGameMode・Player Characterを
	 * 別のWorldに用意し、PresenterとSubsystemの実際の表示データで画面を作ります。撮影後は EndVerificationLoadout を呼んでください。
	 * @param InitialTab Labで最初に開くタブ（0 装備・1 解放・2 試用）。bLabがfalseならPauseの装備画面です。
	 * @param LoadoutIds スロット1〜4に置くGadgetId（Noneは空き）。一時装備として置くので保存はしません。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static UUserWidget* CreateVerificationLoadout(TSubclassOf<UUserWidget> WidgetClass, TSubclassOf<UGameInstance> GameInstanceClass,
		bool bLab, int32 InitialTab, const TArray<FName>& UnlockedIds, int32 GearChips, FName TestTarget,
		const TArray<FName>& LoadoutIds, bool bGamepadLabels);

	/**
	 * 検証用：装備画面の一覧（Tabs・Slots・Candidates）の項目を、フォーカス中の見た目にして詳細欄へ出します。
	 * Slate のフォーカスが無いオフスクリーン撮影で、黄色い枠と詳細欄を再現するためのものです。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool FocusVerificationLoadoutEntry(UUserWidget* Widget, FName ListName, int32 Index);

	/** 検証用：CreateVerificationLoadoutで用意したWorldとGameInstanceを片付けます。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static void EndVerificationLoadout();

	/**
	 * 検証用：装備画面（CreateVerificationLoadoutで開いたもの）の持ち主で、解放演出の画面を作ります（まだ始めません）。
	 * 先に RenderWidgetToPng で一度描いてから SeekVerificationUnlockReveal で時刻を決めて撮影してください。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static UUserWidget* CreateVerificationUnlockReveal(UUserWidget* Loadout, TSubclassOf<UUserWidget> RevealClass);

	/**
	 * 検証用：解放演出を、装備画面の表示データ（GadgetIdの候補）で始めた状態にし、Elapsed秒の見た目にします（解放・保存はしません）。
	 * 形成のSEは鳴らしません。bGamepadで確認ボタンの表記をゲームパッドにします。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SeekVerificationUnlockReveal(UUserWidget* Reveal, UUserWidget* Loadout, FName GadgetId, float Elapsed, bool bGamepad);

	/**
	 * 制作用：SceneCapture2Dで、Show Onlyに入れた物だけを背景透過のPNGへ書き出します（ガジェット紹介画像など）。
	 * 色はポストプロセス後（Final Color LDR）、透明度はHDRのシーン色の「不透明度の逆」から取り、縁は透明度で割り戻します。
	 * CaptureSize（正方形）で撮ってOutputSizeへ平均で縮小します。
	 * FillRatio が0より大きいときは、写った物の範囲（不透明な画素の外接矩形）を中央へ寄せ、長い辺が画像のFillRatioになる大きさへ切り出します
	 * （ガジェットごとの大きさ・余白をそろえるため）。0なら撮ったままの構図です。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Capture")
	static bool CaptureTransparentPng(class USceneCaptureComponent2D* Capture, int32 CaptureSize, int32 OutputSize, const FString& AbsolutePngPath,
		float FillRatio = 0.f);

	/** 確認用：タイトルのオプションパネルを開いた状態にします（オフスクリーン撮影用）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI Authoring")
	static bool OpenVerificationTitleOptions(UUserWidget* Widget);

	/** 確認用：Tutorialの表示の終了演出を始めます（Style 0=正常終了 1=実践成功 2=中断）。撮影で出現から終了までを連続で描くためです。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|UI Authoring")
	static bool HideVerificationTutorial(UUserWidget* Widget, uint8 Style);

	/**
	 * 検証用：Tutorialの共通表示（UBoarTutorialWidget）へ内容を差し込んで表示状態にします（オフスクリーン撮影用）。
	 * FocusOwnerを渡すと、Tutorial表示をFocusOwnerのRoot Canvasへ全面で重ね、FocusOwner内のFocusWidgetNameを強調します
	 * （Menuと強調を1枚で撮影するため。撮影はFocusOwnerを描画します）。FocusWidgetNameを「一覧の名前#番号」にすると、その一覧の子を番号で指します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool ShowVerificationTutorial(UUserWidget* Widget, uint8 Presentation, const FText& Message, const FText& InputLabel,
		const FText& ConfirmLabel, bool bConfirmWithMouse, bool bConfirmable, bool bDimBackground, UUserWidget* FocusOwner, FName FocusWidgetName);

	/** 検証用：通信（B）を、Catalogの定義の見出し・アイコン・本文のまま表示状態にします（オフスクリーン撮影用）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool ShowVerificationCommunication(UUserWidget* Widget, const FBoarTutorialDefinition& Definition);

	/** 検証用：引数の無いUFUNCTION（NextStageなど）をWidgetで呼び出します。見つからなければfalse。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool CallVerificationFunction(UObject* Target, FName FunctionName);

	/** Widget Blueprintの設計時Widget Treeから名前でWidgetを取得します（変数設定は変更しません）。見つからなければnullptr。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static UWidget* FindBlueprintWidget(UObject* WidgetBlueprint, FName WidgetName);

	/** 指定Widgetを子ごとWidget Treeから取り除きます。Rootは取り除けません。見つからなければfalse。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool RemoveWidget(UObject* WidgetBlueprint, FName WidgetName);

	/**
	 * 指定Widgetを別のPanelの末尾へ付け替えます（名前と変数の登録はそのまま）。既に同じPanelにあれば何もしません。
	 * 付け替え先のPanelが指定Widget自身かその子孫なら失敗します。見つからなければfalse。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool MoveWidget(UObject* WidgetBlueprint, FName WidgetName, FName NewParentPanelName);

	/** Event Graph・関数グラフのノード名を列挙します（未接続の入力ピンの値も添えます。削除はしません）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static FString DescribeBlueprintGraphs(UObject* Blueprint);

	/** Event Graphの全ノードとユーザー関数グラフ（Construction Scriptは残す）を削除し、削除したノード・関数を列挙して返します（処理をC++へ移した画面用）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static FString ClearBlueprintGraphs(UObject* Blueprint);

	/**
	 * 関数呼び出しノード（OldFunctionName）の呼び出し先をNewOwnerClass::NewFunctionNameへ差し替えます。
	 * 同じ名前のピンは接続と既定値を保ちます。差し替えたノードの数を返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static int32 RetargetFunctionCalls(UObject* Blueprint, FName OldFunctionName, UClass* NewOwnerClass, FName NewFunctionName);

	/**
	 * 関数呼び出しノード（FunctionName）を削除し、前のノードの実行ピンを次のノードへつなぎ直します（処理をC++へ移した呼び出し用）。
	 * 戻り値を使っているノードは消しません。削除したノードの数を返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static int32 RemoveFunctionCalls(UObject* Blueprint, FName FunctionName);

	/**
	 * 配置済みActorを、その子クラス（BPなど）のActorへ置き換えます。名前・ラベル・フォルダ・Transform・アタッチ・
	 * 編集済みのプロパティ（コンポーネントを含む）を引き継ぎ、同じLevelの他のActorやLevel Blueprintからの参照も新しいActorへ付け替えます。
	 * 置き換えた結果（失敗・付け替えた参照の数）を文字列で返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static FString ReplaceActorsWithSubclass(const TArray<AActor*>& Actors, TSubclassOf<AActor> NewClass);

	/**
	 * Level上の部品ActorをBlueprintのComponentとして取り込みます（Levelの部品は削除しません）。
	 * 位置はPivot（そのBPの配置Actor）からの相対Transformに変換します。bAsChildActorsがfalseなら各部品のRoot Componentを複製し、
	 * trueならChild Actor Componentとして取り込みます。作成したComponent名を返します。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static TArray<FName> AbsorbActorsIntoBlueprint(UBlueprint* Blueprint, AActor* Pivot, const TArray<AActor*>& Parts, bool bAsChildActors);

	/** BPのSCSに空のScene Component（RootName）をRootとして作り、既存のSCS Componentをすべてその直下へ付け直します（相対Transformは維持）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static bool RebuildBlueprintSceneRoot(UBlueprint* Blueprint, FName RootName);

	/**
	 * DescribeEditablePropertiesの出力（Prefix.Property=Value の行）から、BPへComponentを1つ復元します。
	 * ParentName（SCS）の下に付け、相対Transformは引数の値を使います。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static bool RestoreBlueprintComponentFromDescription(UBlueprint* Blueprint, FName ParentName, TSubclassOf<USceneComponent> ComponentClass,
		FName ComponentName, const FString& Description, const FString& Prefix, FTransform Relative);

	/** Blueprintの指定Component（SCS）のComponent Tagsに、Tagを追加します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static bool AddBlueprintComponentTag(UBlueprint* Blueprint, FName ComponentName, FName Tag);

	/** 同じLevel内（Level Blueprintを含む）でTargetsを参照しているObjectを列挙します（削除前の確認用）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static FString FindActorReferencers(const TArray<AActor*>& Targets);

	/** Actorとそのコンポーネントの編集可能なプロパティをテキストで返します（置き換え前後の比較用）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Level")
	static FString DescribeEditableProperties(AActor* Actor);

	/** CanvasPanelSlot上のWidgetのAnchor（Min/Max）とAlignmentを設定します。全面に広げるときはMin=(0,0)、Max=(1,1)、位置とサイズは余白です。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool SetCanvasSlotAnchors(UObject* WidgetBlueprint, FName WidgetName, FVector2D AnchorMin, FVector2D AnchorMax, FVector2D Alignment);

	/** Widgetを同じ親の中で指定の順番（0が最背面）へ移します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool SetChildOrder(UObject* WidgetBlueprint, FName WidgetName, int32 NewIndex);

	/** CanvasPanelSlot上のWidgetの位置・サイズ・AutoSizeを設定します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool SetCanvasSlotLayout(UObject* WidgetBlueprint, FName WidgetName, FVector2D Position, FVector2D Size, bool bAutoSize);

	/** 不透明度0→1、拡大→等倍、下からのSlideで登場するアニメを作成（既存は作り直し）します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool EnsureRevealAnimation(UObject* WidgetBlueprint, FName AnimationName, FName WidgetName,
		float Duration, float StartScale, float StartOffsetY);

	/** Periodごとに不透明度1→OffOpacityを切り替える点滅アニメを作成（既存は作り直し）します。ループ再生はWidget側で行います。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool EnsureBlinkAnimation(UObject* WidgetBlueprint, FName AnimationName, FName WidgetName,
		float Period, float OnDuration, float OffOpacity);

	/**
	 * 指定のKey列（X=秒、Y=値、Cubic補間）で不透明度と等倍拡大率を動かすアニメを作成（既存は作り直し）します。
	 * 空のKey列のTrackは作りません。長さは両Key列の最後の時刻です。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static bool EnsureKeyedAnimation(UObject* WidgetBlueprint, FName AnimationName, FName WidgetName,
		const TArray<FVector2D>& OpacityKeys, const TArray<FVector2D>& ScaleKeys);

	/** 検証用：Game Viewの次フレームをPNGで保存します（bShowUIでUMGを含めます）。要求中ならfalse。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool RequestVerificationScreenshot(const FString& AbsolutePngPath, bool bShowUI);
	UFUNCTION(BlueprintPure, Category = "REBoarGetch|Editor|Verification")
	static bool IsVerificationScreenshotPending();
	/** フォントファイル（TTF/OTF）からFontFaceアセットを作成または更新します（Import Factoryを使わないのでヘッドレスでも動きます）。保存は呼び出し側。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static class UFontFace* EnsureFontFaceFromFile(const FString& PackagePath, const FString& FontFilePath);
	/** 取り込み済みFontFaceから、Runtimeキャッシュの複合Font（Typeface名ごと）を作成または更新します。保存は呼び出し側で行います。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|UI")
	static class UFont* EnsureCompositeFont(const FString& PackagePath, const TArray<FName>& TypefaceNames, const TArray<class UFontFace*>& Faces);
	/**
	 * 音源1つをそのままの音量・ピッチで鳴らすSound Cueを作成または更新します。元の音源を変えずに、Sound Classなどを別に付けるために使います。
	 * 保存とその他の設定は呼び出し側で行います（Sound CueのFactoryは、Pythonから音源を渡せません）。
	 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Audio")
	static class USoundCue* EnsureSoundCue(const FString& PackagePath, class USoundWave* Wave);
	/** 検証用：Widget中央へ左クリック（押下→離す）をSlateへ送ります。実際のヒットテスト経由で届くかを確認できます。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SimulateLeftClickOnWidget(UWidget* Widget);
	/** 検証用：Widget中央付近でマウスを動かす入力をSlateへ送ります（ボタンは押しません）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SimulateMouseMoveOverWidget(UWidget* Widget);
	/** 検証用：キーの押下→離すをSlateへ送ります（フォーカス経路・PreviewKeyDownを通ります）。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SimulateKeyPress(FKey Key);
	/** 検証用：キー名（例 "Enter"）のキーを押下→RepeatCount回のキーリピート→離す順でSlateへ送ります。0回なら単押し。Pythonから FKey を作れないため名前で受けます。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static bool SimulateKeyHold(FName KeyName, int32 RepeatCount);
	/** 検証用：次回PIEを指定サイズの独立ウィンドウで開きます（設定ファイルには保存しません）。RestorePIEWindowで元に戻します。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static void UsePIENewWindow(int32 Width, int32 Height);
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static void RestorePIEWindow();
	/** 検証用：現在のLevelでPIEを独立ウィンドウ（指定サイズ）で開始します。一時Play設定を使い、エディタ設定は変更しません。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification")
	static void RequestPIEInNewWindow(int32 Width, int32 Height);
	/** 検証用：PIE World に指定IDの特別コイン（C++基底）を生成します。Resultのコイン数が実データ由来か確認するために使います。 */
	UFUNCTION(BlueprintCallable, Category = "REBoarGetch|Editor|Verification", meta = (WorldContext = "WorldContextObject"))
	static class ASpecialCoin* SpawnVerificationCoin(UObject* WorldContextObject, FName CoinId, FVector Location);
#endif
};
