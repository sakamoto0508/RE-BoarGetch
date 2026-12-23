#include "UI/Common/BoarUIAuthoringLibrary.h"

#if WITH_EDITOR
#include "WidgetBlueprint.h"
#include "Animation/WidgetAnimation.h"
#include "Animation/MovieScene2DTransformSection.h"
#include "Animation/MovieScene2DTransformTrack.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "UI/Common/BoarInputDisplayLibrary.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/Slider.h"
#include "Components/NamedSlotInterface.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/CanvasPanelSlot.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "K2Node_CallFunction.h"
#include "EdGraphSchema_K2.h"
#include "Engine/LevelScriptBlueprint.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "Serialization/FindReferencersArchive.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "UObject/UObjectHash.h"
#include "MovieScene.h"
#include "Sections/MovieSceneFloatSection.h"
#include "Tracks/MovieSceneFloatTrack.h"
#include "HighResScreenshot.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Item/SpecialCoin.h"
#include "Boar/BoarDiscoveryIconComponent.h"
#include "Curves/CurveFloat.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Editor.h"
#include "PlayInEditorDataTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Sound/SoundCue.h"
#include "Sound/SoundNodeWavePlayer.h"
#include "Sound/SoundWave.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "UObject/Package.h"
#include "Blueprint/UserWidget.h"
#include "Slate/WidgetRenderer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "TextureResource.h"
#include "ImageUtils.h"
#include "Containers/Ticker.h"
#include "Animation/UMGSequenceTickManager.h"
#include "Serialization/MemoryWriter.h"
#include "AssetCompilingManager.h"
#include "ShaderCompiler.h"
#include "ContentStreaming.h"
#include "UI/Gameplay/CageHealthWidget.h"
#include "Components/WidgetComponent.h"
#include "Widgets/SOverlay.h"
#include "Components/CanvasPanel.h"
#include "UI/Tutorial/BoarTutorialWidget.h"
#include "UI/Menu/BoarControlsWidget.h"
#include "UI/Menu/BoarTitleOptionsWidget.h"
#include "Widgets/Images/SImage.h"
#include "Engine/Texture2D.h"
#include "UObject/StrongObjectPtr.h"
#include "UI/CRT/BoarCRTScreen.h"
#include "UI/Gameplay/BoarDestinationMarkerWidget.h"
#include "UI/Gameplay/BoarResultWidget.h"
#include "Core/BoarGameInstance.h"
#include "Save/BoarSaveGame.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "UI/Gameplay/BoarGameOverWidget.h"
#include "UI/CRT/BoarCRTMenuEntry.h"
#include "UI/CRT/BoarCRTFeedbackLibrary.h"
#include "UI/Facility/BoarLoadoutEntry.h"
#include "UI/Facility/BoarLoadoutPresenter.h"
#include "UI/Facility/BoarLoadoutWidget.h"
#include "Gadget/BoarGadgetSubsystem.h"
#include "Gadget/GadgetBase.h"
#include "Gadget/GadgetComponent.h"
#include "Player/BoarPlayerCharacter.h"
#include "Player/BoarPlayerController.h"
#include "UI/Facility/BoarArchiveCard.h"
#include "UI/Menu/BoarLobbyWidget.h"
#include "UI/StageSelect/BoarStagePreviewActor.h"
#include "EngineUtils.h"
#include "Stage/StageConfig.h"
#include "Components/CanvasPanel.h"
#include "Stage/StageRunData.h"
#include "UI/Facility/BoarGadgetUnlockRevealWidget.h"

namespace VerificationAnimationAccess
{
	/** 検証描画用：UUserWidgetのprotectedなAnimation更新を、派生型のusing宣言経由で呼び出す。 */
	struct FAccess : UUserWidget
	{
		using UUserWidget::TickActionsAndAnimation;
	};

	void Tick(UUserWidget* Widget, float DeltaTime)
	{
		void (UUserWidget::*TickFunction)(float) = &FAccess::TickActionsAndAnimation;
		(Widget->*TickFunction)(DeltaTime);
		if (UUMGSequenceTickManager* Manager = UUMGSequenceTickManager::Get(Widget))
			Manager->ForceFlush();
	}
}

namespace
{
	void DescribeWidget(UWidget* Widget, int32 Depth, FString& Out)
	{
		if (!Widget)
			return;

		Out += FString::ChrN(Depth * 2, TEXT(' ')) + FString::Printf(TEXT("%s [%s] var=%d vis=%d"), *Widget->GetName(),
			*Widget->GetClass()->GetName(),
			Widget->bIsVariable ? 1 : 0,
			int32(Widget->GetVisibility()));
		if (const UTextBlock* Text = Cast<UTextBlock>(Widget))
			Out += FString::Printf(
				TEXT(" text=\"%s\" size=%.0f font=%s color=%s"), *Text->GetText().ToString(), Text->GetFont().Size,
				*GetNameSafe(Text->GetFont().FontObject), *Text->GetColorAndOpacity().GetSpecifiedColor().ToString());
		if (const UImage* Image = Cast<UImage>(Widget))
			Out += FString::Printf(TEXT(" res=%s tint=%s"), *GetNameSafe(Image->GetBrush().GetResourceObject()),
				*Image->GetColorAndOpacity().ToString());
		if (Widget->GetRenderOpacity() < 1.f)
			Out += FString::Printf(TEXT(" opacity=%.2f"), Widget->GetRenderOpacity());
		if (Widget->Slot)
			Out += FString::Printf(TEXT(" slot=%s"), *Widget->Slot->GetClass()->GetName());

		if (const UCanvasPanelSlot* Canvas = Cast<UCanvasPanelSlot>(Widget->Slot))
			Out += FString::Printf(
				TEXT(" pos=%s size=%s auto=%d anchors=%s align=%s"), *Canvas->GetPosition().ToString(),
				*Canvas->GetSize().ToString(),
				Canvas->GetAutoSize() ? 1 : 0, *Canvas->GetAnchors().Minimum.ToString(),
				*Canvas->GetAlignment().ToString());
		Out += TEXT("\n");

		if (const UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			for (int32 I = 0; I < Panel->GetChildrenCount(); ++I)
				DescribeWidget(Panel->GetChildAt(I), Depth + 1, Out);

		// 配置したUser WidgetのNamed Slotへ入れた中身（ボタンなど）も、親のWidget Treeに属するため続けて出力する。
		if (INamedSlotInterface* Host = Cast<INamedSlotInterface>(Widget); Host && !Cast<UPanelWidget>(Widget))
		{
			TArray<FName> SlotNames;
			Host->GetSlotNames(SlotNames);
			for (const FName SlotName : SlotNames)
				if (UWidget* Content = Host->GetContentForSlot(SlotName))
				{
					Out += FString::ChrN((Depth + 1) * 2, TEXT(' ')) + FString::Printf(TEXT("<slot %s>\n"), *SlotName.ToString());
					DescribeWidget(Content, Depth + 2, Out);
				}
		}
	}

	FFrameNumber ToFrame(const UMovieScene* Scene, float Seconds)
	{
		return (Seconds * Scene->GetTickResolution()).RoundToFrame();
	}
}

FString UBoarUIAuthoringLibrary::DescribeWidgetBlueprint(UObject* Object)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree)
		return TEXT("<not a widget blueprint>");

	FString Out = FString::Printf(TEXT("Parent=%s\n"), *GetNameSafe(WBP->ParentClass));
	DescribeWidget(WBP->WidgetTree->RootWidget, 0, Out);

	for (const UWidgetAnimation* Animation : WBP->Animations)
	{
		Out += FString::Printf(TEXT("Animation %s end=%.2f bindings="), *GetNameSafe(Animation),
			Animation ? Animation->GetEndTime() : 0.f);
		if (Animation) for (const FWidgetAnimationBinding& Binding : Animation->AnimationBindings) Out += Binding.
			WidgetName.ToString() + TEXT(" ");
		Out += TEXT("\n");
	}

	return Out;
}

bool UBoarUIAuthoringLibrary::EnsureTextBlock(UObject* Object, FName WidgetName, FName ParentPanelName,
                                              int32 InsertIndex,
                                              FName StyleSourceName, const FText& Text, int32 FontSize,
                                              FLinearColor Color)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || WidgetName.IsNone())
		return false;

	UTextBlock* TextBlock = Cast<UTextBlock>(WBP->WidgetTree->FindWidget(WidgetName));
	if (!TextBlock)
	{
		UPanelWidget* Parent = Cast<UPanelWidget>(WBP->WidgetTree->FindWidget(ParentPanelName));
		if (!Parent)
			return false;

		WBP->Modify();
		TextBlock = WBP->WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), WidgetName);

		if (InsertIndex >= 0 && InsertIndex <= Parent->GetChildrenCount()) Parent->
			InsertChildAt(InsertIndex, TextBlock);
		else
			Parent->AddChild(TextBlock);
		// 変数GUIDを登録する（未登録だとWidget Blueprintのコンパイルでensureが出る）。
		WBP->OnVariableAdded(WidgetName);
	}

	TextBlock->Modify();
	TextBlock->bIsVariable = true;

	if (const UTextBlock* Style = Cast<UTextBlock>(WBP->WidgetTree->FindWidget(StyleSourceName)))
	{
		TextBlock->SetFont(Style->GetFont());
		TextBlock->SetShadowOffset(Style->GetShadowOffset());
		TextBlock->SetShadowColorAndOpacity(Style->GetShadowColorAndOpacity());
	}

	FSlateFontInfo Font = TextBlock->GetFont();

	if (FontSize > 0)
		Font.Size = FontSize;

	TextBlock->SetFont(Font);
	TextBlock->SetText(Text);
	TextBlock->SetColorAndOpacity(FSlateColor(Color));
	TextBlock->SetJustification(ETextJustify::Center);

	if (UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(TextBlock->Slot))
		Slot->SetHorizontalAlignment(HAlign_Center);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

UWidget* UBoarUIAuthoringLibrary::EnsureWidget(UObject* Object, TSubclassOf<UWidget> WidgetClass, FName WidgetName,
                                               FName ParentPanelName, bool bIsVariable)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || !WidgetClass || WidgetName.IsNone())
		return nullptr;

	UWidget* Widget = WBP->WidgetTree->FindWidget(WidgetName);
	if (Widget && !Widget->IsA(WidgetClass))
		return nullptr;
	if (!Widget)
	{
		UPanelWidget* Parent = Cast<UPanelWidget>(WBP->WidgetTree->FindWidget(ParentPanelName));
		if (!Parent && (!ParentPanelName.IsNone() || WBP->WidgetTree->RootWidget))
			return nullptr;

		WBP->Modify();
		Widget = WBP->WidgetTree->ConstructWidget<UWidget>(WidgetClass, WidgetName);

		if (Parent)
			Parent->AddChild(Widget);
		else
			WBP->WidgetTree->RootWidget = Widget;

		WBP->OnVariableAdded(WidgetName);
	}

	Widget->Modify();
	Widget->bIsVariable = bIsVariable;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return Widget;
}

bool UBoarUIAuthoringLibrary::ReplaceUserWidget(UObject* Object, FName OldName, TSubclassOf<UUserWidget> NewClass, FName NewName)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || !NewClass || OldName.IsNone() || NewName.IsNone())
		return false;

	if (UWidget* Existing = WBP->WidgetTree->FindWidget(NewName))
	{
		// 前回の置き換えで変数登録が残っていた場合に備え、旧Widgetが木に無ければ登録も外す。
		if (!WBP->WidgetTree->FindWidget(OldName))
			WBP->OnVariableRemoved(OldName);
		return Existing->IsA(NewClass);
	}

	UUserWidget* Old = Cast<UUserWidget>(WBP->WidgetTree->FindWidget(OldName));
	UPanelWidget* Parent = Old ? Old->GetParent() : nullptr;
	if (!Parent)
		return false;

	WBP->Modify();
	Parent->Modify();
	Old->Modify();
	UUserWidget* New = WBP->WidgetTree->ConstructWidget<UUserWidget>(NewClass, NewName);

	// Named Slotの中身を先に移す。中身は親画面のWidget Treeに属したままなので、親のC++が名前で探せる。
	TArray<FName> SlotNames;
	Old->GetSlotNames(SlotNames);
	for (const FName SlotName : SlotNames)
	{
		if (UWidget* Content = Old->GetContentForSlot(SlotName))
		{
			Old->SetContentForSlot(SlotName, nullptr);
			New->SetContentForSlot(SlotName, Content);
		}
	}

	// 元のSlot（位置・Anchor）を新しいWidgetへ付け替え、旧Widgetは木から外す。
	if (!Parent->ReplaceChildAt(Parent->GetChildIndex(Old), New))
		return false;

	Old->Slot = nullptr;
	New->bIsVariable = Old->bIsVariable;
	WBP->OnVariableRemoved(OldName);
	WBP->OnVariableAdded(NewName);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::SetVerificationSelection(UUserWidget* Widget, int32 Index)
{
	if (UBoarGameOverWidget* GameOver = Cast<UBoarGameOverWidget>(Widget))
	{
		GameOver->PreviewSelection(Index);
		return true;
	}

	if (!Widget || !Widget->WidgetTree)
		return false;

	// 画面上の並び（上から順）で番号を付ける。
	TArray<UBoarCRTMenuEntry*> Entries;
	TFunction<void(UUserWidget*)> Collect = [&Entries, &Collect](UUserWidget* Owner)
	{
		Owner->WidgetTree->ForEachWidget([&Entries, &Collect](UWidget* Child)
		{
			if (UBoarCRTMenuEntry* Entry = Cast<UBoarCRTMenuEntry>(Child))
				Entries.Add(Entry);
			// 一覧の行（実行時に追加したUser Widget）の中にある項目も数える。
			else if (UUserWidget* Row = Cast<UUserWidget>(Child); Row && Row->WidgetTree)
				Collect(Row);
		});
	};
	Collect(Widget);
	// Canvasに置いた項目は画面の上から順、一覧（VerticalBoxなど）の行は並び順のまま。
	Entries.StableSort([](const UBoarCRTMenuEntry& A, const UBoarCRTMenuEntry& B)
	{
		const UCanvasPanelSlot* SA = Cast<UCanvasPanelSlot>(A.Slot);
		const UCanvasPanelSlot* SB = Cast<UCanvasPanelSlot>(B.Slot);
		return SA && SB && SA->GetPosition().Y < SB->GetPosition().Y;
	});

	for (int32 I = 0; I < Entries.Num(); ++I)
		Entries[I]->SetSelected(I == Index, true);

	return Entries.IsValidIndex(Index);
}

bool UBoarUIAuthoringLibrary::WrapWidgetInUserWidget(UObject* Object, FName WidgetName, TSubclassOf<UUserWidget> UserWidgetClass, FName WrapperName, FName SlotName)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || !UserWidgetClass || WrapperName.IsNone() || SlotName.IsNone())
		return false;

	if (UWidget* Existing = WBP->WidgetTree->FindWidget(WrapperName))
		return Existing->IsA(UserWidgetClass);

	UWidget* Target = WBP->WidgetTree->FindWidget(WidgetName);
	UPanelWidget* Parent = Target ? Target->GetParent() : nullptr;
	if (!Parent)
		return false;

	WBP->Modify();
	Parent->Modify();
	Target->Modify();
	UUserWidget* Wrapper = WBP->WidgetTree->ConstructWidget<UUserWidget>(UserWidgetClass, WrapperName);

	// 元のSlotをWrapperへ付け替えてから、Targetの古いSlot参照を外してNamed Slotへ入れる。
	if (!Parent->ReplaceChildAt(Parent->GetChildIndex(Target), Wrapper))
		return false;

	Target->Slot = nullptr;

	// 新規作成したばかりの画面では、Wrapperの木が空のまま作られる。空の木にはSlotが見つからず中身が捨てられるので、木が無い状態に戻してから入れる。
	if (Wrapper->WidgetTree && !Wrapper->WidgetTree->FindWidget(SlotName))
		Wrapper->WidgetTree = nullptr;

	Wrapper->SetContentForSlot(SlotName, Target);

	if (Wrapper->GetContentForSlot(SlotName) != Target)
		return false;

	WBP->OnVariableAdded(WrapperName);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::GroupCanvasChildren(UObject* Object, const TArray<FName>& ChildNames, FName GroupName, FVector2D RectCenterOffset, FVector2D RectSize)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || ChildNames.IsEmpty() || GroupName.IsNone())
		return false;

	if (WBP->WidgetTree->FindWidget(GroupName))
		return true;

	TArray<UWidget*> Children;
	UCanvasPanel* Parent = nullptr;
	for (const FName Name : ChildNames)
	{
		UWidget* Child = WBP->WidgetTree->FindWidget(Name);
		UCanvasPanelSlot* ChildSlot = Child ? Cast<UCanvasPanelSlot>(Child->Slot) : nullptr;
		const FAnchors Anchors = ChildSlot ? ChildSlot->GetAnchors() : FAnchors();
		// 中央Anchorの子だけを扱う（位置の付け替えを単純な平行移動にするため）。
		if (!ChildSlot || !Anchors.Minimum.Equals(FVector2D(.5, .5)) || !Anchors.Maximum.Equals(FVector2D(.5, .5)))
			return false;

		UCanvasPanel* ChildParent = Cast<UCanvasPanel>(Child->GetParent());
		if (Parent && ChildParent != Parent)
			return false;

		Parent = ChildParent;
		Children.Add(Child);
	}

	WBP->Modify();
	Parent->Modify();
	UCanvasPanel* Group = WBP->WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), GroupName);
	const int32 InsertIndex = Parent->GetChildIndex(Children[0]);
	UCanvasPanelSlot* GroupSlot = Parent->AddChildToCanvas(Group);
	Parent->ShiftChild(InsertIndex, Group);
	GroupSlot->SetAnchors(FAnchors(.5f, .5f));
	GroupSlot->SetAlignment(FVector2D::ZeroVector);
	GroupSlot->SetPosition(RectCenterOffset);
	GroupSlot->SetSize(RectSize);

	// グループの中心から見た位置へ付け替えると、子の画面上の位置は変わらない。
	const FVector2D GroupCenter = RectCenterOffset + RectSize * .5;
	for (UWidget* Child : Children)
	{
		const UCanvasPanelSlot* OldSlot = Cast<UCanvasPanelSlot>(Child->Slot);
		const FAnchorData Layout = OldSlot->GetLayout();
		const bool bAutoSize = OldSlot->GetAutoSize();
		const int32 ZOrder = OldSlot->GetZOrder();
		Child->Modify();
		Parent->RemoveChild(Child);
		UCanvasPanelSlot* NewSlot = Group->AddChildToCanvas(Child);
		FAnchorData NewLayout = Layout;
		NewLayout.Offsets.Left -= GroupCenter.X;
		NewLayout.Offsets.Top -= GroupCenter.Y;
		NewSlot->SetLayout(NewLayout);
		NewSlot->SetAutoSize(bAutoSize);
		NewSlot->SetZOrder(ZOrder);
	}

	WBP->OnVariableAdded(GroupName);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

int32 UBoarUIAuthoringLibrary::ReplaceObjectReferencesInAsset(UObject* Asset, UObject* OldObject, UObject* NewObject)
{
	if (!Asset || !OldObject || !NewObject || OldObject == NewObject)
		return 0;

	TMap<UObject*, UObject*> ReplacementMap;
	ReplacementMap.Add(OldObject, NewObject);

	// Widget Treeの各Widgetなど、Asset本体以外のObjectにも参照があるため、Package内を順に置き換える。
	TArray<UObject*> Objects;
	GetObjectsWithPackage(Asset->GetOutermost(), Objects, EGetObjectsFlags::IncludeNestedObjects);
	int32 Count = 0;
	for (UObject* Object : Objects)
	{
		FArchiveReplaceObjectRef<UObject> Replacer(Object, ReplacementMap, EArchiveReplaceObjectFlags::IgnoreOuterRef | EArchiveReplaceObjectFlags::IgnoreArchetypeRef);
		if (Replacer.GetCount() > 0)
		{
			Object->Modify();
			Count += Replacer.GetCount();
		}
	}

	if (Count > 0)
	{
		Asset->MarkPackageDirty();
		if (UBlueprint* Blueprint = Cast<UBlueprint>(Asset))
			FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	}

	return Count;
}

bool UBoarUIAuthoringLibrary::ShowVerificationStageSelect(UUserWidget* Widget, const TArray<UStageConfig*>& Stages, UStageConfig* FallbackStage)
{
	UBoarLobbyWidget* Lobby = Cast<UBoarLobbyWidget>(Widget);
	if (!Lobby)
		return false;

	Lobby->ShowStageCatalog(Stages, FallbackStage);
	return true;
}

bool UBoarUIAuthoringLibrary::SetVerificationPercent(UUserWidget* Widget, FName BarName, float Percent)
{
	UWidget* Target = Widget && Widget->WidgetTree ? Widget->WidgetTree->FindWidget(BarName) : nullptr;
	if (UProgressBar* Bar = Cast<UProgressBar>(Target))
	{
		Bar->SetPercent(FMath::Clamp(Percent, 0.f, 1.f));
		return true;
	}

	if (USlider* Slider = Cast<USlider>(Target))
	{
		Slider->SetIsEnabled(true);
		Slider->SetValue(FMath::Clamp(Percent, 0.f, 1.f));
		return true;
	}

	return false;
}

bool UBoarUIAuthoringLibrary::SetVerificationCagePresentation(UUserWidget* Widget, float Fraction, float Trail, FLinearColor Color, float Flash, float Pulse)
{
	UCageHealthWidget* Gauge = Cast<UCageHealthWidget>(Widget);
	if (!Gauge)
		return false;

	Gauge->SetPresentation(FMath::Clamp(Fraction, 0.f, 1.f), FMath::Clamp(Trail, 0.f, 1.f), Color, FMath::Clamp(Flash, 0.f, 1.f), FMath::Clamp(Pulse, 0.f, 1.f));
	return true;
}

bool UBoarUIAuthoringLibrary::DrawVerificationWidgetComponent(UWidgetComponent* Component)
{
	if (!Component || !Component->IsRegistered())
		return false;

	// 画面外判定と手動再描画の待ちを外し、Tickを1回だけ直接呼んで描かせます（設定は撮影用のWorldの中だけで変わり、保存しません）。
	Component->SetTickWhenOffscreen(true);
	Component->RequestRedraw();
	Component->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
	return Component->GetUserWidgetObject() != nullptr || Component->GetSlateWidget().IsValid();
}

AActor* UBoarUIAuthoringLibrary::SpawnVerificationActor(const UObject* WorldContextObject, TSubclassOf<AActor> ActorClass, FTransform Transform)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	if (!World || !ActorClass)
		return nullptr;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return World->SpawnActor<AActor>(ActorClass, Transform, Spawn);
}

bool UBoarUIAuthoringLibrary::PreviewVerificationDiscoveryIcon(UBoarDiscoveryIconComponent* Component, float Elapsed)
{
	if (!Component || !Component->IsRegistered())
		return false;

	// 撮影用のWorldはTickしないため、再表示間隔を外して表示を始め、指定時刻の見た目をその場で当てます。
	Component->LastShowTime = -1.0e9;
	if (!Component->ShowIcon())
		return false;

	Component->Elapsed = Elapsed;
	Component->ApplyPose(FBoarDiscoveryIconCurve::Evaluate(Elapsed, Component->Timeline));

	// Texture・Materialの非同期コンパイル中は既定の市松模様で描かれるため、撮影前に済ませておく。
	FAssetCompilingManager::Get().FinishAllCompilation();
	IStreamingManager::Get().StreamAllResources(5.f);
	return true;
}

bool UBoarUIAuthoringLibrary::SetCurveFloatKeys(UCurveFloat* Curve, const TArray<FVector2D>& Keys)
{
	if (!Curve)
		return false;

	Curve->Modify();
	Curve->FloatCurve.Reset();
	for (const FVector2D& Key : Keys)
	{
		const FKeyHandle Handle = Curve->FloatCurve.AddKey(static_cast<float>(Key.X), static_cast<float>(Key.Y));
		Curve->FloatCurve.SetKeyInterpMode(Handle, RCIM_Linear);
	}
	Curve->PostEditChange();
	return true;
}

bool UBoarUIAuthoringLibrary::SetVerificationText(UUserWidget* Widget, FName TextName, const FText& Text)
{
	UTextBlock* Block = Widget && Widget->WidgetTree ? Cast<UTextBlock>(Widget->WidgetTree->FindWidget(TextName)) : nullptr;
	if (!Block)
		return false;

	Block->SetText(Text);
	return true;
}

int32 UBoarUIAuthoringLibrary::AddVerificationEntries(UUserWidget* Widget, FName PanelName, TSubclassOf<UUserWidget> EntryClass,
	const TArray<FText>& Labels, int32 SelectedIndex, const TArray<bool>& Available)
{
	UPanelWidget* Panel = Widget && Widget->WidgetTree ? Cast<UPanelWidget>(Widget->WidgetTree->FindWidget(PanelName)) : nullptr;
	if (!Panel || !EntryClass)
		return 0;

	Panel->ClearChildren();
	for (int32 Index = 0; Index < Labels.Num(); ++Index)
	{
		UBoarLoadoutEntry* Entry = CreateWidget<UBoarLoadoutEntry>(Widget, EntryClass.Get());
		if (!Entry)
			continue;

		Panel->AddChild(Entry);
		Entry->Setup(Index, Labels[Index], Index == SelectedIndex);
		Entry->SetAvailable(!Available.IsValidIndex(Index) || Available[Index]);
		// 展示カードはゲームと同じ文言にする：写真の無い個体は写真欄に「写真未登録」、空き枠（EMPTY）は名前欄だけ。
		if (UBoarArchiveCard* Card = Cast<UBoarArchiveCard>(Entry))
		{
			const bool bEmptySlot = Labels[Index].ToString() == TEXT("EMPTY");
			Card->SetPortrait(nullptr, bEmptySlot ? FText::GetEmpty() : FText::FromString(TEXT("写真未登録")), FText::GetEmpty(),
				Index == SelectedIndex);
		}
	}

	return Panel->GetChildrenCount();
}

int32 UBoarUIAuthoringLibrary::PlayVerificationFeedback(UUserWidget* Widget, FName Tag)
{
	return UBoarCRTFeedbackLibrary::PlayCRTFeedback(Widget, Tag);
}

bool UBoarUIAuthoringLibrary::ShowVerificationControls(UUserWidget* Widget, bool bGamepad)
{
	auto* Controls = Cast<UBoarControlsWidget>(Widget);
	if (!Controls)
		return false;

	Controls->Open(bGamepad);
	return true;
}

bool UBoarUIAuthoringLibrary::DismissVerificationControls(UUserWidget* Widget)
{
	auto* Controls = Cast<UBoarControlsWidget>(Widget);
	if (!Controls)
		return false;

	Controls->Dismiss(false);
	return true;
}

bool UBoarUIAuthoringLibrary::SetVerificationWidgetEnabled(UUserWidget* Widget, FName WidgetName, bool bEnabled)
{
	UWidget* Child = Widget && Widget->WidgetTree ? Widget->WidgetTree->FindWidget(WidgetName) : nullptr;
	if (!Child)
		return false;

	Child->SetIsEnabled(bEnabled);
	return true;
}

bool UBoarUIAuthoringLibrary::SetVerificationVisible(UUserWidget* Widget, FName WidgetName, bool bVisible)
{
	UWidget* Child = Widget && Widget->WidgetTree ? Widget->WidgetTree->FindWidget(WidgetName) : nullptr;
	if (!Child)
		return false;

	Child->SetVisibility(bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	return true;
}

bool UBoarUIAuthoringLibrary::SetVerificationTextColor(UUserWidget* Widget, FName TextName, FLinearColor Color)
{
	UTextBlock* Block = Widget && Widget->WidgetTree ? Cast<UTextBlock>(Widget->WidgetTree->FindWidget(TextName)) : nullptr;
	if (!Block)
		return false;

	Block->SetColorAndOpacity(FSlateColor(Color));
	return true;
}

FText UBoarUIAuthoringLibrary::GetVerificationKeyLabel(FName KeyName)
{
	return UBoarInputDisplayLibrary::GetKeyLabel(FKey(KeyName));
}

namespace
{
	/** 装備画面の撮影用の、メモリ上だけのGameInstance（そのWorldを持つ）。 */
	TStrongObjectPtr<UBoarGameInstance> LoadoutVerificationInstance;
	TStrongObjectPtr<ULocalPlayer> LoadoutVerificationLocalPlayer;
	TWeakObjectPtr<APlayerController> LoadoutVerificationPlayer;
	bool bLoadoutVerificationGamepadLabels = false;
}

UUserWidget* UBoarUIAuthoringLibrary::CreateVerificationLoadout(TSubclassOf<UUserWidget> WidgetClass, TSubclassOf<UGameInstance> GameInstanceClass,
	bool bLab, int32 InitialTab, const TArray<FName>& UnlockedIds, int32 GearChips, FName TestTarget, const TArray<FName>& LoadoutIds,
	bool bGamepadLabels)
{
	EndVerificationLoadout();
	const TSubclassOf<ABoarPlayerCharacter> PlayerClass = LoadClass<ABoarPlayerCharacter>(nullptr,
		TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	if (!WidgetClass || !WidgetClass->IsChildOf<UBoarLoadoutWidget>() || !GameInstanceClass
		|| !GameInstanceClass->IsChildOf<UBoarGameInstance>() || !PlayerClass)
		return nullptr;

	// 自動テストと同じ作り方：存在しない専用スロットを使い、書き込みも失敗させてユーザーのセーブに触れない。
	UBoarGameInstance* Instance = NewObject<UBoarGameInstance>(GEngine, GameInstanceClass);
	Instance->SaveSlotName = TEXT("REBoarGetch_Verification_") + FGuid::NewGuid().ToString();
	Instance->InitializeStandalone();
	Instance->bSaveLoadFailed = true;
	LoadoutVerificationInstance.Reset(Instance);
	UWorld* World = Instance->GetWorld();
	Instance->Progress->UnlockedGadgetIds = TSet<FName>(UnlockedIds);
	Instance->Progress->SpecialCoinIds.Reset();
	for (int32 Index = 0; Index < GearChips; ++Index)
		Instance->Progress->SpecialCoinIds.Add(*FString::Printf(TEXT("VerificationChip%d"), Index));

	World->SetGameMode(FURL(nullptr, TEXT("?game=/Script/REBoarGetch.BoarFacilityGameMode"), TRAVEL_Absolute));
	auto* PC = World->SpawnActor<ABoarPlayerController>();
	auto* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass);
	auto* Gadgets = Instance->GetSubsystem<UBoarGadgetSubsystem>();
	if (!PC || !Player || !Gadgets)
	{
		EndVerificationLoadout();
		return nullptr;
	}
	PC->Possess(Player);
	TArray<TSubclassOf<AGadgetBase>> Slots;
	for (int32 Index = 0; Index < UGadgetComponent::GetGadgetSlotCount(); ++Index)
		Slots.Add(LoadoutIds.IsValidIndex(Index) ? Gadgets->FindGadgetClass(LoadoutIds[Index]) : nullptr);
	Player->GetGadgetComponent()->InitializeResolvedLoadout(Slots, Gadgets, true);
	if (!TestTarget.IsNone())
		Gadgets->SelectTestGadget(TestTarget);

	// CreateWidget(PC)はPlayerが付いたControllerにしか作らない。画面（Viewport）は無いまま、LocalPlayerだけを付ける。
	PC->SetAsLocalPlayerController();
	LoadoutVerificationLocalPlayer.Reset(NewObject<ULocalPlayer>(GEngine));
	LoadoutVerificationLocalPlayer->PlayerController = PC;
	PC->Player = LoadoutVerificationLocalPlayer.Get();
	// BeginPlay前のWorldではControllerの一覧に入らず、WidgetのOwning Player（LocalPlayer経由）を引けないため明示的に加える。
	World->AddController(PC);
	LoadoutVerificationPlayer = PC;

	auto* Loadout = CreateWidget<UBoarLoadoutWidget>(PC, WidgetClass.Get());
	if (!Loadout)
	{
		EndVerificationLoadout();
		return nullptr;
	}
	Loadout->SetLabContext(bLab);
	Loadout->SetInitialLabMode(static_cast<EBoarLabMode>(FMath::Clamp(InitialTab, 0, UBoarLoadoutPresenter::LabModeCount - 1)));
	Loadout->TakeWidget();
	// キー表記はNativeConstruct（最初の描画）で決まるため、FocusVerificationLoadoutEntryで上書きする。
	bLoadoutVerificationGamepadLabels = bGamepadLabels;
	return Loadout;
}

bool UBoarUIAuthoringLibrary::FocusVerificationLoadoutEntry(UUserWidget* Widget, FName ListName, int32 Index)
{
	auto* Loadout = Cast<UBoarLoadoutWidget>(Widget);
	if (!Loadout)
		return false;

	const TArray<TObjectPtr<UBoarLoadoutEntry>>* List = ListName == TEXT("Tabs") ? &Loadout->LabModeEntries
		: ListName == TEXT("Slots") ? &Loadout->SlotEntries
		: ListName == TEXT("Candidates") ? &Loadout->CandidateEntries
		: nullptr;
	UBoarLoadoutEntry* Entry = List && List->IsValidIndex(Index) ? (*List)[Index].Get() : nullptr;
	if (!Entry || !Entry->WidgetTree)
		return false;

	// 操作ガイドとタブのキー表記を、指定した機器の表記にする（実行時は最後に使った機器に合わせて切り替わる）。
	Loadout->bGamepadLabels = bLoadoutVerificationGamepadLabels;
	Loadout->RefreshInputLabels();

	// 行の中のCRT枠を「フォーカス中」の見た目にする（光の走査は撮影では使わない）。
	Entry->WidgetTree->ForEachWidget([](UWidget* Child)
	{
		if (auto* Frame = Cast<UBoarCRTMenuEntry>(Child))
			Frame->SetSelected(true, false);
	});
	if (ListName == TEXT("Slots"))
		Loadout->PreviewSlot(Index);
	else if (ListName == TEXT("Candidates"))
		Loadout->PreviewCandidate(Index);
	return true;
}

bool UBoarUIAuthoringLibrary::CaptureTransparentPng(USceneCaptureComponent2D* Capture, int32 CaptureSize, int32 OutputSize, const FString& AbsolutePngPath,
	float FillRatio)
{
	if (!Capture || OutputSize < 1 || CaptureSize < OutputSize || AbsolutePngPath.IsEmpty())
		return false;

	auto MakeTarget = [CaptureSize](ETextureRenderTargetFormat Format)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage());
		Target->RenderTargetFormat = Format;
		Target->ClearColor = FLinearColor(0.f, 0.f, 0.f, 1.f);
		Target->bAutoGenerateMips = false;
		Target->InitAutoFormat(CaptureSize, CaptureSize);
		Target->UpdateResourceImmediate(true);
		return Target;
	};

	UTextureRenderTarget2D* const PreviousTarget = Capture->TextureTarget;
	const ESceneCaptureSource PreviousSource = Capture->CaptureSource;
	Capture->bConsiderUnrenderedOpaquePixelAsFullyTranslucent = true;

	// 透明度：HDRのシーン色のAlphaは「不透明度の逆」（何も描かれない所が1）。
	UTextureRenderTarget2D* Hdr = MakeTarget(RTF_RGBA16f);
	Capture->TextureTarget = Hdr;
	Capture->CaptureSource = SCS_SceneColorHDR;
	Capture->CaptureScene();
	// 色：トーンマップ後の見た目（背景は黒なので、縁は透明度ぶん暗く混ざった色になる）。
	UTextureRenderTarget2D* Ldr = MakeTarget(RTF_RGBA8_SRGB);
	Capture->TextureTarget = Ldr;
	Capture->CaptureSource = SCS_FinalColorLDR;
	// 読み出し（ReadPixels）が描画命令の完了を待つ。
	Capture->CaptureScene();

	Capture->TextureTarget = PreviousTarget;
	Capture->CaptureSource = PreviousSource;

	TArray<FLinearColor> Coverage;
	TArray<FColor> Color;
	FTextureRenderTargetResource* HdrResource = Hdr->GameThread_GetRenderTargetResource();
	FTextureRenderTargetResource* LdrResource = Ldr->GameThread_GetRenderTargetResource();
	if (!HdrResource || !LdrResource || !HdrResource->ReadLinearColorPixels(Coverage) || !LdrResource->ReadPixels(Color)
		|| Coverage.Num() != CaptureSize * CaptureSize || Color.Num() != Coverage.Num())
		return false;

	// 切り出す範囲（撮影画像の画素）。既定は全体。
	double CropX = 0.0, CropY = 0.0, CropSide = CaptureSize;
	if (FillRatio > 0.f)
	{
		int32 MinX = CaptureSize, MinY = CaptureSize, MaxX = -1, MaxY = -1;
		for (int32 Y = 0; Y < CaptureSize; ++Y)
			for (int32 X = 0; X < CaptureSize; ++X)
				if (1.0 - Coverage[Y * CaptureSize + X].A > 0.03)
				{
					MinX = FMath::Min(MinX, X);
					MinY = FMath::Min(MinY, Y);
					MaxX = FMath::Max(MaxX, X);
					MaxY = FMath::Max(MaxY, Y);
				}
		if (MaxX < MinX)
			return false;
		CropSide = FMath::Max(MaxX - MinX + 1, MaxY - MinY + 1) / FMath::Clamp(double(FillRatio), 0.05, 1.0);
		CropX = (MinX + MaxX + 1) * 0.5 - CropSide * 0.5;
		CropY = (MinY + MaxY + 1) * 0.5 - CropSide * 0.5;
	}

	// 縮小は不透明度で重み付けした平均（背景の黒を縁へ混ぜない）。範囲外は透明として数える。
	const int32 Sub = FMath::Max(1, FMath::CeilToInt(CropSide / OutputSize));
	TArray<FColor> Out;
	Out.SetNumZeroed(OutputSize * OutputSize);
	for (int32 Y = 0; Y < OutputSize; ++Y)
	{
		for (int32 X = 0; X < OutputSize; ++X)
		{
			double R = 0.0, G = 0.0, B = 0.0, A = 0.0;
			for (int32 SY = 0; SY < Sub; ++SY)
			{
				for (int32 SX = 0; SX < Sub; ++SX)
				{
					const int32 PX = FMath::FloorToInt(CropX + (X + (SX + 0.5) / Sub) * CropSide / OutputSize);
					const int32 PY = FMath::FloorToInt(CropY + (Y + (SY + 0.5) / Sub) * CropSide / OutputSize);
					if (PX < 0 || PY < 0 || PX >= CaptureSize || PY >= CaptureSize)
						continue;
					const int32 Index = PY * CaptureSize + PX;
					// 黒背景の上に重なった色なので、そのまま足すと「不透明度を掛けた色」の合計になる。
					R += Color[Index].R;
					G += Color[Index].G;
					B += Color[Index].B;
					A += FMath::Clamp(1.0 - Coverage[Index].A, 0.0, 1.0);
				}
			}
			FColor& Pixel = Out[Y * OutputSize + X];
			if (A > 1e-4)
			{
				Pixel.R = uint8(FMath::Clamp(R / A, 0.0, 255.0));
				Pixel.G = uint8(FMath::Clamp(G / A, 0.0, 255.0));
				Pixel.B = uint8(FMath::Clamp(B / A, 0.0, 255.0));
			}
			Pixel.A = uint8(FMath::Clamp(A / double(Sub * Sub) * 255.0 + 0.5, 0.0, 255.0));
		}
	}

	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(OutputSize, OutputSize, TArrayView64<const FColor>(Out.GetData(), Out.Num()), Png);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(AbsolutePngPath), true);
	return Png.Num() > 0 && FFileHelper::SaveArrayToFile(Png, *AbsolutePngPath);
}

UUserWidget* UBoarUIAuthoringLibrary::CreateVerificationUnlockReveal(UUserWidget* Loadout, TSubclassOf<UUserWidget> RevealClass)
{
	if (!Loadout || !RevealClass || !RevealClass->IsChildOf(UBoarGadgetUnlockRevealWidget::StaticClass()) || !Loadout->GetOwningPlayer())
		return nullptr;
	return CreateWidget<UUserWidget>(Loadout->GetOwningPlayer(), RevealClass);
}

bool UBoarUIAuthoringLibrary::SeekVerificationUnlockReveal(UUserWidget* RevealWidget, UUserWidget* LoadoutWidget, FName GadgetId,
	float Elapsed, bool bGamepad)
{
	auto* Reveal = Cast<UBoarGadgetUnlockRevealWidget>(RevealWidget);
	auto* Loadout = Cast<UBoarLoadoutWidget>(LoadoutWidget);
	if (!Reveal)
		return false;

	// 表示データは装備画面のPresenter（表示した後に作られる）から取る。装備画面が既に閉じていれば、前回の開始で受け取った内容を使う。
	FBoarGadgetUnlockRevealData Data;
	if (Loadout && Loadout->Presenter)
	{
		const int32 Index = Loadout->Presenter->FindCandidate(GadgetId);
		if (Index == INDEX_NONE)
		{
			UE_LOG(LogTemp, Warning, TEXT("[UnlockRevealVerify] %s is not a candidate (%d)"), *GadgetId.ToString(), Loadout->Presenter->GetCandidateCount());
			return false;
		}
		const FBoarLoadoutEntryViewData View = Loadout->Presenter->GetCandidate(Index);
		Data.GadgetId = GadgetId;
		Data.Name = View.Name;
		Data.Role = View.Role;
		Data.Description = View.Description;
		Data.Portrait = View.Portrait;
	}
	else if (Reveal->GadgetId == GadgetId && !GadgetId.IsNone())
	{
		Data.GadgetId = Reveal->GadgetId;
		Data.Name = Reveal->GadgetName;
		Data.Role = Reveal->GadgetRole;
		Data.Description = Reveal->GadgetDescription;
		Data.Portrait = Reveal->PortraitTexture;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[UnlockRevealVerify] no loadout data for %s (render the loadout first)"), *GadgetId.ToString());
		return false;
	}

	// 毎回最初から始め直し、指定の時刻まで進める（形成のSEは鳴らさない）。
	Reveal->Phase = EBoarUnlockRevealPhase::Idle;
	Reveal->bFinished = false;
	Reveal->bGamepadLabels = bGamepad;
	if (!Reveal->StartReveal(Data))
	{
		UE_LOG(LogTemp, Warning, TEXT("[UnlockRevealVerify] StartReveal refused (phase %d)"), static_cast<int32>(Reveal->Phase));
		return false;
	}
	TGuardValue<bool> Skipping(Reveal->bSkipping, true);
	Reveal->Advance(Elapsed);
	Reveal->ApplyVisuals();
	return true;
}

void UBoarUIAuthoringLibrary::EndVerificationLoadout()
{
	if (UBoarGameInstance* Instance = LoadoutVerificationInstance.Get())
	{
		UWorld* World = Instance->GetWorld();
		if (APlayerController* PC = LoadoutVerificationPlayer.Get())
			PC->Player = nullptr;
		if (LoadoutVerificationLocalPlayer.IsValid())
			LoadoutVerificationLocalPlayer->PlayerController = nullptr;
		Instance->Shutdown();
		if (World)
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
	}
	LoadoutVerificationPlayer.Reset();
	LoadoutVerificationLocalPlayer.Reset();
	LoadoutVerificationInstance.Reset();
}

bool UBoarUIAuthoringLibrary::OpenVerificationTitleOptions(UUserWidget* Widget)
{
	auto* Options = Cast<UBoarTitleOptionsWidget>(Widget);
	if (!Options)
		return false;

	Options->OpenPanel();
	return true;
}

bool UBoarUIAuthoringLibrary::HideVerificationTutorial(UUserWidget* Widget, uint8 Style)
{
	auto* Tutorial = Cast<UBoarTutorialWidget>(Widget);
	if (!Tutorial || Style > static_cast<uint8>(EBoarTutorialHideStyle::Abort))
		return false;

	Tutorial->HidePresentation(static_cast<EBoarTutorialHideStyle>(Style));
	return true;
}

bool UBoarUIAuthoringLibrary::ShowVerificationCommunication(UUserWidget* Widget, const FBoarTutorialDefinition& Definition)
{
	auto* Tutorial = Cast<UBoarTutorialWidget>(Widget);
	if (!Tutorial || Definition.Presentation != EBoarTutorialPresentation::Communication)
		return false;

	FBoarTutorialWidgetContent Content;
	Content.Definition = Definition;
	Content.HeaderOverride = Definition.Header;
	Content.bSuccessAccent = Definition.bAccentHeader;
	Content.HeaderIcon = Definition.HeaderIcon.LoadSynchronous();
	Content.bDimBackground = Definition.bPausesGameplay;
	Tutorial->ShowPresentation(Content);
	return true;
}

bool UBoarUIAuthoringLibrary::ShowVerificationTutorial(UUserWidget* Widget, uint8 Presentation, const FText& Message, const FText& InputLabel,
	const FText& ConfirmLabel, bool bConfirmWithMouse, bool bConfirmable, bool bDimBackground, UUserWidget* FocusOwner, FName FocusWidgetName)
{
	auto* Tutorial = Cast<UBoarTutorialWidget>(Widget);
	if (!Tutorial || Presentation > static_cast<uint8>(EBoarTutorialPresentation::MenuFocus))
		return false;

	FBoarTutorialWidgetContent Content;
	Content.Definition.Presentation = static_cast<EBoarTutorialPresentation>(Presentation);
	Content.Definition.Message = Message;
	Content.InputLabel = InputLabel;
	Content.ConfirmLabel = ConfirmLabel;
	Content.bConfirmWithMouse = bConfirmWithMouse;
	Content.bConfirmable = bConfirmable;
	Content.bDimBackground = bDimBackground;

	if (FocusOwner)
	{
		// Root（SafeZoneなど）の下の最初のCanvasへ重ねる。
		UCanvasPanel* Canvas = nullptr;
		if (FocusOwner->WidgetTree)
			FocusOwner->WidgetTree->ForEachWidget([&Canvas](UWidget* Candidate)
			{
				if (!Canvas)
					Canvas = Cast<UCanvasPanel>(Candidate);
			});
		// 「一覧の名前#番号」は一覧（AddVerificationEntriesで足した行など）の子を番号で指す。実行時に作る行は名前が決まらないため。
		UWidget* Target = nullptr;
		FString PanelName, IndexText;
		if (FocusWidgetName.ToString().Split(TEXT("#"), &PanelName, &IndexText) && FocusOwner->WidgetTree)
		{
			const auto* Panel = Cast<UPanelWidget>(FocusOwner->WidgetTree->FindWidget(FName(*PanelName)));
			Target = Panel ? Panel->GetChildAt(FCString::Atoi(*IndexText)) : nullptr;
		}
		else if (FocusOwner->WidgetTree)
			Target = FocusOwner->WidgetTree->FindWidget(FocusWidgetName);
		if (!Canvas || !Target)
			return false;

		if (Tutorial->GetParent() != Canvas)
		{
			UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Tutorial);
			Slot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
			Slot->SetOffsets(FMargin(0.f));
			Slot->SetZOrder(1000);
		}
		Content.FocusTarget = Target;
		// 撮影ではViewportへ追加しないため、強調の対象の表示判定からViewportの条件を外す。
		Tutorial->SetFocusRequiresViewport(false);
	}

	Tutorial->ShowPresentation(Content);
	return true;
}

bool UBoarUIAuthoringLibrary::CallVerificationFunction(UObject* Target, FName FunctionName)
{
	UFunction* Function = Target ? Target->FindFunction(FunctionName) : nullptr;
	if (!Function || Function->NumParms > 0)
		return false;

	Target->ProcessEvent(Function, nullptr);
	return true;
}

UWidget* UBoarUIAuthoringLibrary::FindBlueprintWidget(UObject* Object, FName WidgetName)
{
	const UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	return WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
}

namespace
{
	/** 子のUser WidgetのNamed Slotへ直接置かれたWidget（親Panelが無い）をWrapperで包みます。 */
	bool WrapNamedSlotContent(UWidgetBlueprint* WBP, UWidget* Target, TSubclassOf<UPanelWidget> WrapperClass, FName WrapperName, bool bIsVariable)
	{
		INamedSlotInterface* Owner = nullptr;
		FName SlotName;
		WBP->WidgetTree->ForEachWidget([&](UWidget* Candidate)
		{
			INamedSlotInterface* Slots = Cast<INamedSlotInterface>(Candidate);
			if (Owner || !Slots || Candidate == Target)
				return;

			TArray<FName> Names;
			Slots->GetSlotNames(Names);
			for (const FName Name : Names)
			{
				if (Slots->GetContentForSlot(Name) == Target)
				{
					Owner = Slots;
					SlotName = Name;
					break;
				}
			}
		});

		if (!Owner || WBP->WidgetTree->FindWidget(WrapperName))
			return false;

		WBP->Modify();
		Target->Modify();
		UPanelWidget* Wrapper = WBP->WidgetTree->ConstructWidget<UPanelWidget>(WrapperClass, WrapperName);
		// 先にSlotから外してから包む（AddChildがNamed Slotの持ち主を探して外す処理と食い違わないように）。
		Owner->SetContentForSlot(SlotName, nullptr);
		Wrapper->AddChild(Target);
		Owner->SetContentForSlot(SlotName, Wrapper);
		Wrapper->bIsVariable = bIsVariable;
		WBP->OnVariableAdded(WrapperName);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
		return true;
	}
}

bool UBoarUIAuthoringLibrary::WrapWidget(UObject* Object, FName WidgetName, TSubclassOf<UPanelWidget> WrapperClass, FName WrapperName, bool bIsVariable)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || !WrapperClass || WidgetName.IsNone() || WrapperName.IsNone())
		return false;

	UWidget* Target = WBP->WidgetTree->FindWidget(WidgetName);
	UPanelWidget* Parent = Target ? Target->GetParent() : nullptr;
	// 子のUser WidgetのNamed Slotの中身は、親が無いか、子のUser Widget自身の木にあるNamedSlotが親になっている（保存されるのは子のSlotの割り当て）。
	if (Target && (!Parent || Parent->GetTypedOuter<UWidgetTree>() != WBP->WidgetTree))
		return WrapNamedSlotContent(WBP, Target, WrapperClass, WrapperName, bIsVariable);

	if (!Parent)
		return false;

	if (Parent->GetFName() == WrapperName && Parent->IsA(WrapperClass))
		return true;

	if (WBP->WidgetTree->FindWidget(WrapperName))
		return false;

	WBP->Modify();
	Parent->Modify();
	Target->Modify();
	UPanelWidget* Wrapper = WBP->WidgetTree->ConstructWidget<UPanelWidget>(WrapperClass, WrapperName);
	const int32 Index = Parent->GetChildIndex(Target);

	// 元のSlotをWrapperへ付け替えてから、Targetの古いSlot参照を外す。外さないとAddChildのRemoveFromParentがWrapperのSlotを消す。
	if (!Parent->ReplaceChildAt(Index, Wrapper))
		return false;

	Target->Slot = nullptr;
	Wrapper->AddChild(Target);
	Wrapper->bIsVariable = bIsVariable;
	WBP->OnVariableAdded(WrapperName);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

int32 UBoarUIAuthoringLibrary::PlayCRTSignalOnWidget(UUserWidget* Widget, EBoarCRTSignal Signal)
{
	int32 Count = 0;
	if (Widget && Widget->WidgetTree)
	{
		Widget->WidgetTree->ForEachWidget([&Count, Signal](UWidget* Child)
		{
			if (UBoarCRTScreen* Screen = Cast<UBoarCRTScreen>(Child))
			{
				Screen->PlaySignal(Signal);
				++Count;
			}
		});
	}

	return Count;
}

bool UBoarUIAuthoringLibrary::InitializeVerificationResult(UUserWidget* ResultWidget, FName StageId, const TArray<FName>& NewBoarUniqueIds,
	int32 SpecialCoinCount, int32 HousedCount, int32 TargetCount, float ClearTimeSeconds)
{
	UBoarResultWidget* Result = Cast<UBoarResultWidget>(ResultWidget);
	if (!Result)
		return false;

	FStageRunData Run;
	Run.StageId = StageId;
	Run.NewBoarUniqueIds = NewBoarUniqueIds;
	Run.HousedBoarUniqueIds = NewBoarUniqueIds;
	Run.CurrentHousedCount = HousedCount;
	Run.ClearTimeSeconds = ClearTimeSeconds;
	for (int32 Index = 0; Index < SpecialCoinCount; ++Index)
		Run.SpecialCoinIds.Add(*FString::Printf(TEXT("VerificationCoin%d"), Index));
	Run.bResultFrozen = true;
	Result->InitializeResult(Run, TargetCount);
	Result->SetSaveFailed(false);
	return true;
}

bool UBoarUIAuthoringLibrary::ShowVerificationDestinationMarker(UUserWidget* Widget, const FText& Label, FVector Target, FVector ViewLocation,
	FRotator ViewRotation, float HorizontalFOV, FVector2D ViewSize)
{
	auto* Marker = Cast<UBoarDestinationMarkerWidget>(Widget);
	if (!Marker)
	{
		// HUDを渡された場合は、その中のマーカーを使う（左上の目的との重なりも一緒に確かめるため）。
		if (Widget && Widget->WidgetTree)
			Widget->WidgetTree->ForEachWidget([&Marker](UWidget* Child)
			{
				if (!Marker)
					Marker = Cast<UBoarDestinationMarkerWidget>(Child);
			});
	}
	if (!Marker || HorizontalFOV <= 0.f || HorizontalFOV >= 180.f)
		return false;

	bool bInFront = false;
	const FVector2D Direction = UBoarDestinationMarkerWidget::GetScreenDirection(ViewLocation, ViewRotation, Target, bInFront);
	const double Depth = FVector::DotProduct(Target - ViewLocation, ViewRotation.Vector());
	const double Focal = ViewSize.X * 0.5 / FMath::Tan(FMath::DegreesToRadians(HorizontalFOV * 0.5));
	const FVector2D Projected = bInFront ? ViewSize * 0.5 + Direction * (Focal / Depth) : FVector2D::ZeroVector;
	// 撮影用のWorldには操作するPlayerがいないため、文と位置だけを直接反映する。
	Marker->SetVisibility(ESlateVisibility::HitTestInvisible);
	SetVerificationText(Marker, TEXT("MarkerLabel"), Label);
	Marker->ApplyPlacement(UBoarDestinationMarkerWidget::ComputePlacement(bInFront, Projected, Direction, ViewSize, Marker->GetMarkerLayout()));
	return true;
}

UUserWidget* UBoarUIAuthoringLibrary::CreateVerificationWidget(TSubclassOf<UUserWidget> WidgetClass)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	return World && WidgetClass ? CreateWidget<UUserWidget>(World, WidgetClass) : nullptr;
}

namespace
{
	/** 検証中の仮GameInstance。撮影中のGCを防ぎ、EndVerificationProgressで解放する。 */
	TStrongObjectPtr<UBoarGameInstance> VerificationGameInstance;
	/** 仮GameInstanceを設定したEditor World。Worldの寿命は延長しない。 */
	TWeakObjectPtr<UWorld> VerificationWorld;
	/** 検証Widgetの所有者。Worldに生成し、検証終了時に破棄する。 */
	TWeakObjectPtr<APlayerController> VerificationPlayer;
	/** Viewportへ登録しない検証用LocalPlayer。Controllerから切り離してから解放する。 */
	TStrongObjectPtr<ULocalPlayer> VerificationLocalPlayer;
}

bool UBoarUIAuthoringLibrary::BeginVerificationProgress(TSubclassOf<UGameInstance> GameInstanceClass, const TArray<FName>& CapturedBoarUniqueIds,
	const TArray<UStageConfig*>& StageCatalog)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || !GameInstanceClass || !GameInstanceClass->IsChildOf<UBoarGameInstance>() || World->GetGameInstance())
		return false;

	// Initを呼ばないため、ディスクのセーブは読み込まれない。進行データはここで作ったものだけになる。
	UBoarGameInstance* Instance = NewObject<UBoarGameInstance>(GetTransientPackage(), GameInstanceClass);
	UBoarSaveGame* Progress = NewObject<UBoarSaveGame>(Instance);
	for (const FName Id : CapturedBoarUniqueIds)
	{
		Progress->CapturedBoarUniqueIds.Add(Id);
		Progress->CapturedBoarHistory.Add(Id);
	}

	Instance->Progress = Progress;
	if (!StageCatalog.IsEmpty())
		Instance->StageCatalog = TArray<TObjectPtr<UStageConfig>>(StageCatalog);

	// WidgetのOuterがこのGameInstanceになってもGetWorld()がEditor Worldを返すよう、Editorの世界の文脈を持たせる。
	Instance->WorldContext = &GEditor->GetEditorWorldContext();
	VerificationGameInstance.Reset(Instance);
	VerificationWorld = World;
	World->SetGameInstance(Instance);
	return true;
}

bool UBoarUIAuthoringLibrary::AttachVerificationPlayer(UUserWidget* Widget)
{
	UWorld* World = VerificationWorld.Get();
	if (!Widget || !World)
		return false;

	if (!VerificationPlayer.IsValid())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		VerificationPlayer = World->SpawnActor<APlayerController>(Params);
		// WidgetのOwning PlayerはLocalPlayer経由で引かれるため、Viewportへ登録しないLocalPlayerを1つ結び付ける。
		if (APlayerController* Player = VerificationPlayer.Get())
		{
			VerificationLocalPlayer.Reset(NewObject<ULocalPlayer>(GetTransientPackage()));
			VerificationLocalPlayer->PlayerController = Player;
			Player->Player = VerificationLocalPlayer.Get();
			// Editor WorldはBeginPlay前なので、LocalPlayerからPlayerControllerを引けるよう一覧へ明示的に加える。
			World->AddController(Player);
		}
	}

	if (!VerificationPlayer.IsValid())
		return false;

	Widget->SetOwningPlayer(VerificationPlayer.Get());
	return Widget->GetOwningPlayer() == VerificationPlayer.Get();
}

void UBoarUIAuthoringLibrary::EndVerificationProgress()
{
	if (APlayerController* Player = VerificationPlayer.Get())
	{
		Player->Player = nullptr;
		if (UWorld* World = Player->GetWorld())
			World->RemoveController(Player);
		Player->Destroy();
	}

	VerificationLocalPlayer.Reset();

	if (UWorld* World = VerificationWorld.Get(); World && World->GetGameInstance() == VerificationGameInstance.Get())
		World->SetGameInstance(nullptr);

	if (VerificationGameInstance.IsValid())
		VerificationGameInstance->WorldContext = nullptr;

	VerificationPlayer.Reset();
	VerificationWorld.Reset();
	VerificationGameInstance.Reset();
}

bool UBoarUIAuthoringLibrary::CallVerificationFunctionWithInt(UObject* Target, FName FunctionName, int32 Value)
{
	UFunction* Function = Target ? Target->FindFunction(FunctionName) : nullptr;
	const FIntProperty* Param = Function && Function->NumParms == 1 ? CastField<FIntProperty>(Function->PropertyLink) : nullptr;
	if (!Param || !Param->HasAnyPropertyFlags(CPF_Parm) || Param->HasAnyPropertyFlags(CPF_OutParm | CPF_ReturnParm))
		return false;

	TArray<uint8> Params;
	Params.SetNumZeroed(Function->ParmsSize);
	Param->SetPropertyValue_InContainer(Params.GetData(), Value);
	Target->ProcessEvent(Function, Params.GetData());
	return true;
}

bool UBoarUIAuthoringLibrary::RenderWidgetToPng(UUserWidget* Widget, FVector2D Size, const FString& AbsolutePngPath, float DeltaTime, int32 Frames,
	const FString& BackgroundPng, float Scale)
{
	if (!Widget || Size.X < 1.0 || Size.Y < 1.0 || AbsolutePngPath.IsEmpty())
		return false;

	UTextureRenderTarget2D* Target = FWidgetRenderer::CreateTargetFor(Size, TF_Bilinear, true);
	if (!Target)
		return false;

	Target->ClearColor = FLinearColor::Transparent;
	FWidgetRenderer Renderer(true, true);
	// UUserWidgetはSlate Widgetを弱参照でしか持たないため、呼び出しをまたいで描画用の木を保持する。
	// 毎回作り直すとNativeConstructが繰り返され、表示開始の演出が撮影のたびに再生されてしまう。
	struct FVerificationRenderCache
	{
		TWeakObjectPtr<UUserWidget> Widget;
		FString BackgroundPng;
		TSharedPtr<SWidget> Root;
		TSharedPtr<FSlateBrush> BackgroundBrush;
		TStrongObjectPtr<UTexture2D> Background;
	};
	static FVerificationRenderCache Cache;

	const float DrawScale = FMath::Max(Scale, 0.1f);
	if (Cache.Widget.Get() != Widget || Cache.BackgroundPng != BackgroundPng || !Cache.Root.IsValid())
	{
		Cache = FVerificationRenderCache();
		Cache.Widget = Widget;
		Cache.BackgroundPng = BackgroundPng;
		Cache.Root = Widget->TakeWidget();

		// 半透明Panelの見え方をゲームと同じBlendで確かめるため、背景もSlateで描いてから重ねる。
		if (UTexture2D* Background = BackgroundPng.IsEmpty() ? nullptr : FImageUtils::ImportFileAsTexture2D(BackgroundPng))
		{
			Cache.Background.Reset(Background);
			Cache.BackgroundBrush = MakeShared<FSlateBrush>();
			Cache.BackgroundBrush->SetResourceObject(Background);
			Cache.BackgroundBrush->ImageSize = Size / DrawScale;
			Cache.Root = SNew(SOverlay)
				+ SOverlay::Slot()[SNew(SImage).Image(Cache.BackgroundBrush.Get())]
				+ SOverlay::Slot()[Cache.Root.ToSharedRef()];
		}
	}

	const TSharedRef<SWidget> SlateWidget = Cache.Root.ToSharedRef();

	// 最初の描画でNativeConstructと子のSlate Widgetが揃う。演出用のCore Tickerも同じ刻みで進める。
	Renderer.DrawWidget(Target, SlateWidget, DrawScale, Size, 0.f);

	// 起動直後はTextureとUI Materialのシェーダーが非同期でコンパイル・ストリーミング中で、描くとPanelが抜けるため待つ。
	FAssetCompilingManager::Get().FinishAllCompilation();
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	IStreamingManager::Get().StreamAllResources(5.f);

	for (int32 Frame = 0; Frame < FMath::Max(Frames, 1); ++Frame)
	{
		// Retainer Boxなどは「新しいフレームか」をGFrameCounterで判断するため、ゲームのフレームと同じく1枚ごとに進める。
		++GFrameCounter;
		// UI MaterialのTimeはアプリ時間で進む。撮影中はEngineのループが回らず止まるため、走査線・ノイズも同じ刻みで進める。
		FApp::SetCurrentTime(FApp::GetCurrentTime() + DeltaTime);
		FTSTicker::GetCoreTicker().Tick(DeltaTime);
		// Stage Selectのジオラマは撮り直しと自動回転をActor Tickで行う。ここではWorldをTickしないので、ゲームと同じ刻みでここから進める。
		if (UWorld* World = Widget->GetWorld())
			for (TActorIterator<ABoarStagePreviewActor> It(World); It; ++It)
				if (It->IsActorTickEnabled())
					It->Tick(DeltaTime);
		Renderer.DrawWidget(Target, SlateWidget, DrawScale, Size, DeltaTime);
		// Viewportに無いWidgetのWidget Animationは誰も進めないため、ゲームのフレームと同じ刻みでここから進める。
		VerificationAnimationAccess::Tick(Widget, DeltaTime);
	}

	// Slateはゲーム画面と同じくガンマ空間の値を書く。Render Targetが浮動小数形式でも、その値をそのまま8bitへ量子化して保存する
	// （ExportRenderTarget2DAsPNGは浮動小数形式をLinearとみなして再度sRGB変換するため、明るくなりすぎる）。
	TArray<FLinearColor> Pixels;
	bool bExported = false;
	TArray64<uint8> Png;
	if (FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		Resource && Resource->ReadLinearColorPixels(Pixels))
	{
		TArray<FColor> Colors;
		Colors.SetNumUninitialized(Pixels.Num());
		for (int32 Index = 0; Index < Pixels.Num(); ++Index)
		{
			Colors[Index] = Pixels[Index].QuantizeRound();
		}

		const FImageView Image(Colors.GetData(), Target->SizeX, Target->SizeY, EGammaSpace::sRGB);
		bExported = FImageUtils::CompressImage(Png, TEXT("PNG"), Image);
	}
	Target->ReleaseResource();

	return bExported && FFileHelper::SaveArrayToFile(TArrayView<const uint8>(Png.GetData(), static_cast<int32>(Png.Num())), *AbsolutePngPath);
}

bool UBoarUIAuthoringLibrary::SimulateLeftClickOnWidget(UWidget* Widget)
{
	if (!Widget || !FSlateApplication::IsInitialized())
		return false;

	const FGeometry& G = Widget->GetCachedGeometry();
	const FVector2D Pos = G.LocalToAbsolute(G.GetLocalSize() * .5f);
	FSlateApplication& App = FSlateApplication::Get();
	const TSet<FKey> Pressed{EKeys::LeftMouseButton};
	const FPointerEvent Down(App.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, Pos, Pos, Pressed,
		EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	const bool bHandled = App.ProcessMouseButtonDownEvent(nullptr, Down);
	const FPointerEvent Up(App.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, Pos, Pos, TSet<FKey>(),
		EKeys::LeftMouseButton, 0.f, FModifierKeysState());
	App.ProcessMouseButtonUpEvent(Up);
	return bHandled;
}

UFontFace* UBoarUIAuthoringLibrary::EnsureFontFaceFromFile(const FString& PackagePath, const FString& FontFilePath)
{
	TArray<uint8> Data;

	if (PackagePath.IsEmpty() || !FFileHelper::LoadFileToArray(Data, *FontFilePath) || Data.IsEmpty())
		return nullptr;

	UPackage* Package = CreatePackage(*PackagePath);
	const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePath);
	UFontFace* Face = FindObject<UFontFace>(Package, *AssetName);
	if (!Face)
		Face = NewObject<UFontFace>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);

	Face->Modify();
	Face->InitializeFromBulkData(FontFilePath, EFontHinting::Default, Data.GetData(), Data.Num());
	Face->MarkPackageDirty();
	return Face;
}

USoundCue* UBoarUIAuthoringLibrary::EnsureSoundCue(const FString& PackagePath, USoundWave* Wave)
{
	if (PackagePath.IsEmpty() || !Wave)
		return nullptr;

	UPackage* Package = CreatePackage(*PackagePath);
	const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePath);
	USoundCue* Cue = LoadObject<USoundCue>(Package, *AssetName, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Cue)
	{
		Cue = NewObject<USoundCue>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		Cue->CreateGraph();
	}

	USoundNodeWavePlayer* Player = Cast<USoundNodeWavePlayer>(Cue->FirstNode);
	if (!Player)
	{
		Player = Cue->ConstructSoundNode<USoundNodeWavePlayer>();
		Cue->FirstNode = Player;
		Cue->LinkGraphNodesFromSoundNodes();
	}

	Player->SetSoundWave(Wave);
	// 既定の0.75倍のままだと、元の音源を直接鳴らしたときより小さくなる。
	Cue->VolumeMultiplier = 1.0f;
	Cue->PitchMultiplier = 1.0f;
	Cue->PostEditChange();
	Cue->MarkPackageDirty();
	return Cue;
}

UFont* UBoarUIAuthoringLibrary::EnsureCompositeFont(const FString& PackagePath, const TArray<FName>& TypefaceNames,
                                                   const TArray<UFontFace*>& Faces)
{
	if (PackagePath.IsEmpty() || TypefaceNames.Num() != Faces.Num() || Faces.IsEmpty())
		return nullptr;

	UPackage* Package = CreatePackage(*PackagePath);
	const FName AssetName(*FPackageName::GetLongPackageAssetName(PackagePath));
	UFont* Font = FindObject<UFont>(Package, *AssetName.ToString());
	if (!Font)
		Font = NewObject<UFont>(Package, AssetName, RF_Public | RF_Standalone | RF_Transactional);

	Font->Modify();
	Font->FontCacheType = EFontCacheType::Runtime;
	FCompositeFont& Composite = Font->GetMutableInternalCompositeFont();
	Composite.DefaultTypeface.Fonts.Reset();

	for (int32 I = 0; I < Faces.Num(); ++I)
	{
		if (!Faces[I])
			continue;

		FTypefaceEntry& Entry = Composite.DefaultTypeface.Fonts.AddDefaulted_GetRef();
		Entry.Name = TypefaceNames[I];
		Entry.Font = FFontData(Faces[I]);
	}

	Font->PostEditChange();
	Font->MarkPackageDirty();
	return Font;
}

bool UBoarUIAuthoringLibrary::SimulateMouseMoveOverWidget(UWidget* Widget)
{
	if (!Widget || !FSlateApplication::IsInitialized())
		return false;

	const FGeometry& G = Widget->GetCachedGeometry();
	const FVector2D From = G.LocalToAbsolute(G.GetLocalSize() * .5f);
	const FVector2D To = From + FVector2D(24.f, 12.f);
	FSlateApplication& App = FSlateApplication::Get();
	const FPointerEvent Move(App.GetUserIndexForMouse(), FSlateApplication::CursorPointerIndex, To, From, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState());
	return App.ProcessMouseMoveEvent(Move);
}

bool UBoarUIAuthoringLibrary::SimulateKeyPress(FKey Key)
{
	if (!Key.IsValid() || !FSlateApplication::IsInitialized())
		return false;

	FSlateApplication& App = FSlateApplication::Get();
	const FKeyEvent Event(Key, FModifierKeysState(), App.GetUserIndexForKeyboard(), false, 0, 0);
	const bool bHandled = App.ProcessKeyDownEvent(Event);
	App.ProcessKeyUpEvent(Event);
	return bHandled;
}

bool UBoarUIAuthoringLibrary::SimulateKeyHold(FName KeyName, int32 RepeatCount)
{
	const FKey Key(KeyName);
	if (!Key.IsValid() || !FSlateApplication::IsInitialized())
		return false;

	FSlateApplication& App = FSlateApplication::Get();
	const uint32 UserIndex = App.GetUserIndexForKeyboard();
	const FKeyEvent Press(Key, FModifierKeysState(), UserIndex, false, 0, 0);
	const FKeyEvent Repeat(Key, FModifierKeysState(), UserIndex, true, 0, 0);
	const bool bHandled = App.ProcessKeyDownEvent(Press);
	for (int32 Index = 0; Index < RepeatCount; ++Index)
		App.ProcessKeyDownEvent(Repeat);
	App.ProcessKeyUpEvent(Press);
	return bHandled;
}

bool UBoarUIAuthoringLibrary::RemoveWidget(UObject* Object, FName WidgetName)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Widget = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	if (!Widget || Widget == WBP->WidgetTree->RootWidget)
		return false;

	WBP->Modify();

	// 子孫も変数としてBPに登録されているので、まとめて名前を解放します。
	TArray<UWidget*> Removed{Widget};
	UWidgetTree::GetChildWidgets(Widget, Removed);
	WBP->WidgetTree->RemoveWidget(Widget);

	for (UWidget* Child : Removed)
	{
		WBP->OnVariableRemoved(Child->GetFName());
		Child->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::MoveWidget(UObject* Object, FName WidgetName, FName NewParentPanelName)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Widget = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	UPanelWidget* NewParent = Widget ? Cast<UPanelWidget>(WBP->WidgetTree->FindWidget(NewParentPanelName)) : nullptr;
	if (!Widget || !NewParent || Widget == WBP->WidgetTree->RootWidget)
		return false;

	if (Widget->GetParent() == NewParent)
		return true;

	// 自分の子孫の中へは移せない（木が切れて循環する）。
	for (UWidget* Cursor = NewParent; Cursor; Cursor = Cursor->GetParent())
	{
		if (Cursor == Widget)
			return false;
	}

	WBP->Modify();
	Widget->Modify();
	Widget->RemoveFromParent();
	NewParent->Modify();
	NewParent->AddChild(Widget);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

FString UBoarUIAuthoringLibrary::DescribeBlueprintGraphs(UObject* Object)
{
	UBlueprint* BP = Cast<UBlueprint>(Object);
	if (!BP)
		return TEXT("not a blueprint");

	FString Out;
	TArray<UEdGraph*> Graphs = BP->UbergraphPages;
	Graphs.Append(BP->FunctionGraphs);

	for (UEdGraph* Graph : Graphs)
		if (Graph)
			for (UEdGraphNode* Node : Graph->Nodes)
				if (Node)
				{
					Out += FString::Printf(TEXT("%s: %s"), *Graph->GetName(), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString());

					// 入力ピンの既定値（未接続のときだけ意味がある）を並べ、値を書き写せるようにする。
					for (const UEdGraphPin* Pin : Node->Pins)
					{
						if (!Pin || Pin->Direction != EGPD_Input || Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Exec
							|| Pin->PinName == UEdGraphSchema_K2::PN_Self)
							continue;

						const FString Value = !Pin->LinkedTo.IsEmpty() ? TEXT("<linked>")
							: Pin->DefaultObject ? Pin->DefaultObject->GetName()
							: Pin->DefaultValue;
						if (!Value.IsEmpty())
							Out += FString::Printf(TEXT(" [%s=%s]"), *Pin->PinName.ToString(), *Value);
					}
					Out += TEXT("\n");
				}

	return Out;
}

int32 UBoarUIAuthoringLibrary::RetargetFunctionCalls(UObject* Object, FName OldFunctionName, UClass* NewOwnerClass, FName NewFunctionName)
{
	UBlueprint* BP = Cast<UBlueprint>(Object);
	UFunction* NewFunction = NewOwnerClass ? NewOwnerClass->FindFunctionByName(NewFunctionName) : nullptr;
	if (!BP || !NewFunction)
		return 0;

	TArray<UEdGraph*> Graphs = BP->UbergraphPages;
	Graphs.Append(BP->FunctionGraphs);
	int32 Count = 0;

	for (UEdGraph* Graph : Graphs)
	{
		if (!Graph)
			continue;

		for (UEdGraphNode* Node : Graph->Nodes)
		{
			UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node);
			if (!Call || Call->FunctionReference.GetMemberName() != OldFunctionName)
				continue;

			Call->Modify();
			Call->SetFromFunction(NewFunction);

			// ReconstructNodeは同じ名前のピンの接続と既定値を新しいピンへ移します。
			Call->ReconstructNode();
			++Count;
		}
	}

	if (Count > 0)
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

	return Count;
}

int32 UBoarUIAuthoringLibrary::RemoveFunctionCalls(UObject* Object, FName FunctionName)
{
	UBlueprint* BP = Cast<UBlueprint>(Object);
	if (!BP)
		return 0;

	TArray<UEdGraph*> Graphs = BP->UbergraphPages;
	Graphs.Append(BP->FunctionGraphs);
	int32 Count = 0;

	for (UEdGraph* Graph : Graphs)
	{
		if (!Graph)
			continue;

		// 削除でNodesが変わるため、対象を先に集める。
		TArray<UK2Node_CallFunction*> Targets;
		for (UEdGraphNode* Node : Graph->Nodes)
			if (auto* Call = Cast<UK2Node_CallFunction>(Node); Call && Call->FunctionReference.GetMemberName() == FunctionName)
				Targets.Add(Call);

		for (UK2Node_CallFunction* Call : Targets)
		{
			UEdGraphPin* ExecIn = Call->GetExecPin();
			UEdGraphPin* Then = Call->GetThenPin();

			// 戻り値が他のノードで使われていれば、消すと処理が壊れるので残す。
			bool bOutputUsed = false;
			for (const UEdGraphPin* Pin : Call->Pins)
				if (Pin && Pin->Direction == EGPD_Output && Pin != Then && !Pin->LinkedTo.IsEmpty())
					bOutputUsed = true;
			if (bOutputUsed)
				continue;

			const TArray<UEdGraphPin*> Sources = ExecIn ? ExecIn->LinkedTo : TArray<UEdGraphPin*>();
			const TArray<UEdGraphPin*> Destinations = Then ? Then->LinkedTo : TArray<UEdGraphPin*>();

			Graph->Modify();
			Call->Modify();
			Call->BreakAllNodeLinks();
			for (UEdGraphPin* Source : Sources)
				for (UEdGraphPin* Destination : Destinations)
					Source->MakeLinkTo(Destination);

			Graph->RemoveNode(Call);
			++Count;
		}
	}

	if (Count > 0)
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

	return Count;
}

FString UBoarUIAuthoringLibrary::ReplaceActorsWithSubclass(const TArray<AActor*>& Actors, TSubclassOf<AActor> NewClass)
{
	FString Out;
	TMap<UObject*, UObject*> Replaced;
	TSet<ULevel*> Levels;

	for (AActor* Old : Actors)
	{
		if (!Old || !NewClass || !NewClass->IsChildOf(Old->GetClass()) || NewClass == Old->GetClass())
		{
			Out += FString::Printf(TEXT("skip %s (class %s)\n"), *GetNameSafe(Old), Old ? *Old->GetClass()->GetName() : TEXT("-"));
			continue;
		}

		UWorld* World = Old->GetWorld();
		const FName Name = Old->GetFName();
		const FString Label = Old->GetActorLabel();
		const FName Folder = Old->GetFolderPath();
		const FTransform Transform = Old->GetActorTransform();
		AActor* Parent = Old->GetAttachParentActor();
		const FName ParentSocket = Old->GetAttachParentSocketName();
		TArray<AActor*> Children;
		Old->GetAttachedActors(Children, true, false);

		// 新しいActorに元の名前を使わせるため、古い方を先に改名する。
		Old->Modify();
		Old->Rename(*MakeUniqueObjectName(Old->GetOuter(), Old->GetClass(), *(Name.ToString() + TEXT("_REPLACED"))).ToString(),
			nullptr, REN_DontCreateRedirectors | REN_DoNotDirty | REN_NonTransactional);
		FActorSpawnParameters Params;
		Params.Name = Name;
		Params.OverrideLevel = Old->GetLevel();
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* New = World->SpawnActor(NewClass, &Transform, Params);
		if (!New)
		{
			Old->Rename(*Name.ToString(), nullptr, REN_DontCreateRedirectors | REN_DoNotDirty | REN_NonTransactional);
			Out += FString::Printf(TEXT("spawn failed %s\n"), *Name.ToString());
			continue;
		}

		// エディタの「Replace Selected Actors with」と同じく、関連クラス間でプロパティとコンポーネントを写す。
		New->UnregisterAllComponents();
		UEngine::FCopyPropertiesForUnrelatedObjectsParams CopyParams;
		CopyParams.bNotifyObjectReplacement = true;
		UEngine::CopyPropertiesForUnrelatedObjects(Old, New, CopyParams);
		New->RegisterAllComponents();
		New->SetActorTransform(Transform);
		New->SetActorLabel(Label);
		New->SetFolderPath(Folder);

		if (Parent)
			New->AttachToActor(Parent, FAttachmentTransformRules::KeepWorldTransform, ParentSocket);

		for (AActor* Child : Children)
			if (Child)
				Child->AttachToActor(New, FAttachmentTransformRules::KeepWorldTransform, Child->GetAttachParentSocketName());

		New->PostEditMove(true);
		New->MarkPackageDirty();
		Replaced.Add(Old, New);
		Levels.Add(New->GetLevel());
		Out += FString::Printf(TEXT("replaced %s -> %s\n"), *Name.ToString(), *NewClass->GetName());
	}

	// 同じLevelの他のActor・Level Blueprintからの参照を新しいActorへ付け替える。
	int32 RefCount = 0;

	for (ULevel* Level : Levels)
	{
		TArray<UObject*> Referencers;

		for (AActor* Actor : Level->Actors)
			if (Actor && !Replaced.Contains(Actor))
				Referencers.Add(Actor);

		if (ULevelScriptBlueprint* LSB = Level->GetLevelScriptBlueprint(true))
		{
			for (const TPair<UObject*, UObject*>& Pair : Replaced)
				FBlueprintEditorUtils::ReplaceAllActorRefrences(LSB, Cast<AActor>(Pair.Key), Cast<AActor>(Pair.Value));
		}

		for (UObject* Referencer : Referencers)
		{
			FArchiveReplaceObjectRef<UObject> Ar(Referencer, Replaced, EArchiveReplaceObjectFlags::IgnoreOuterRef | EArchiveReplaceObjectFlags::IgnoreArchetypeRef);

			if (Ar.GetCount() > 0)
			{
				Referencer->MarkPackageDirty();
				RefCount += Ar.GetCount();
				Out += FString::Printf(TEXT("ref %s x%d\n"), *Referencer->GetName(), static_cast<int32>(Ar.GetCount()));
			}
		}
	}

	for (const TPair<UObject*, UObject*>& Pair : Replaced)
	{
		AActor* Old = Cast<AActor>(Pair.Key);
		Old->GetWorld()->EditorDestroyActor(Old, true);
	}

	Out += FString::Printf(TEXT("references updated: %d\n"), RefCount);
	return Out;
}

TArray<FName> UBoarUIAuthoringLibrary::AbsorbActorsIntoBlueprint(UBlueprint* Blueprint, AActor* Pivot, const TArray<AActor*>& Parts, bool bAsChildActors)
{
	TArray<FName> Created;
	USimpleConstructionScript* SCS = Blueprint ? Blueprint->SimpleConstructionScript : nullptr;
	if (!SCS || !Pivot)
		return Created;

	const FTransform PivotTransform = Pivot->GetActorTransform();
	const auto MakeName = [SCS](const FString& Label)
	{
		FString Base = Label;
		for (TCHAR& C : Base)
			if (!FChar::IsAlnum(C) && C != TEXT('_'))
				C = TEXT('_');

		FName Name(*Base);

		for (int32 Suffix = 1; SCS->FindSCSNode(Name); ++Suffix)
			Name = FName(*FString::Printf(TEXT("%s_%d"), *Base, Suffix));

		return Name;
	};

	for (AActor* Part : Parts)
	{
		USceneComponent* PartRoot = Part ? Part->GetRootComponent() : nullptr;
		if (!PartRoot)
			continue;

		const FTransform Relative = PartRoot->GetComponentTransform().GetRelativeTransform(PivotTransform);
		TArray<USCS_Node*> Before = SCS->GetAllNodes();

		if (bAsChildActors)
		{
			FKismetEditorUtilities::FAddActorsToBlueprintParams Params;
			Params.bReplaceActors = false;
			Params.bDeferCompilation = true;
			Params.RelativeToInstance = Pivot;
			FKismetEditorUtilities::AddActorsToBlueprint(Blueprint, {Part}, Params);
		}
		else
		{
			TArray<USCS_Node*> OutNodes;
			FKismetEditorUtilities::FAddComponentsToBlueprintParams Params;
			Params.OutNodes = &OutNodes;

			// BP側のScene Root（SCS）があればその下へ付ける。無ければ親クラスのRootへ付く。
			// 親クラスのComponentへ付いているSCS Node（先に取り込んだ部品など）はScene Rootではないので除外する。
			for (USCS_Node* Root : SCS->GetRootNodes())
				if (Root->ComponentTemplate && Root->ComponentTemplate->IsA<USceneComponent>() &&
					Root->ParentComponentOrVariableName.IsNone())
				{
					Params.OptionalNewRootNode = Root;
					break;
				}
			FKismetEditorUtilities::AddComponentsToBlueprint(Blueprint, {PartRoot}, Params);
		}

		for (USCS_Node* Node : SCS->GetAllNodes())
		{
			if (Before.Contains(Node))
				continue;
			// どちらの経路でも、配置Actorからの相対Transformに揃える（ワールド座標のまま入るのを防ぐ）。
			if (auto* Template = Cast<USceneComponent>(Node->ComponentTemplate))
			{
				Template->SetRelativeLocation_Direct(Relative.GetLocation());
				Template->SetRelativeRotation_Direct(Relative.Rotator());
				Template->SetRelativeScale3D_Direct(Relative.GetScale3D());
			}

			Node->SetVariableName(MakeName(Part->GetActorLabel()));
			Created.Add(Node->GetVariableName());
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Created;
}

bool UBoarUIAuthoringLibrary::RebuildBlueprintSceneRoot(UBlueprint* Blueprint, FName RootName)
{
	USimpleConstructionScript* SCS = Blueprint ? Blueprint->SimpleConstructionScript : nullptr;
	if (!SCS || SCS->FindSCSNode(RootName))
		return false;

	TArray<USCS_Node*> Nodes = SCS->GetAllNodes();
	for (USCS_Node* Node : Nodes)
	{
		// 親子を一旦すべて外す（ネイティブ親名での参照も解除）。
		if (USCS_Node* Parent = SCS->FindParentNode(Node))
			Parent->RemoveChildNode(Node, false);
		else
			SCS->RemoveNode(Node, false);

		Node->bIsParentComponentNative = false;
		Node->ParentComponentOrVariableName = NAME_None;
		Node->ParentComponentOwnerClassName = NAME_None;
	}

	USCS_Node* Root = SCS->CreateNode(USceneComponent::StaticClass(), RootName);
	SCS->AddNode(Root);

	for (USCS_Node* Node : Nodes)
		if (Node != SCS->GetDefaultSceneRootNode())
			Root->AddChildNode(Node, false);

	SCS->ValidateSceneRootNodes();
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return true;
}

bool UBoarUIAuthoringLibrary::RestoreBlueprintComponentFromDescription(UBlueprint* Blueprint, FName ParentName, TSubclassOf<USceneComponent> ComponentClass,
                                                                       FName ComponentName, const FString& Description, const FString& Prefix, FTransform Relative)
{
	USimpleConstructionScript* SCS = Blueprint ? Blueprint->SimpleConstructionScript : nullptr;
	USCS_Node* Parent = SCS ? SCS->FindSCSNode(ParentName) : nullptr;
	if (!Parent || !ComponentClass || SCS->FindSCSNode(ComponentName))
		return false;

	USCS_Node* Node = SCS->CreateNode(ComponentClass, ComponentName);
	USceneComponent* Template = CastChecked<USceneComponent>(Node->ComponentTemplate);
	TArray<FString> Lines;
	Description.ParseIntoArrayLines(Lines);
	const FString Head = Prefix + TEXT(".");
	static const TSet<FName> Skip = {TEXT("AttachParent"), TEXT("RelativeLocation"), TEXT("RelativeRotation"), TEXT("RelativeScale3D")};

	for (const FString& Line : Lines)
	{
		FString Key, Value;

		if (!Line.StartsWith(Head) || !Line.Mid(Head.Len()).Split(TEXT("="), &Key, &Value))
			continue;

		FProperty* Property = ComponentClass->FindPropertyByName(FName(*Key));
		if (!Property || Skip.Contains(Property->GetFName()))
			continue;

		Property->ImportText_InContainer(*Value, Template, Template, PPF_None);
	}

	Template->SetRelativeLocation_Direct(Relative.GetLocation());
	Template->SetRelativeRotation_Direct(Relative.Rotator());
	Template->SetRelativeScale3D_Direct(Relative.GetScale3D());
	Parent->AddChildNode(Node);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return true;
}

bool UBoarUIAuthoringLibrary::AddBlueprintComponentTag(UBlueprint* Blueprint, FName ComponentName, FName Tag)
{
	USCS_Node* Node = Blueprint && Blueprint->SimpleConstructionScript ? Blueprint->SimpleConstructionScript->FindSCSNode(ComponentName) : nullptr;
	if (!Node || !Node->ComponentTemplate)
		return false;

	Node->ComponentTemplate->Modify();
	Node->ComponentTemplate->ComponentTags.AddUnique(Tag);
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	return true;
}

FString UBoarUIAuthoringLibrary::FindActorReferencers(const TArray<AActor*>& Targets)
{
	TArray<UObject*> TargetObjects;

	for (AActor* Actor : Targets)
		if (Actor)
		{
			TargetObjects.Add(Actor);

			for (UActorComponent* Component : Actor->GetComponents())
				TargetObjects.Add(Component);
		}
	if (TargetObjects.IsEmpty())
		return TEXT("");

	FString Out;
	UPackage* Package = Targets[0]->GetPackage();
	ForEachObjectWithPackage(Package, [&](UObject* Object)
	{
		// 対象自身とその内部（Component等）からの参照は数えない。
		for (const UObject* Outer = Object; Outer; Outer = Outer->GetOuter())
			if (TargetObjects.Contains(Outer))
				return true;

		FFindReferencersArchive Finder(Object, TargetObjects);
		TMap<UObject*, int32> Counts;
		Finder.GetReferenceCounts(Counts);

		for (const TPair<UObject*, int32>& Pair : Counts)
			if (Pair.Value > 0)
				Out += FString::Printf(TEXT("%s -> %s x%d\n"), *Object->GetPathName(), *Pair.Key->GetName(), Pair.Value);

		return true;
	});
	return Out;
}

FString UBoarUIAuthoringLibrary::DescribeEditableProperties(AActor* Actor)
{
	if (!Actor)
		return TEXT("null");

	FString Out = FString::Printf(TEXT("label=%s folder=%s transform=%s attach=%s\n"), *Actor->GetActorLabel(), *Actor->GetFolderPath().ToString(),
		*Actor->GetActorTransform().ToString(), *GetNameSafe(Actor->GetAttachParentActor()));
	TArray<UObject*> Objects = {Actor};
	TArray<UActorComponent*> Components;
	Actor->GetComponents(Components);
	Components.Sort([](const UActorComponent& A, const UActorComponent& B) { return A.GetName() < B.GetName(); });

	for (UActorComponent* Component : Components)
		Objects.Add(Component);

	for (UObject* Object : Objects)
	{
		for (TFieldIterator<FProperty> It(Object->GetClass()); It; ++It)
		{
			if (!It->HasAnyPropertyFlags(CPF_Edit) || It->HasAnyPropertyFlags(CPF_Transient))
				continue;

			FString Value;
			It->ExportTextItem_InContainer(Value, Object, nullptr, nullptr, PPF_None);
			Out += FString::Printf(TEXT("%s.%s=%s\n"), Object == Actor ? TEXT("Actor") : *Object->GetName(), *It->GetName(), *Value);
		}
	}

	return Out;
}

FString UBoarUIAuthoringLibrary::ClearBlueprintGraphs(UObject* Object)
{
	UBlueprint* BP = Cast<UBlueprint>(Object);
	if (!BP)
		return TEXT("not a blueprint");

	FString Out;
	BP->Modify();

	for (UEdGraph* Graph : BP->UbergraphPages)
	{
		if (!Graph)
			continue;

		for (UEdGraphNode* Node : TArray<UEdGraphNode*>(Graph->Nodes))
		{
			if (!Node)
				continue;

			Out += FString::Printf(TEXT("%s: %s\n"), *Graph->GetName(),
				*Node->GetNodeTitle(ENodeTitleType::ListView).ToString());
			FBlueprintEditorUtils::RemoveNode(BP, Node, true);
		}
	}

	for (UEdGraph* Graph : TArray<UEdGraph*>(BP->FunctionGraphs))
	{
		// Construction ScriptはActor BPが必ず持つグラフなので残す（ユーザーの処理は置いていない前提）。
		if (!Graph || Graph->GetFName() == UEdGraphSchema_K2::FN_UserConstructionScript)
			continue;

		Out += FString::Printf(TEXT("function %s\n"), *Graph->GetName());
		FBlueprintEditorUtils::RemoveGraph(BP, Graph, EGraphRemoveFlags::Recompile);
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
	return Out;
}

bool UBoarUIAuthoringLibrary::ConfigureTextBlockStyle(UObject* Object, FName WidgetName, const FText& Text,
                                                      int32 FontSize, FName Typeface,
                                                      FLinearColor Color, int32 OutlineSize, FLinearColor OutlineColor,
                                                      FVector2D ShadowOffset, FLinearColor ShadowColor)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UTextBlock* TextBlock = WBP && WBP->WidgetTree
			? Cast<UTextBlock>(WBP->WidgetTree->FindWidget(WidgetName))
			: nullptr;

	if (!TextBlock)
		return false;

	WBP->Modify();
	TextBlock->Modify();
	FSlateFontInfo Font = TextBlock->GetFont();

	if (FontSize > 0)
		Font.Size = FontSize;

	if (!Typeface.IsNone())
		Font.TypefaceFontName = Typeface;

	Font.OutlineSettings.OutlineSize = FMath::Max(0, OutlineSize);
	Font.OutlineSettings.OutlineColor = OutlineColor;
	TextBlock->SetFont(Font);

	if (!Text.IsEmpty())
		TextBlock->SetText(Text);

	TextBlock->SetColorAndOpacity(FSlateColor(Color));
	TextBlock->SetShadowOffset(ShadowOffset);
	TextBlock->SetShadowColorAndOpacity(ShadowColor);
	TextBlock->SetJustification(ETextJustify::Center);
	FBlueprintEditorUtils::MarkBlueprintAsModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::SetCanvasSlotAnchors(UObject* Object, FName WidgetName, FVector2D AnchorMin, FVector2D AnchorMax, FVector2D Alignment)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Widget = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	UCanvasPanelSlot* CanvasSlot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
	if (!CanvasSlot)
		return false;

	WBP->Modify();
	CanvasSlot->Modify();
	CanvasSlot->SetAnchors(FAnchors(AnchorMin.X, AnchorMin.Y, AnchorMax.X, AnchorMax.Y));
	CanvasSlot->SetAlignment(Alignment);
	FBlueprintEditorUtils::MarkBlueprintAsModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::SetChildOrder(UObject* Object, FName WidgetName, int32 NewIndex)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Widget = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	UPanelWidget* Parent = Widget ? Widget->GetParent() : nullptr;
	if (!Parent)
		return false;

	WBP->Modify();
	Parent->Modify();
	Parent->ShiftChild(FMath::Clamp(NewIndex, 0, Parent->GetChildrenCount() - 1), Widget);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::SetCanvasSlotLayout(UObject* Object, FName WidgetName, FVector2D Position, FVector2D Size,
                                                  bool bAutoSize)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Widget = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	UCanvasPanelSlot* Slot = Widget ? Cast<UCanvasPanelSlot>(Widget->Slot) : nullptr;
	if (!Slot)
		return false;

	WBP->Modify();
	Slot->Modify();
	Slot->SetPosition(Position);
	Slot->SetSize(Size);
	Slot->SetAutoSize(bAutoSize);
	FBlueprintEditorUtils::MarkBlueprintAsModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::EnsureBlinkAnimation(UObject* Object, FName AnimationName, FName WidgetName,
                                                   float Period, float OnDuration, float OffOpacity)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Target = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	if (!Target || AnimationName.IsNone() || Period <= 0.f)
		return false;

	WBP->Modify();

	// 作り直しでは変数名が登録済みなので、新規のときだけOnVariableAddedを呼びます（二重登録のensure回避）。
	bool bReplaced = false;

	for (int32 I = WBP->Animations.Num() - 1; I >= 0; --I)
		if (WBP->Animations[I] && WBP->Animations[I]->GetFName() == AnimationName)
		{
			bReplaced = true;
			UWidgetAnimation* Old = WBP->Animations[I];
			WBP->Animations.RemoveAt(I);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
	UWidgetAnimation* Animation = NewObject<UWidgetAnimation>(WBP, AnimationName, RF_Transactional);
	Animation->SetDisplayLabel(AnimationName.ToString());
	UMovieScene* Scene = NewObject<UMovieScene>(Animation, AnimationName, RF_Transactional);
	Animation->MovieScene = Scene;
	Scene->SetDisplayRate(FFrameRate(30, 1));
	const FFrameNumber End = ToFrame(Scene, Period);
	Scene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), End));
	Scene->GetEditorData().WorkStart = 0.0;
	Scene->GetEditorData().WorkEnd = Period;

	const FGuid Guid = Scene->AddPossessable(WidgetName.ToString(), Target->GetClass());
	FWidgetAnimationBinding Binding;
	Binding.WidgetName = WidgetName;
	Binding.AnimationGuid = Guid;
	Binding.bIsRootWidget = false;
	Animation->AnimationBindings.Add(Binding);

	UMovieSceneFloatTrack* Opacity = Scene->AddTrack<UMovieSceneFloatTrack>(Guid);
	Opacity->SetPropertyNameAndPath(TEXT("RenderOpacity"), TEXT("RenderOpacity"));
	auto* Section = CastChecked<UMovieSceneFloatSection>(Opacity->CreateNewSection());
	Section->SetRange(TRange<FFrameNumber>(FFrameNumber(0), End));
	Opacity->AddSection(*Section);
	FMovieSceneFloatChannel& Alpha = Section->GetChannel();
	Alpha.AddConstantKey(FFrameNumber(0), 1.f);
	Alpha.AddConstantKey(ToFrame(Scene, FMath::Clamp(OnDuration, 0.f, Period)), OffOpacity);

	WBP->Animations.Add(Animation);

	if (!bReplaced)
		WBP->OnVariableAdded(AnimationName);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::EnsureRevealAnimation(UObject* Object, FName AnimationName, FName WidgetName,
                                                    float Duration, float StartScale, float StartOffsetY)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	if (!WBP || !WBP->WidgetTree || !WBP->WidgetTree->FindWidget(WidgetName) || AnimationName.IsNone() || Duration <=
		0.f) return false;
	WBP->Modify();

	// 同名アニメは作り直し、再実行しても同じ結果になるようにします。
	// 作り直しでは変数名が登録済みなので、新規のときだけOnVariableAddedを呼びます（二重登録のensure回避）。
	bool bReplaced = false;

	for (int32 I = WBP->Animations.Num() - 1; I >= 0; --I)
		if (WBP->Animations[I] && WBP->Animations[I]->GetFName() == AnimationName)
		{
			bReplaced = true;
			UWidgetAnimation* Old = WBP->Animations[I];
			WBP->Animations.RemoveAt(I);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
	UWidgetAnimation* Animation = NewObject<UWidgetAnimation>(WBP, AnimationName, RF_Transactional);
	Animation->SetDisplayLabel(AnimationName.ToString());
	UMovieScene* Scene = NewObject<UMovieScene>(Animation, AnimationName, RF_Transactional);
	Animation->MovieScene = Scene;
	Scene->SetDisplayRate(FFrameRate(30, 1));
	const FFrameNumber End = ToFrame(Scene, Duration);
	Scene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), End + 1));
	Scene->GetEditorData().WorkStart = 0.0;
	Scene->GetEditorData().WorkEnd = Duration;

	const FGuid Guid = Scene->AddPossessable(WidgetName.ToString(), UTextBlock::StaticClass());
	FWidgetAnimationBinding Binding;
	Binding.WidgetName = WidgetName;
	Binding.AnimationGuid = Guid;
	Binding.bIsRootWidget = false;
	Animation->AnimationBindings.Add(Binding);

	UMovieSceneFloatTrack* Opacity = Scene->AddTrack<UMovieSceneFloatTrack>(Guid);
	Opacity->SetPropertyNameAndPath(TEXT("RenderOpacity"), TEXT("RenderOpacity"));
	auto* OpacitySection = CastChecked<UMovieSceneFloatSection>(Opacity->CreateNewSection());
	OpacitySection->SetRange(TRange<FFrameNumber>(FFrameNumber(0), End + 1));
	Opacity->AddSection(*OpacitySection);
	FMovieSceneFloatChannel& Alpha = OpacitySection->GetChannel();
	Alpha.AddCubicKey(FFrameNumber(0), 0.f);
	Alpha.AddCubicKey(ToFrame(Scene, Duration * .55f), 1.f);
	Alpha.AddCubicKey(End, 1.f);

	UMovieScene2DTransformTrack* Transform = Scene->AddTrack<UMovieScene2DTransformTrack>(Guid);
	Transform->SetPropertyNameAndPath(TEXT("RenderTransform"), TEXT("RenderTransform"));
	auto* TransformSection = CastChecked<UMovieScene2DTransformSection>(Transform->CreateNewSection());
	TransformSection->SetRange(TRange<FFrameNumber>(FFrameNumber(0), End + 1));
	Transform->AddSection(*TransformSection);

	// 少し大きく出てから弾むように等倍へ戻し、下から定位置へ滑り込みます。
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		FMovieSceneFloatChannel& Scale = TransformSection->Scale[Axis];
		Scale.AddCubicKey(FFrameNumber(0), StartScale);
		Scale.AddCubicKey(ToFrame(Scene, Duration * .6f), 1.f + (StartScale - 1.f) * -.12f);
		Scale.AddCubicKey(End, 1.f);
	}

	FMovieSceneFloatChannel& OffsetY = TransformSection->Translation[1];
	OffsetY.AddCubicKey(FFrameNumber(0), StartOffsetY);
	OffsetY.AddCubicKey(ToFrame(Scene, Duration * .6f), 0.f);
	OffsetY.AddCubicKey(End, 0.f);

	WBP->Animations.Add(Animation);

	if (!bReplaced)
		WBP->OnVariableAdded(AnimationName);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::EnsureKeyedAnimation(UObject* Object, FName AnimationName, FName WidgetName,
                                                   const TArray<FVector2D>& OpacityKeys, const TArray<FVector2D>& ScaleKeys)
{
	UWidgetBlueprint* WBP = Cast<UWidgetBlueprint>(Object);
	UWidget* Target = WBP && WBP->WidgetTree ? WBP->WidgetTree->FindWidget(WidgetName) : nullptr;
	if (!Target || AnimationName.IsNone() || (OpacityKeys.IsEmpty() && ScaleKeys.IsEmpty()))
		return false;

	float Duration = 0.f;
	for (const FVector2D& Key : OpacityKeys)
		Duration = FMath::Max(Duration, static_cast<float>(Key.X));
	for (const FVector2D& Key : ScaleKeys)
		Duration = FMath::Max(Duration, static_cast<float>(Key.X));
	if (Duration <= 0.f)
		return false;

	WBP->Modify();

	// 作り直しでは変数名が登録済みなので、新規のときだけOnVariableAddedを呼びます（二重登録のensure回避）。
	bool bReplaced = false;

	for (int32 I = WBP->Animations.Num() - 1; I >= 0; --I)
		if (WBP->Animations[I] && WBP->Animations[I]->GetFName() == AnimationName)
		{
			bReplaced = true;
			UWidgetAnimation* Old = WBP->Animations[I];
			WBP->Animations.RemoveAt(I);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
	UWidgetAnimation* Animation = NewObject<UWidgetAnimation>(WBP, AnimationName, RF_Transactional);
	Animation->SetDisplayLabel(AnimationName.ToString());
	UMovieScene* Scene = NewObject<UMovieScene>(Animation, AnimationName, RF_Transactional);
	Animation->MovieScene = Scene;
	Scene->SetDisplayRate(FFrameRate(30, 1));
	const FFrameNumber End = ToFrame(Scene, Duration);
	Scene->SetPlaybackRange(TRange<FFrameNumber>(FFrameNumber(0), End));
	Scene->GetEditorData().WorkStart = 0.0;
	Scene->GetEditorData().WorkEnd = Duration;

	const FGuid Guid = Scene->AddPossessable(WidgetName.ToString(), Target->GetClass());
	FWidgetAnimationBinding Binding;
	Binding.WidgetName = WidgetName;
	Binding.AnimationGuid = Guid;
	Binding.bIsRootWidget = false;
	Animation->AnimationBindings.Add(Binding);

	// 区間を終端の1フレーム先まで伸ばし、最後のKeyの値で終わらせます（排他的な終端で最後の値が評価されないのを防ぐ）。
	const TRange<FFrameNumber> SectionRange(FFrameNumber(0), End + 1);

	if (!OpacityKeys.IsEmpty())
	{
		UMovieSceneFloatTrack* Opacity = Scene->AddTrack<UMovieSceneFloatTrack>(Guid);
		Opacity->SetPropertyNameAndPath(TEXT("RenderOpacity"), TEXT("RenderOpacity"));
		auto* Section = CastChecked<UMovieSceneFloatSection>(Opacity->CreateNewSection());
		Section->SetRange(SectionRange);
		Opacity->AddSection(*Section);
		for (const FVector2D& Key : OpacityKeys)
			Section->GetChannel().AddCubicKey(ToFrame(Scene, Key.X), Key.Y);
	}

	if (!ScaleKeys.IsEmpty())
	{
		UMovieScene2DTransformTrack* Transform = Scene->AddTrack<UMovieScene2DTransformTrack>(Guid);
		Transform->SetPropertyNameAndPath(TEXT("RenderTransform"), TEXT("RenderTransform"));
		auto* Section = CastChecked<UMovieScene2DTransformSection>(Transform->CreateNewSection());
		Section->SetRange(SectionRange);
		Transform->AddSection(*Section);
		for (int32 Axis = 0; Axis < 2; ++Axis)
			for (const FVector2D& Key : ScaleKeys)
				Section->Scale[Axis].AddCubicKey(ToFrame(Scene, Key.X), Key.Y);
	}

	WBP->Animations.Add(Animation);

	if (!bReplaced)
		WBP->OnVariableAdded(AnimationName);

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(WBP);
	return true;
}

bool UBoarUIAuthoringLibrary::RequestVerificationScreenshot(const FString& AbsolutePngPath, bool bShowUI)
{
	if (FScreenshotRequest::IsScreenshotRequested())
		return false;

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(AbsolutePngPath), true);
	FScreenshotRequest::RequestScreenshot(AbsolutePngPath, bShowUI, false);
	return true;
}

bool UBoarUIAuthoringLibrary::IsVerificationScreenshotPending()
{
	return FScreenshotRequest::IsScreenshotRequested();
}

namespace
{
	bool bPIEWindowSaved = false;
	TEnumAsByte<EPlayModeType> SavedPlayMode;
	int32 SavedWindowWidth = 0, SavedWindowHeight = 0;
}

void UBoarUIAuthoringLibrary::UsePIENewWindow(int32 Width, int32 Height)
{
	ULevelEditorPlaySettings* Settings = GetMutableDefault<ULevelEditorPlaySettings>();

	if (!bPIEWindowSaved)
	{
		SavedPlayMode = Settings->LastExecutedPlayModeType;
		SavedWindowWidth = Settings->NewWindowWidth;
		SavedWindowHeight = Settings->NewWindowHeight;
		bPIEWindowSaved = true;
	}

	Settings->LastExecutedPlayModeType = PlayMode_InEditorFloating;
	Settings->NewWindowWidth = Width;
	Settings->NewWindowHeight = Height;
}

void UBoarUIAuthoringLibrary::RestorePIEWindow()
{
	if (!bPIEWindowSaved)
		return;

	ULevelEditorPlaySettings* Settings = GetMutableDefault<ULevelEditorPlaySettings>();
	Settings->LastExecutedPlayModeType = SavedPlayMode;
	Settings->NewWindowWidth = SavedWindowWidth;
	Settings->NewWindowHeight = SavedWindowHeight;
	bPIEWindowSaved = false;
}

void UBoarUIAuthoringLibrary::RequestPIEInNewWindow(int32 Width, int32 Height)
{
	if (!GEditor)
		return;

	ULevelEditorPlaySettings* Settings = DuplicateObject<ULevelEditorPlaySettings>(
		GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	Settings->LastExecutedPlayModeType = PlayMode_InEditorFloating;
	Settings->NewWindowWidth = Width;
	Settings->NewWindowHeight = Height;
	FRequestPlaySessionParams Params;
	Params.WorldType = EPlaySessionWorldType::PlayInEditor;
	Params.EditorPlaySettings = Settings; // DestinationSlateViewportを指定しない → PIEは専用のウィンドウで開く
	GEditor->RequestPlaySession(Params);
}

ASpecialCoin* UBoarUIAuthoringLibrary::SpawnVerificationCoin(UObject* WorldContextObject, FName CoinId,
                                                             FVector Location)
{
	UWorld* World = GEngine
			? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
			: nullptr;

	if (!World || CoinId.IsNone())
		return nullptr;

	const FTransform Transform(Location);
	ASpecialCoin* Coin = World->SpawnActorDeferred<ASpecialCoin>(ASpecialCoin::StaticClass(), Transform);
	if (!Coin)
		return nullptr;

	Coin->SpecialCoinId = CoinId;
	Coin->FinishSpawning(Transform);
	return Coin;
}
#endif
