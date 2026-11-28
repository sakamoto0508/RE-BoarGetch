#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ACFCameraDirector.h"
#include "ACFCameraPreset.h"
#include "ACFCameraSubsystem.h"
#include "ACFCameraTuningChangeSet.h"
#include "ACFCameraTuningPanelModel.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Editor.h"
#include "Editor/Transactor.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Nodes/ACFCameraNode_Collision.h"
#include "Nodes/ACFCameraNode_FixedPose.h"
#include "Nodes/ACFCameraNode_Follow.h"
#include "Nodes/ACFCameraNode_OrbitalFollow.h"
#include "Algo/Count.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "PackageTools.h"
#include "Framework/Application/SlateApplication.h"
#include "SACFCameraTuningPanel.h"
#include "Serialization/ObjectWriter.h"
#include "Tests/AutomationEditorCommon.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "UObject/Linker.h"
#include "UObject/StrongObjectPtr.h"

/**
 * 調整した値をプリセットの Asset に適用するテスト（変更の記録、競合、検証、1つのトランザクション、Undo / Redo、保存、再読み込み、
 * PIE）。README の調整の章。Asset は Saved/ACFTuningTest にマウントした一時的なコンテンツのルートに作り（管理対象の Asset は
 * 使わない）、実際の Editor のトランザクションのバッファと、実際のパッケージの保存・再読み込みを使う。
 */
namespace ACFTuningApplyTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using EParam = EACFCameraTuningParameter;
	using EResult = EACFCameraTuningResult;
	using EState = FACFCameraTuningChangeSet::EState;

	const TCHAR* const Root = TEXT("/ACFTuningTest/");

	inline FString RootDir()
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ACFTuningTest/"));
	}

	/** テスト1つの間、一時的なコンテンツのルートをマウントし、後でそのファイルを消す（読み取り専用のものも）。 */
	struct FTestRoot
	{
		FTestRoot() { FPackageName::RegisterMountPoint(Root, RootDir()); }
		~FTestRoot()
		{
			// 読み込んだ・再読み込みしたパッケージは Linker を通してファイルを開いたままにするので、先に解放しないと削除に失敗する。
			for (TObjectIterator<UPackage> It; It; ++It)
			{
				if (It->GetName().StartsWith(Root))
				{
					ResetLoaders(*It);
				}
			}
			IPlatformFile& File = FPlatformFileManager::Get().GetPlatformFile();
			File.IterateDirectoryRecursively(*RootDir(), [&File](const TCHAR* Path, bool bDirectory)
			{
				if (!bDirectory)
				{
					File.SetReadOnly(Path, false);
				}
				return true;
			});
			IFileManager::Get().DeleteDirectory(*RootDir(), false, true);
			FPackageName::UnRegisterMountPoint(Root, RootDir());
			if (IFileManager::Get().DirectoryExists(*RootDir()) && Test)
			{
				Test->AddError(FString::Printf(TEXT("Test assets left in %s (could not delete)."), *RootDir()));
			}
		}
		FAutomationTestBase* Test = nullptr;
	};

	enum class EKind { Basic, TwoFollows, InvalidLens, NoCollision };

	/**
	 * 自分のパッケージにあるプリセットの Asset: [0] Follow、[1] FOV だけの Fixed Pose（90）、[2] Collision（半径 20）。TwoFollows は
	 * [1] に2つ目の Follow を足し（2つのノードが位置を書く: 検証の Warning）、InvalidLens は FOV 0 の Fixed Pose を足し（Asset に
	 * 最初からある検証の Error）、NoCollision は Collision を外す（Info）。ノードは RF_Transactional なしの Instanced の
	 * サブオブジェクトのように作る: それでも Apply は記録しなければならない。
	 */
	inline UACFCameraPreset* MakeAsset(const TCHAR* Name, EKind Kind = EKind::Basic)
	{
		const FString Short = FString::Printf(TEXT("%s_%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Short));
		UPackage* Package = CreatePackage(*(FString(Root) + Short));
		UACFCameraPreset* Preset = NewObject<UACFCameraPreset>(Package, *Short, RF_Public | RF_Standalone | RF_Transactional);
		Preset->DefaultBlendIn = FACFCameraBlendSettings::MakeCut();
		Preset->DefaultBlendOut = FACFCameraBlendSettings::MakeCut();
		UACFCameraNode_Follow* Follow = NewObject<UACFCameraNode_Follow>(Preset);
		Follow->Offset = FVector(-300.0, 0.0, 150.0);
		Preset->Nodes.Add(Follow);
		if (Kind == EKind::TwoFollows)
		{
			UACFCameraNode_Follow* Second = NewObject<UACFCameraNode_Follow>(Preset);
			Second->Offset = FVector(-400.0, 50.0, 100.0);
			Preset->Nodes.Add(Second);
		}
		UACFCameraNode_FixedPose* Lens = NewObject<UACFCameraNode_FixedPose>(Preset);
		Lens->bOverrideLocation = false;
		Lens->bOverrideRotation = false;
		Lens->FieldOfView = 90.f;
		Preset->Nodes.Add(Lens);
		if (Kind != EKind::NoCollision)
		{
			UACFCameraNode_Collision* Collision = NewObject<UACFCameraNode_Collision>(Preset);
			Collision->ProbeRadius = 20.f;
			Preset->Nodes.Add(Collision);
		}
		if (Kind == EKind::InvalidLens)
		{
			UACFCameraNode_FixedPose* Broken = NewObject<UACFCameraNode_FixedPose>(Preset);
			Broken->bOverrideLocation = false;
			Broken->bOverrideRotation = false;
			Broken->FieldOfView = 0.f;
			Preset->Nodes.Add(Broken);
		}
		Package->SetDirtyFlag(false);
		return Preset;
	}

	inline void DropAsset(UACFCameraPreset* Preset)
	{
		if (Preset)
		{
			Preset->GetPackage()->SetDirtyFlag(false);
			Preset->ClearFlags(RF_Public | RF_Standalone);
		}
	}

	inline TArray<uint8> Snapshot(const UObject* Object)
	{
		TArray<uint8> Bytes;
		FObjectWriter Writer(const_cast<UObject*>(Object), Bytes);
		return Bytes;
	}

	template <typename T>
	T* NodeAt(const UACFCameraPreset* Preset, int32 Index)
	{
		return CastChecked<T>(Preset->Nodes[Index].Get());
	}

	struct FDriver
	{
		uint64 Frame = 7000000;
		const FACFCameraEvaluationResult& Step(UACFCameraDirector* Director)
		{
			FACFCameraEvaluationContext Context;
			Context.DeltaTime = 1.f / 60.f;
			Context.FrameNumber = ++Frame;
			return Director->Evaluate(Context);
		}
	};

	/** Preset の要求を1つ持つ単独の Director。パネルのモデルを通して調整する（Start で元の値を記録する）。 */
	struct FTuned
	{
		TStrongObjectPtr<UACFCameraDirector> Director;
		TStrongObjectPtr<USceneComponent> Target;
		FACFCameraRequestHandle Handle;
		TUniquePtr<FACFCameraTuningPanelModel> Model;

		FTuned(UACFCameraPreset* Preset, bool bStart = true)
		{
			Director.Reset(NewObject<UACFCameraDirector>());
			Target.Reset(NewObject<USceneComponent>(GetTransientPackage(), NAME_None, RF_Transient));
			Target->SetMobility(EComponentMobility::Movable);
			FACFCameraRequestParams Params;
			Params.FollowTarget.Component = Target.Get();
			Handle = Director->AddRequest(Preset, Params);
			Model = MakeUnique<FACFCameraTuningPanelModel>();
			Model->SetDirectorForTesting(Director.Get());
			Model->SelectRequest(Handle);
			if (bStart)
			{
				Model->Start();
			}
		}

		EResult Set(int32 NodeIndex, FName NodeClass, EParam Parameter, const FVector& Value)
		{
			Model->SelectNode(NodeIndex, NodeClass);
			return Model->SetValue(Parameter, Value);
		}

		~FTuned()
		{
			if (Director.IsValid())
			{
				Director->StopAllTuning();
				Director->RemoveRequest(Handle, nullptr, false);
			}
		}
	};

	inline const FName FollowClass = UACFCameraNode_Follow::StaticClass()->GetFName();
	inline const FName LensClass = UACFCameraNode_FixedPose::StaticClass()->GetFName();
	inline const FName CollisionClass = UACFCameraNode_Collision::StaticClass()->GetFName();

	inline FString UndoTitle()
	{
		return GEditor && GEditor->Trans ? GEditor->Trans->GetUndoContext(false).Title.ToString() : FString();
	}
}

// 適用するものが無い、パラメータ1つ、1つのトランザクションで複数のパラメータ、他は変わらない、1回の Undo で Apply 全体が戻る、
// Redo で適用し直す、Instanced のノードも記録される、パッケージが未保存になる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyBasicsTest, "ActionCameraFramework.Editor.TuningApply.ApplyUndoRedo", ACFTuningApplyTests::Flags)
bool FACFTuningApplyBasicsTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	if (!TestNotNull(TEXT("Editor transaction buffer"), GEditor ? GEditor->Trans.Get() : nullptr))
	{
		return false;
	}
	FTestRoot TestRoot;
	TestRoot.Test = this;
	TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_ApplyBasics")));
	UPackage* Package = Asset->GetPackage();
	const TArray<uint8> PresetBefore = Snapshot(Asset.Get());
	const FVector DampingBefore = NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Damping.Time;
	TArray<TArray<uint8>> NodesBefore;
	for (const UACFCameraNode* Node : Asset->Nodes)
	{
		NodesBefore.Add(Snapshot(Node));
	}
	FTuned Tuned(Asset.Get());
	FACFCameraTuningPanelModel& Model = *Tuned.Model;
	TestTrue(TEXT("Tuning started"), Model.IsTuning());

	// 何も変えていない: 適用するものは無い。
	FACFCameraTuningChangeSet::FReport Report = Model.ApplyChanges(false);
	TestFalse(TEXT("1. No change: Apply refused"), Report.bOk);
	TestEqual(TEXT("1. No change: nothing written"), Report.NumDone, 0);
	TestEqual(TEXT("1. No change: no pending change"), Model.GetChangeSet().CountState(EState::Pending, true), 0);
	TestFalse(TEXT("1. No change: package clean"), Package->IsDirty());

	// パラメータ1つ。
	TestEqual(TEXT("Tune the offset"), Tuned.Set(0, FollowClass, EParam::CameraOffset, FVector(-500.0, 20.0, 200.0)), EResult::Ok);
	TestEqual(TEXT("Asset untouched while tuning"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Offset, FVector(-300.0, 0.0, 150.0));
	Model.CaptureAll();
	TestEqual(TEXT("2. One pending change"), Model.GetChangeSet().CountState(EState::Pending, true), 1);
	Report = Model.ApplyChanges(false);
	TestTrue(FString::Printf(TEXT("2. Applied (%s)"), *Report.Message), Report.bOk && Report.NumDone == 1);
	TestEqual(TEXT("2. Asset offset"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Offset, FVector(-500.0, 20.0, 200.0));
	TestEqual(TEXT("13. Applied: package dirty"), Package->IsDirty(), true);
	TestEqual(TEXT("One transaction named after the Apply"), UndoTitle(), FString(TEXT("Apply ACF Camera Tuning")));
	TestEqual(TEXT("4. Preset object itself unchanged"), Snapshot(Asset.Get()) == PresetBefore, true);
	for (int32 Index = 1; Index < Asset->Nodes.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("5. Node %d unchanged (byte for byte)"), Index), Snapshot(Asset->Nodes[Index]) == NodesBefore[Index]);
	}
	TestEqual(TEXT("4. The tuned node's other values unchanged (damping)"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Damping.Time, DampingBefore);
	TestTrue(TEXT("12. The instanced node is transactional now"), Asset->Nodes[0]->HasAnyFlags(RF_Transactional));
	TestEqual(TEXT("The change shows as applied"), Model.GetChangeSet().CountState(EState::Applied, true), 1);
	TestFalse(TEXT("Applying again: nothing to apply"), Model.ApplyChanges(false).bOk);

	// パラメータ1つの Undo / Redo。
	TestTrue(TEXT("10. Undo"), GEditor->UndoTransaction());
	TestTrue(TEXT("10. Undo: the node is byte for byte as before"), Snapshot(Asset->Nodes[0]) == NodesBefore[0]);
	TestEqual(TEXT("10. Undo: pending again"), Model.GetChangeSet().CountState(EState::Pending, true), 1);
	TestTrue(TEXT("11. Redo"), GEditor->RedoTransaction());
	TestEqual(TEXT("11. Redo: applied value"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Offset, FVector(-500.0, 20.0, 200.0));
	TestEqual(TEXT("11. Redo: applied again"), Model.GetChangeSet().CountState(EState::Applied, true), 1);

	// 複数のノードの複数のパラメータを、1つのトランザクションで。
	TestEqual(TEXT("Tune the damping"), Tuned.Set(0, FollowClass, EParam::FollowDamping, FVector(0.25, 0.25, 0.5)), EResult::Ok);
	TestEqual(TEXT("Tune the FOV"), Tuned.Set(1, LensClass, EParam::FieldOfView, FVector(70.0, 0.0, 0.0)), EResult::Ok);
	TestEqual(TEXT("Tune the radius"), Tuned.Set(2, CollisionClass, EParam::CollisionRadius, FVector(35.0, 0.0, 0.0)), EResult::Ok);
	const TArray<uint8> FollowAfterFirstApply = Snapshot(Asset->Nodes[0]);
	Report = Model.ApplyChanges(false);
	TestTrue(FString::Printf(TEXT("3. Applied three (%s)"), *Report.Message), Report.bOk && Report.NumDone == 3);
	TestEqual(TEXT("3. Damping"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Damping.Time, FVector(0.25, 0.25, 0.5));
	TestEqual(TEXT("3. FOV"), NodeAt<UACFCameraNode_FixedPose>(Asset.Get(), 1)->FieldOfView, 70.f);
	TestEqual(TEXT("3. Radius"), NodeAt<UACFCameraNode_Collision>(Asset.Get(), 2)->ProbeRadius, 35.f);
	TestEqual(TEXT("3. Four applied"), Model.GetChangeSet().CountState(EState::Applied, true), 4);

	TestTrue(TEXT("10. One Undo reverts the three"), GEditor->UndoTransaction());
	TestTrue(TEXT("10. Follow back to the first Apply"), Snapshot(Asset->Nodes[0]) == FollowAfterFirstApply);
	TestTrue(TEXT("10. Lens back to the asset (byte for byte)"), Snapshot(Asset->Nodes[1]) == NodesBefore[1]);
	TestTrue(TEXT("10. Collision back to the asset (byte for byte)"), Snapshot(Asset->Nodes[2]) == NodesBefore[2]);
	TestEqual(TEXT("10. Three pending, one applied"), Model.GetChangeSet().CountState(EState::Pending, true), 3);
	TestTrue(TEXT("Second Undo reverts the first Apply"), GEditor->UndoTransaction());
	for (int32 Index = 0; Index < Asset->Nodes.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("Both undone: node %d as before"), Index), Snapshot(Asset->Nodes[Index]) == NodesBefore[Index]);
	}
	TestTrue(TEXT("Undo: the preset as before"), Snapshot(Asset.Get()) == PresetBefore);
	// UE はパッケージの未保存の印をトランザクションに記録する: 最初の Apply の前まで Undo すると、それが戻る（そのとき
	// パッケージは保存済みだった）。保存の後なら、Undo しても未保存のまま（SaveReloadAndFailure）。
	TestFalse(TEXT("13. Undone to before the first Apply: the dirty flag of that moment (clean)"), Package->IsDirty());
	TestTrue(TEXT("11. Redo 1"), GEditor->RedoTransaction());
	TestTrue(TEXT("11. Redo 2"), GEditor->RedoTransaction());
	TestEqual(TEXT("11. Redo: four applied"), Model.GetChangeSet().CountState(EState::Applied, true), 4);
	TestEqual(TEXT("11. Redo: radius"), NodeAt<UACFCameraNode_Collision>(Asset.Get(), 2)->ProbeRadius, 35.f);

	// Undo / Redo を繰り返しても、値は正確なまま。
	for (int32 Round = 0; Round < 5; ++Round)
	{
		GEditor->UndoTransaction();
		GEditor->UndoTransaction();
		GEditor->RedoTransaction();
		GEditor->RedoTransaction();
	}
	TestEqual(TEXT("Undo / Redo x5: offset"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Offset, FVector(-500.0, 20.0, 200.0));
	TestEqual(TEXT("Undo / Redo x5: FOV"), NodeAt<UACFCameraNode_FixedPose>(Asset.Get(), 1)->FieldOfView, 70.f);
	TestTrue(TEXT("Undo / Redo x5: the tuning copy is not the asset"), Tuned.Director->GetRequestPreset(Tuned.Handle) != Asset.Get());
	Tuned.Director->StopAllTuning();
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test"))); // テスト用の Asset を Undo の履歴から外す
	DropAsset(Asset.Get());
	return true;
}

// 検証のエラーと警告（と情報）、Asset の外部での編集、ノードの並びの変更。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyRefusalsTest, "ActionCameraFramework.Editor.TuningApply.ValidationAndConflicts", ACFTuningApplyTests::Flags)
bool FACFTuningApplyRefusalsTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	FTestRoot TestRoot;
	TestRoot.Test = this;

	// Warning: 表示され、確認の後でだけ適用される。
	{
		TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_Warning"), EKind::TwoFollows));
		FTuned Tuned(Asset.Get());
		Tuned.Set(0, FollowClass, EParam::CameraOffset, FVector(-350.0, 0.0, 150.0));
		const FACFCameraTuningChangeSet::FReport Check = Tuned.Model->CheckChanges();
		TestTrue(TEXT("7. Check reports the warning"), Check.NumWarnings > 0 && Check.NumErrors == 0);
		TestTrue(TEXT("7. The warning names the conflict"), Check.Issues.ContainsByPredicate([](const FACFCameraPresetIssue& Issue) { return Issue.Id == FName(TEXT("ACF.Preset.BodyConflict")); }));
		const FACFCameraTuningChangeSet::FReport Refused = Tuned.Model->ApplyChanges(false);
		TestFalse(TEXT("7. Not confirmed: refused"), Refused.bOk);
		TestEqual(TEXT("7. Not confirmed: asset unchanged"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Offset, FVector(-300.0, 0.0, 150.0));
		TestFalse(TEXT("7. Not confirmed: package clean"), Asset->GetPackage()->IsDirty());
		const FACFCameraTuningChangeSet::FReport Applied = Tuned.Model->ApplyChanges(true);
		TestTrue(TEXT("7. Confirmed: applied"), Applied.bOk);
		TestEqual(TEXT("7. Confirmed: asset value"), NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Offset, FVector(-350.0, 0.0, 150.0));
		DropAsset(Asset.Get());
	}
	// Error（Asset に最初からある）: 警告を確認しても拒否される。
	{
		TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_Error"), EKind::InvalidLens));
		const TArray<uint8> Before = Snapshot(Asset->Nodes[0]);
		FTuned Tuned(Asset.Get());
		Tuned.Set(0, FollowClass, EParam::CameraOffset, FVector(-350.0, 0.0, 150.0));
		const FACFCameraTuningChangeSet::FReport Refused = Tuned.Model->ApplyChanges(true);
		TestFalse(TEXT("6. Error: refused"), Refused.bOk);
		TestTrue(TEXT("6. Error: reported"), Refused.NumErrors > 0);
		TestTrue(TEXT("6. Error: the asset is untouched"), Snapshot(Asset->Nodes[0]) == Before && !Asset->GetPackage()->IsDirty());
		DropAsset(Asset.Get());
	}
	// Info だけ: 表示され、確認なしで適用される。
	{
		TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_Info"), EKind::NoCollision));
		FTuned Tuned(Asset.Get());
		Tuned.Set(1, LensClass, EParam::FieldOfView, FVector(60.0, 0.0, 0.0));
		const FACFCameraTuningChangeSet::FReport Applied = Tuned.Model->ApplyChanges(false);
		TestTrue(FString::Printf(TEXT("Info only: applied (%d info)"), Applied.NumInfos), Applied.bOk && Applied.NumInfos > 0 && Applied.NumWarnings == 0);
		DropAsset(Asset.Get());
	}
	// 調整を始めた後で Asset が変わる。
	{
		TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_Conflict")));
		FTuned Tuned(Asset.Get());
		FACFCameraTuningPanelModel& Model = *Tuned.Model;
		Tuned.Set(0, FollowClass, EParam::CameraOffset, FVector(-500.0, 0.0, 150.0));
		Model.CaptureAll();
		UACFCameraNode_Follow* Follow = NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0);

		// 別の Editor の操作が、同じパラメータを変える。
		Follow->Modify();
		Follow->Offset = FVector(-320.0, 0.0, 150.0);
		TestEqual(TEXT("8. External edit: conflict"), Model.GetChangeSet().CountState(EState::Conflict, true), 1);
		const FACFCameraTuningChangeSet::FReport Refused = Model.ApplyChanges(true);
		TestFalse(TEXT("8. External edit: refused"), Refused.bOk);
		TestTrue(TEXT("8. External edit: the conflict is described"), Refused.Conflicts.Num() == 1 && Refused.Conflicts[0].Contains(TEXT("changed since tuning started")));
		TestEqual(TEXT("8. External edit: not overwritten"), Follow->Offset, FVector(-320.0, 0.0, 150.0));
		Follow->Offset = FVector(-300.0, 0.0, 150.0);
		TestEqual(TEXT("8. Back to the base value: pending again"), Model.GetChangeSet().CountState(EState::Pending, true), 1);

		// ノードの追加、削除、並べ替え、置き換え。
		UACFCameraNode* Added = NewObject<UACFCameraNode_Collision>(Asset.Get());
		Asset->Nodes.Add(Added);
		TestEqual(TEXT("9. Node added: conflict"), Model.GetChangeSet().CountState(EState::Conflict, true), 1);
		Asset->Nodes.Pop();
		TObjectPtr<UACFCameraNode> Removed = Asset->Nodes.Pop();
		TestEqual(TEXT("9. Node removed: conflict"), Model.GetChangeSet().CountState(EState::Conflict, true), 1);
		Asset->Nodes.Add(Removed);
		Asset->Nodes.Swap(0, 1);
		TestEqual(TEXT("9. Nodes reordered: conflict"), Model.GetChangeSet().CountState(EState::Conflict, true), 1);
		TestFalse(TEXT("9. Reordered: refused"), Model.ApplyChanges(true).bOk);
		Asset->Nodes.Swap(0, 1);
		TObjectPtr<UACFCameraNode> Original = Asset->Nodes[0];
		Asset->Nodes[0] = NewObject<UACFCameraNode_Follow>(Asset.Get());
		CastChecked<UACFCameraNode_Follow>(Asset->Nodes[0].Get())->Offset = FVector(-300.0, 0.0, 150.0);
		TestEqual(TEXT("9. Node replaced by another of the same class: conflict"), Model.GetChangeSet().CountState(EState::Conflict, true), 1);
		Asset->Nodes[0] = Original;
		TestEqual(TEXT("9. Layout restored: pending again"), Model.GetChangeSet().CountState(EState::Pending, true), 1);
		TestEqual(TEXT("9. Asset still untouched"), Follow->Offset, FVector(-300.0, 0.0, 150.0));

		// Discard（Stop Tuning）は要求の変更を忘れ、Asset には触れない。
		Model.Stop();
		TestEqual(TEXT("Stop (discard): no change left"), Model.GetChangeSet().GetChanges().Num(), 0);
		DropAsset(Asset.Get());
	}
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
	return true;
}

// 2人のローカルプレイヤー（2つの Director）と2つの要求: 変更は別々に保たれる。同じパラメータを違う値に調整すると
// 競合になり（黙って混ぜない）、片方を外すと解消する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyPlayersTest, "ActionCameraFramework.Editor.TuningApply.PlayersDoNotMix", ACFTuningApplyTests::Flags)
bool FACFTuningApplyPlayersTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	FTestRoot TestRoot;
	TestRoot.Test = this;
	TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_Players")));
	FTuned Player1(Asset.Get(), false);
	FTuned Player2(Asset.Get(), false);
	Player1.Director->StartTuning(Player1.Handle);
	Player2.Director->StartTuning(Player2.Handle);
	FACFCameraTuningChangeSet Set;
	Player1.Director->SetTuningValue(Player1.Handle, EParam::FieldOfView, FVector(70.0, 0.0, 0.0), 1);
	Player2.Director->SetTuningValue(Player2.Handle, EParam::FieldOfView, FVector(60.0, 0.0, 0.0), 1);
	Player2.Director->SetTuningValue(Player2.Handle, EParam::CollisionRadius, FVector(40.0, 0.0, 0.0), 2);
	TestEqual(TEXT("Player 1: one change"), Set.Capture(*Player1.Director, Player1.Handle, TEXT("P1"), TEXT("PIE / Player 0 / request")), 1);
	TestEqual(TEXT("Player 2: two changes"), Set.Capture(*Player2.Director, Player2.Handle, TEXT("P2"), TEXT("PIE / Player 1 / request")), 2);
	TestEqual(TEXT("Same FOV, different values: both conflict"), Set.CountState(EState::Conflict, true), 2);
	TestEqual(TEXT("The radius (only player 2) is pending"), Set.CountState(EState::Pending, true), 1);
	FACFCameraTuningChangeSet::FReport Report = Set.Apply(false);
	TestFalse(TEXT("Conflicts: refused"), Report.bOk);
	TestTrue(TEXT("The conflict names the other player"), Report.Conflicts.Num() == 2 && Report.Conflicts[0].Contains(TEXT("also tuned by")));
	TestEqual(TEXT("Refused: asset FOV"), NodeAt<UACFCameraNode_FixedPose>(Asset.Get(), 1)->FieldOfView, 90.f);
	for (int32 Index = 0; Index < Set.GetChanges().Num(); ++Index)
	{
		if (Set.GetChanges()[Index].SourceKey == TEXT("P2") && Set.GetChanges()[Index].Parameter == EParam::FieldOfView)
		{
			Set.SetIncluded(Index, false); // プレイヤー 2 の FOV を外す
		}
	}
	Report = Set.Apply(false);
	TestTrue(FString::Printf(TEXT("Player 1 FOV + player 2 radius applied (%s)"), *Report.Message), Report.bOk && Report.NumDone == 2);
	TestEqual(TEXT("FOV of player 1"), NodeAt<UACFCameraNode_FixedPose>(Asset.Get(), 1)->FieldOfView, 70.f);
	TestEqual(TEXT("Radius of player 2"), NodeAt<UACFCameraNode_Collision>(Asset.Get(), 2)->ProbeRadius, 40.f);
	for (int32 Index = 0; Index < Set.GetChanges().Num(); ++Index)
	{
		const FACFCameraTuningChangeSet::FChange& Change = Set.GetChanges()[Index];
		if (Change.SourceKey == TEXT("P2") && Change.Parameter == EParam::FieldOfView)
		{
			Set.SetIncluded(Index, true);
			TestEqual(TEXT("Player 2's FOV now conflicts with the applied asset (not overwritten)"), Set.GetStatus(Index).State, EState::Conflict);
		}
	}
	TestFalse(TEXT("Applying player 2's FOV is refused"), Set.Apply(false).bOk);
	TestEqual(TEXT("Still player 1's FOV"), NodeAt<UACFCameraNode_FixedPose>(Asset.Get(), 1)->FieldOfView, 70.f);
	Player1.Director->StopAllTuning();
	Player2.Director->StopAllTuning();
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
	DropAsset(Asset.Get());
	return true;
}

// Save は適用した変更のパッケージだけを書く。ディスクから読み直すと適用した値になる。読み取り専用のファイルは保存できなかったと
// 報告され、パッケージは未保存のまま。保存の後の Undo はファイルに触れない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplySaveTest, "ActionCameraFramework.Editor.TuningApply.SaveReloadAndFailure", ACFTuningApplyTests::Flags)
bool FACFTuningApplySaveTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	FTestRoot TestRoot;
	TestRoot.Test = this;
	UACFCameraPreset* Asset = MakeAsset(TEXT("DA_Save"));
	UPackage* Package = Asset->GetPackage();
	const FSoftObjectPath AssetPath(Asset);
	UPackage* Bystander = MakeAsset(TEXT("DA_Bystander"))->GetPackage();
	Bystander->SetDirtyFlag(true); // 関係の無い未保存のパッケージ: Save はそれに触れてはいけない
	FString Error;
	if (!TestTrue(TEXT("Initial save of the test asset"), FACFCameraTuningChangeSet::SavePackage(*Package, Error)))
	{
		AddError(Error);
		return false;
	}
	FString Filename;
	FPackageName::TryConvertLongPackageNameToFilename(Package->GetName(), Filename, FPackageName::GetAssetPackageExtension());
	TestTrue(TEXT("The file exists"), IFileManager::Get().FileExists(*Filename));
	{
		FTuned Tuned(Asset);
		Tuned.Set(1, LensClass, EParam::FieldOfView, FVector(65.0, 0.0, 0.0));
		FACFCameraTuningPanelModel& Model = *Tuned.Model;
		TestTrue(TEXT("Applied"), Model.ApplyChanges(false).bOk);
		TestTrue(TEXT("Applied: unsaved"), Model.GetChangeSet().HasUnsavedApplied());
		const FACFCameraTuningChangeSet::FReport Saved = Model.SaveChanges();
		TestTrue(FString::Printf(TEXT("14. Saved (%s)"), *Saved.Message), Saved.bOk && Saved.NumDone == 1);
		TestFalse(TEXT("14. Saved: package clean"), Package->IsDirty());
		TestFalse(TEXT("14. Saved: nothing unsaved"), Model.GetChangeSet().HasUnsavedApplied());
		TestTrue(TEXT("Save did not save the unrelated dirty package"), Bystander->IsDirty());

		// 保存の後の Undo: メモリは戻るが、ファイルは戻らない。パッケージはまた未保存になる。
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Filename);
		TestTrue(TEXT("Undo after save"), GEditor->UndoTransaction());
		TestEqual(TEXT("Undo: memory back to the base"), NodeAt<UACFCameraNode_FixedPose>(Asset, 1)->FieldOfView, 90.f);
		TestTrue(TEXT("Undo: package dirty (memory differs from disk)"), Package->IsDirty());
		TestEqual(TEXT("Undo: the file was not rewritten"), IFileManager::Get().GetTimeStamp(*Filename), Stamp);
		TestTrue(TEXT("Redo"), GEditor->RedoTransaction());
		Tuned.Director->StopAllTuning();
	}
	// ディスクからの再読み込み（Editor 自身の再読み込み）: 保存した値が戻る。
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
	Package->SetDirtyFlag(false); // Redo で保存した値に戻ったので、確認なしで再読み込みする
	FText ReloadError;
	TestTrue(TEXT("14. Reload the package"), UPackageTools::ReloadPackages({ Package }, ReloadError, EReloadPackagesInteractionMode::AssumePositive));
	const UACFCameraPreset* Reloaded = Cast<UACFCameraPreset>(AssetPath.TryLoad());
	if (TestNotNull(TEXT("14. Reloaded asset"), Reloaded))
	{
		TestEqual(TEXT("14. Reloaded: the saved FOV"), NodeAt<UACFCameraNode_FixedPose>(Reloaded, 1)->FieldOfView, 65.f);
		TestEqual(TEXT("14. Reloaded: the other values"), NodeAt<UACFCameraNode_Follow>(Reloaded, 0)->Offset, FVector(-300.0, 0.0, 150.0));
	}

	// 読み取り専用のファイル: 保存されず、報告され、未保存のまま、ファイルは変わらない。
	UACFCameraPreset* Current = const_cast<UACFCameraPreset*>(Reloaded);
	if (Current)
	{
		FTuned Tuned(Current);
		Tuned.Set(2, CollisionClass, EParam::CollisionRadius, FVector(45.0, 0.0, 0.0));
		TestTrue(TEXT("15. Applied"), Tuned.Model->ApplyChanges(false).bOk);
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Filename, true);
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Filename);
		const FACFCameraTuningChangeSet::FReport Failed = Tuned.Model->SaveChanges();
		TestFalse(TEXT("15. Read-only: not reported as saved"), Failed.bOk);
		TestTrue(FString::Printf(TEXT("15. Read-only: the reason is given (%s)"), *Failed.Message), Failed.Message.Contains(TEXT("read-only")) && Failed.Message.Contains(TEXT("NOT saved")));
		TestTrue(TEXT("15. Read-only: package still dirty"), Current->GetPackage()->IsDirty());
		TestTrue(TEXT("15. Read-only: shown as unsaved"), Tuned.Model->GetChangeSet().HasUnsavedApplied());
		TestEqual(TEXT("15. Read-only: file untouched"), IFileManager::Get().GetTimeStamp(*Filename), Stamp);
		FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Filename, false);
		Tuned.Director->StopAllTuning();
		DropAsset(Current);
	}
	// ディスク上の Asset ではない: 理由とともに拒否される。
	TStrongObjectPtr<UACFCameraPreset> TransientPreset(NewObject<UACFCameraPreset>(GetTransientPackage(), NAME_None, RF_Transient));
	TestFalse(TEXT("A transient preset cannot be saved"), FACFCameraTuningChangeSet::SavePackage(*TransientPreset->GetPackage(), Error));
	Bystander->SetDirtyFlag(false);
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
	return true;
}

// 実行中の要求への Apply の影響: 記録はカメラを乱さない。Apply は調整中の要求（そのコピー）には触れず、同じ Asset の
// 調整していない要求には、普通のプロパティの編集とまったく同じように働く（状態はリセットしない）。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyRunningTest, "ActionCameraFramework.Editor.TuningApply.RunningRequestsKeepTheirState", ACFTuningApplyTests::Flags)
bool FACFTuningApplyRunningTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	FTestRoot TestRoot;
	TestRoot.Test = this;
	TStrongObjectPtr<UACFCameraPreset> Asset(MakeAsset(TEXT("DA_Running")));
	NodeAt<UACFCameraNode_Follow>(Asset.Get(), 0)->Damping = FACFCameraPositionDamping::Uniform(0.3f, EACFCameraDampingSpace::World);
	// 同じ内容の参照用の Asset を直接編集する（調整していない要求にとって Apply がこれと同じになるべきもの）。
	TStrongObjectPtr<UACFCameraPreset> Reference(DuplicateObject<UACFCameraPreset>(Asset.Get(), GetTransientPackage()));

	FTuned Tuned(Asset.Get());            // 調整し、毎フレーム記録する
	FTuned TunedRef(Asset.Get(), false);  // 同じように調整するが、記録しない
	TunedRef.Director->StartTuning(TunedRef.Handle);
	FTuned Untuned(Asset.Get(), false);   // 調整していない Asset（共有のプリセットを使う別の要求・プレイヤー）
	FTuned UntunedRef(Reference.Get(), false);
	for (FTuned* T : { &Tuned, &TunedRef })
	{
		T->Director->SetTuningValue(T->Handle, EParam::CameraOffset, FVector(-450.0, 30.0, 180.0), 0);
		T->Director->SetTuningValue(T->Handle, EParam::FollowDamping, FVector(0.1, 0.1, 0.1), 0);
	}
	FDriver Driver;
	bool bTunedSame = true;
	bool bUntunedSame = true;
	auto Run = [&](int32 From, int32 To, bool bCapture)
	{
		for (int32 Frame = From; Frame < To; ++Frame)
		{
			const FVector Location(Frame * 6.0, FMath::Sin(Frame * 0.07) * 120.0, 0.0);
			for (FTuned* T : { &Tuned, &TunedRef, &Untuned, &UntunedRef })
			{
				T->Target->SetWorldLocation(Location);
			}
			FDriver D1 = Driver, D2 = Driver, D3 = Driver, D4 = Driver;
			const FACFCameraPose A = D1.Step(Tuned.Director.Get()).Pose;
			const FACFCameraPose B = D2.Step(TunedRef.Director.Get()).Pose;
			const FACFCameraPose C = D3.Step(Untuned.Director.Get()).Pose;
			const FACFCameraPose D = D4.Step(UntunedRef.Director.Get()).Pose;
			Driver.Frame = D1.Frame;
			bTunedSame &= A.Location == B.Location && A.Rotation == B.Rotation && A.FieldOfView == B.FieldOfView;
			bUntunedSame &= C.Location == D.Location && C.Rotation == D.Rotation && C.FieldOfView == D.FieldOfView;
			if (bCapture)
			{
				Tuned.Model->CaptureAll();
			}
		}
	};
	Run(0, 60, true);
	TestTrue(TEXT("18. Capturing every frame: the tuned camera is bit for bit the uncaptured one"), bTunedSame);
	TestTrue(TEXT("Before Apply: the untuned cameras match"), bUntunedSame);

	const FACFCameraTuningChangeSet::FReport Report = Tuned.Model->ApplyChanges(false);
	TestTrue(FString::Printf(TEXT("Applied (%s)"), *Report.Message), Report.bOk && Report.NumDone == 2);
	// 同じ時点で、参照用の Asset に同じ編集をする。
	ACFCameraTuning::Write(*Reference->Nodes[0], EParam::CameraOffset, FVector(-450.0, 30.0, 180.0));
	ACFCameraTuning::Write(*Reference->Nodes[0], EParam::FollowDamping, FVector(0.1, 0.1, 0.1));
	Run(60, 120, true);
	TestTrue(TEXT("After Apply: the tuned request (on its copy) is unaffected"), bTunedSame);
	TestTrue(TEXT("After Apply: the untuned request behaves exactly like a direct edit of its asset (damping state kept)"), bUntunedSame);
	TestTrue(TEXT("The tuned request still runs on its copy"), Tuned.Director->GetRequestPreset(Tuned.Handle) != Asset.Get());

	for (FTuned* T : { &Tuned, &TunedRef })
	{
		T->Director->StopAllTuning();
	}
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
	DropAsset(Asset.Get());
	return true;
}

// -------------------------------------------------------------------------------------------------------------------
// 実際の PIE での Editor の流れ: PIE で調整し、PIE の実行中は Apply が拒否され、PIE が終わる（変更の記録は値を保ち、PIE の World
// への参照は残らない）。Editor で Apply / Undo / Redo / Save し、もう一度 PIE をすると新しい Asset を使う。

namespace ACFTuningApplyTests
{
	struct FPieFlow
	{
		FAutomationTestBase* Test = nullptr;
		TUniquePtr<FTestRoot> TestRoot;
		TUniquePtr<FACFCameraTuningPanelModel> Model;
		TStrongObjectPtr<UACFCameraPreset> Asset;
		FACFCameraRequestHandle Handle;
		uint64 MarkFrame = 0;
	};
	using FFlowStep = TFunction<bool(FPieFlow&)>; // true = 終わった、false = 次のフレームまで待つ

	class FFlowCommand : public IAutomationLatentCommand
	{
	public:
		FFlowCommand(TSharedRef<FPieFlow> InFlow, TArray<FFlowStep> InSteps) : Flow(InFlow), Steps(MoveTemp(InSteps)) {}
		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			StepStart = StepStart == 0.0 ? Now : StepStart;
			if (Now - StepStart > 90.0)
			{
				Flow->Test->AddError(FString::Printf(TEXT("PIE apply flow: step %d timed out."), Index));
				return true;
			}
			if (Index < Steps.Num() && Steps[Index](*Flow))
			{
				++Index;
				StepStart = 0.0;
			}
			return Index >= Steps.Num();
		}
	private:
		TSharedRef<FPieFlow> Flow;
		TArray<FFlowStep> Steps;
		int32 Index = 0;
		double StepStart = 0.0;
	};

	inline APlayerCameraManager* FirstPiePcm(UWorld*& OutWorld, ULocalPlayer*& OutPlayer)
	{
		TArray<FACFCameraTuningPanelModel::FWorldEntry> Worlds;
		FACFCameraTuningPanelModel::GetPIEWorlds(Worlds);
		OutWorld = Worlds.Num() > 0 ? Worlds[0].World.Get() : nullptr;
		TArray<FACFCameraTuningPanelModel::FPlayerEntry> Players;
		FACFCameraTuningPanelModel::GetPlayers(OutWorld, Players);
		OutPlayer = Players.Num() > 0 ? Players[0].Player.Get() : nullptr;
		const APlayerController* PC = OutPlayer ? OutPlayer->GetPlayerController(OutWorld) : nullptr;
		return PC ? PC->PlayerCameraManager.Get() : nullptr;
	}

	inline bool RequestOnPie(FPieFlow& F)
	{
		UWorld* World = nullptr;
		ULocalPlayer* Player = nullptr;
		if (!FirstPiePcm(World, Player))
		{
			return false; // PIE がまだ始まっていない
		}
		F.Model->SelectWorld(World);
		F.Model->SelectPlayer(Player);
		F.Handle = Player->GetSubsystem<UACFCameraSubsystem>()->RequestCamera(F.Asset.Get(), FACFCameraRequestParams());
		F.MarkFrame = GFrameCounter;
		return true;
	}

	inline bool NoPie(FPieFlow& F)
	{
		TArray<FACFCameraTuningPanelModel::FWorldEntry> Worlds;
		FACFCameraTuningPanelModel::GetPIEWorlds(Worlds);
		return Worlds.IsEmpty() && !(GEditor && GEditor->PlayWorld) && !FACFCameraTuningChangeSet::IsPlaySessionRunning();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyPieTest, "ActionCameraFramework.Editor.TuningApply.RealPIEApplyUndoSaveRestart", ACFTuningApplyTests::Flags)
bool FACFTuningApplyPieTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	TSharedRef<FPieFlow> Flow = MakeShared<FPieFlow>();
	Flow->Test = this;
	Flow->TestRoot = MakeUnique<FTestRoot>();
	Flow->TestRoot->Test = this;
	Flow->Model = MakeUnique<FACFCameraTuningPanelModel>();
	Flow->Asset.Reset(MakeAsset(TEXT("DA_Pie"), EKind::NoCollision)); // Follow（対象なしで止まったまま）と FOV だけの Fixed Pose 90

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/ActionCameraFramework/Samples/L_ACFCameraTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	{
		TArray<FFlowStep> Steps;
		Steps.Add([](FPieFlow& F) { return RequestOnPie(F); });
		Steps.Add([](FPieFlow& F) { return GFrameCounter > F.MarkFrame + 5; });
		Steps.Add([](FPieFlow& F)
		{
			F.Model->SelectRequest(F.Handle);
			F.Test->TestEqual(TEXT("PIE: Start"), F.Model->Start(), EACFCameraTuningResult::Ok);
			F.Model->SelectNode(1, LensClass);
			F.Test->TestEqual(TEXT("PIE: FOV 55"), F.Model->SetValue(EACFCameraTuningParameter::FieldOfView, FVector(55.0, 0.0, 0.0)), EACFCameraTuningResult::Ok);
			const FACFCameraTuningChangeSet::FReport Refused = F.Model->ApplyChanges(true);
			F.Test->TestFalse(TEXT("PIE running: Apply refused"), Refused.bOk);
			F.Test->TestTrue(FString::Printf(TEXT("PIE running: the reason is given (%s)"), *Refused.Message), Refused.Message.Contains(TEXT("play session")));
			F.Test->TestEqual(TEXT("PIE running: the asset is untouched"), NodeAt<UACFCameraNode_FixedPose>(F.Asset.Get(), 1)->FieldOfView, 90.f);
			F.MarkFrame = GFrameCounter;
			return true;
		});
		Steps.Add([](FPieFlow& F) { return GFrameCounter > F.MarkFrame + 5; });
		Steps.Add([](FPieFlow& F)
		{
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			APlayerCameraManager* PCM = FirstPiePcm(World, Player);
			F.Test->TestTrue(FString::Printf(TEXT("PIE: the tuned FOV on the real camera (%.2f)"), PCM ? PCM->GetFOVAngle() : -1.f), PCM && FMath::IsNearlyEqual(PCM->GetFOVAngle(), 55.f, 0.01f));
			return true;
		});
		ADD_LATENT_AUTOMATION_COMMAND(FFlowCommand(Flow, MoveTemp(Steps)));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	{
		TArray<FFlowStep> Steps;
		Steps.Add([](FPieFlow& F) { return NoPie(F); });
		Steps.Add([](FPieFlow& F)
		{
			FACFCameraTuningPanelModel& Model = *F.Model;
			Model.Validate();
			F.Test->TestFalse(TEXT("17. PIE ended: the target is dropped"), Model.GetWorld() != nullptr || Model.GetPlayer() != nullptr);
			F.Test->TestEqual(TEXT("17. PIE ended: the change is kept (captured before the world went away)"), Model.GetChangeSet().CountState(EState::Pending, true), 1);
			const FACFCameraTuningChangeSet::FChange* Change = Model.GetChangeSet().GetChanges().FindByPredicate([](const FACFCameraTuningChangeSet::FChange& C) { return C.IsChanged(); });
			F.Test->TestTrue(TEXT("17. The change refers to the asset by path only"), Change && Change->Preset == FSoftObjectPath(F.Asset.Get()) && Change->Value.X == 55.0);
			F.Test->TestNull(TEXT("17. Nothing resolves to the ended PIE"), Model.ResolveDirector());

			const FACFCameraTuningChangeSet::FReport Applied = Model.ApplyChanges(false);
			F.Test->TestTrue(FString::Printf(TEXT("After PIE: Apply (%s)"), *Applied.Message), Applied.bOk);
			F.Test->TestEqual(TEXT("After PIE: asset FOV"), NodeAt<UACFCameraNode_FixedPose>(F.Asset.Get(), 1)->FieldOfView, 55.f);
			F.Test->TestTrue(TEXT("After PIE: Undo"), GEditor->UndoTransaction());
			F.Test->TestEqual(TEXT("After PIE: Undo restores 90"), NodeAt<UACFCameraNode_FixedPose>(F.Asset.Get(), 1)->FieldOfView, 90.f);
			F.Test->TestTrue(TEXT("After PIE: Redo"), GEditor->RedoTransaction());
			F.Test->TestEqual(TEXT("After PIE: Redo gives 55"), NodeAt<UACFCameraNode_FixedPose>(F.Asset.Get(), 1)->FieldOfView, 55.f);
			const FACFCameraTuningChangeSet::FReport Saved = Model.SaveChanges();
			F.Test->TestTrue(FString::Printf(TEXT("After PIE: Save (%s)"), *Saved.Message), Saved.bOk && !F.Asset->GetPackage()->IsDirty());
			return true;
		});
		ADD_LATENT_AUTOMATION_COMMAND(FFlowCommand(Flow, MoveTemp(Steps)));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	{
		TArray<FFlowStep> Steps;
		Steps.Add([](FPieFlow& F) { return RequestOnPie(F); });
		Steps.Add([](FPieFlow& F)
		{
			// PCM が要求で更新されると、カメラは ACF のものになる（数フレーム。新しく起動した Editor では、最初のフレームで PIE の
			// Viewport がまだ更新されていないことがあり、もっとかかる）。最大 180 フレーム待つ。
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			APlayerCameraManager* PCM = FirstPiePcm(World, Player);
			return GFrameCounter > F.MarkFrame + 180 || (GFrameCounter > F.MarkFrame + 5 && PCM && FMath::IsNearlyEqual(PCM->GetFOVAngle(), 55.f, 0.01f));
		});
		Steps.Add([](FPieFlow& F)
		{
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			APlayerCameraManager* PCM = FirstPiePcm(World, Player);
			const UACFCameraSubsystem* Acf = Player ? Player->GetSubsystem<UACFCameraSubsystem>() : nullptr;
			F.Test->TestTrue(FString::Printf(TEXT("PIE again: the applied asset FOV on the camera (%.2f; ACF %.2f, %llu frames)"), PCM ? PCM->GetFOVAngle() : -1.f,
				Acf ? Acf->GetLastEvaluationResult().Pose.FieldOfView : -1.f, GFrameCounter - F.MarkFrame), PCM && FMath::IsNearlyEqual(PCM->GetFOVAngle(), 55.f, 0.01f));
			F.Test->TestEqual(TEXT("PIE again: nothing is being tuned"), Player->GetSubsystem<UACFCameraSubsystem>()->GetDirector()->GetNumTunedRequests(), 0);
			return true;
		});
		ADD_LATENT_AUTOMATION_COMMAND(FFlowCommand(Flow, MoveTemp(Steps)));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	{
		TArray<FFlowStep> Steps;
		Steps.Add([](FPieFlow& F) { return NoPie(F); });
		Steps.Add([](FPieFlow& F)
		{
			GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
			DropAsset(F.Asset.Get());
			F.Asset.Reset();
			F.Model.Reset();
			F.TestRoot.Reset();
			return true;
		});
		ADD_LATENT_AUTOMATION_COMMAND(FFlowCommand(Flow, MoveTemp(Steps)));
	}
	return true;
}

// 実際のパネルの Widget（Changes の区分）を、その処理を通して動かす: 行、状態、Apply / Save / Clear、要約。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyWidgetTest, "ActionCameraFramework.Editor.TuningApply.WidgetChangesSection", ACFTuningApplyTests::Flags)
bool FACFTuningApplyWidgetTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	if (!FSlateApplication::IsInitialized())
	{
		AddWarning(TEXT("Skipped: Slate is not initialized."));
		return true;
	}
	FTestRoot TestRoot;
	TestRoot.Test = this;
	UACFCameraPreset* Asset = MakeAsset(TEXT("DA_Widget"));
	TStrongObjectPtr<UACFCameraPreset> Keep(Asset);
	FString Error;
	TestTrue(TEXT("Initial save"), FACFCameraTuningChangeSet::SavePackage(*Asset->GetPackage(), Error));
	FTuned Rig(Asset, false);
	TSharedRef<SACFCameraTuningPanel> Panel = SNew(SACFCameraTuningPanel).DirectorForTesting(Rig.Director.Get());
	FACFCameraRequestInfo Info;
	Info.Handle = Rig.Handle;
	Panel->OnRequestSelected(MakeShared<FACFCameraRequestInfo>(Info), ESelectInfo::OnMouseClick);
	Panel->OnStart();
	Panel->Refresh();
	TestEqual(TEXT("No change: no row"), Panel->GetNumChangeRows(), 0);
	TestFalse(TEXT("No change: Apply disabled"), Panel->CanApply());

	Panel->GetModel().SelectNode(1, LensClass);
	Panel->OnComponentCommitted(60.0, ETextCommit::OnEnter, EACFCameraTuningParameter::FieldOfView, 0);
	Panel->Refresh();
	TestEqual(TEXT("One changed parameter listed"), Panel->GetNumChangeRows(), 1);
	TestTrue(TEXT("Apply enabled"), Panel->CanApply());
	const int32 Row = Panel->GetModel().GetChangeSet().GetChanges().IndexOfByPredicate([](const FACFCameraTuningChangeSet::FChange& C) { return C.IsChanged(); });
	TestEqual(TEXT("State: not applied"), Panel->GetChangeStateText(Row).ToString(), FString(TEXT("Not applied")));

	Panel->OnApplyChanges();
	TestEqual(TEXT("Applied through the button"), NodeAt<UACFCameraNode_FixedPose>(Asset, 1)->FieldOfView, 60.f);
	TestEqual(TEXT("State: applied, not saved"), Panel->GetChangeStateText(Row).ToString(), FString(TEXT("Applied, NOT saved")));
	TestTrue(TEXT("The summary warns about unsaved changes"), Panel->GetChangesSummary().ToString().Contains(TEXT("Unsaved")));
	TestTrue(TEXT("The result names the unsaved package"), Panel->GetValidationText().Contains(TEXT("UNSAVED")));
	TestFalse(TEXT("Nothing left to apply"), Panel->CanApply());

	Panel->OnSaveChanges();
	TestEqual(TEXT("State: saved"), Panel->GetChangeStateText(Row).ToString(), FString(TEXT("Applied (asset saved)")));
	TestTrue(TEXT("The last message reports the save"), Panel->GetModel().GetLastMessage().Contains(TEXT("Saved 1 package")));

	GEditor->UndoTransaction();
	TestEqual(TEXT("Undo: the row shows not applied again"), Panel->GetChangeStateText(Row).ToString(), FString(TEXT("Not applied")));
	GEditor->RedoTransaction();

	Panel->OnClearChanges();
	TestEqual(TEXT("Clear List: no row"), Panel->GetNumChangeRows(), 0);
	TestEqual(TEXT("Clear List: the asset keeps the applied value"), NodeAt<UACFCameraNode_FixedPose>(Asset, 1)->FieldOfView, 60.f);
	Rig.Director->StopAllTuning();
	GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
	DropAsset(Asset);
	return true;
}

// Orbital Follow の Recenter / Movement Assistance の値も同じ変更の記録を通る: パネルはそれを使うノードに一覧を出し、Apply は
// 1つのトランザクションで Asset に書き（検証あり: 警告は確認が必要）、Undo / Redo で戻る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyAssistanceTest, "ActionCameraFramework.Editor.TuningApply.MovementAssistance", ACFTuningApplyTests::Flags)
bool FACFTuningApplyAssistanceTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	if (!TestNotNull(TEXT("Editor transaction buffer"), GEditor ? GEditor->Trans.Get() : nullptr))
	{
		return false;
	}
	FTestRoot TestRoot;
	TestRoot.Test = this;
	auto MakeOrbitAsset = []()
	{
		const FString Short = FString::Printf(TEXT("DA_Assist_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Short));
		UPackage* NewPackage = CreatePackage(*(FString(Root) + Short));
		UACFCameraPreset* Preset = NewObject<UACFCameraPreset>(NewPackage, *Short, RF_Public | RF_Standalone | RF_Transactional);
		Preset->DefaultBlendIn = FACFCameraBlendSettings::MakeCut();
		Preset->DefaultBlendOut = FACFCameraBlendSettings::MakeCut();
		UACFCameraNode_OrbitalFollow* Node = NewObject<UACFCameraNode_OrbitalFollow>(Preset);
		Node->bEnableMovementAssistance = true;
		Node->RecenterHeading = EACFCameraRecenterHeading::MovementDirection;
		Preset->Nodes.Add(Node);
		NewPackage->SetDirtyFlag(false);
		return Preset;
	};
	TStrongObjectPtr<UACFCameraPreset> Asset(MakeOrbitAsset());
	UPackage* Package = Asset->GetPackage();
	UACFCameraNode_OrbitalFollow* Orbit = NodeAt<UACFCameraNode_OrbitalFollow>(Asset.Get(), 0);
	const FName OrbitClass = UACFCameraNode_OrbitalFollow::StaticClass()->GetFName();

	FTuned Tuned(Asset.Get());
	FACFCameraTuningPanelModel& Model = *Tuned.Model;
	Model.SelectNode(0, OrbitClass);
	TArray<FACFCameraTuningPanelModel::FParameterRow> Rows;
	Model.GetParameterRows(Rows);
	auto HasRow = [&Rows](EParam Parameter) { return Rows.ContainsByPredicate([Parameter](const FACFCameraTuningPanelModel::FParameterRow& Row) { return Row.Parameter == Parameter && Row.bAvailable; }); };
	TestTrue(TEXT("Panel rows: the assistance values of the selected Orbital Follow"), HasRow(EParam::AssistMaxYawSpeed) && HasRow(EParam::AssistInputThreshold) && HasRow(EParam::RecenterDelay));
	TestFalse(TEXT("Panel rows: no 'not tunable' row for assistance values"), Rows.ContainsByPredicate([](const FACFCameraTuningPanelModel::FParameterRow& Row) { return !Row.bAvailable && Row.Parameter >= EParam::RecenterDelay; }));

	// 2つの値、1回の Apply、1つのトランザクション。Undo / Redo。
	const TArray<uint8> Before = Snapshot(Orbit);
	TestEqual(TEXT("Tune max yaw speed"), Tuned.Set(0, OrbitClass, EParam::AssistMaxYawSpeed, FVector(45.0, 0.0, 0.0)), EResult::Ok);
	TestEqual(TEXT("Tune input threshold"), Tuned.Set(0, OrbitClass, EParam::AssistInputThreshold, FVector(3.0, 0.0, 0.0)), EResult::Ok);
	TestEqual(TEXT("Asset untouched while tuning"), Orbit->MaxAssistanceYawSpeed, 90.f);
	Model.CaptureAll();
	TestEqual(TEXT("Two pending changes"), Model.GetChangeSet().CountState(EState::Pending, true), 2);
	FACFCameraTuningChangeSet::FReport Report = Model.ApplyChanges(false);
	TestTrue(FString::Printf(TEXT("Applied (%s)"), *Report.Message), Report.bOk && Report.NumDone == 2);
	TestTrue(TEXT("Asset values"), Orbit->MaxAssistanceYawSpeed == 45.f && Orbit->InputActivityThreshold == 3.f);
	TestEqual(TEXT("One transaction"), UndoTitle(), FString(TEXT("Apply ACF Camera Tuning")));
	TestTrue(TEXT("Package dirty"), Package->IsDirty());
	TestTrue(TEXT("Undo"), GEditor->UndoTransaction());
	TestTrue(TEXT("Undo: the node byte for byte as before"), Snapshot(Orbit) == Before);
	TestTrue(TEXT("Redo"), GEditor->RedoTransaction());
	TestTrue(TEXT("Redo: values again"), Orbit->MaxAssistanceYawSpeed == 45.f && Orbit->InputActivityThreshold == 3.f);

	DropAsset(Asset.Get());

	// Preset Validation が警告する値（ノイズの水準より上のしきい値）: 確認するまで拒否される（別の Asset で行う。
	// 最初の Asset の元の値は、その調整を始めたときの値のため）。
	{
		TStrongObjectPtr<UACFCameraPreset> Warned(MakeOrbitAsset());
		FTuned WarnedTuned(Warned.Get());
		UACFCameraNode_OrbitalFollow* WarnedOrbit = NodeAt<UACFCameraNode_OrbitalFollow>(Warned.Get(), 0);
		TestEqual(TEXT("Tune input threshold 45"), WarnedTuned.Set(0, OrbitClass, EParam::AssistInputThreshold, FVector(45.0, 0.0, 0.0)), EResult::Ok);
		WarnedTuned.Model->CaptureAll();
		const FACFCameraTuningChangeSet::FReport Check = WarnedTuned.Model->CheckChanges();
		TestTrue(FString::Printf(TEXT("Check names the warning (%s)"), *Check.Message), Check.NumErrors == 0
			&& Check.Issues.ContainsByPredicate([](const FACFCameraPresetIssue& Issue) { return Issue.Id == FName(TEXT("ACF.Assist.InputThresholdHigh")); }));
		TestFalse(TEXT("Not confirmed: refused"), WarnedTuned.Model->ApplyChanges(false).bOk);
		TestEqual(TEXT("Not confirmed: asset unchanged"), WarnedOrbit->InputActivityThreshold, 5.f);
		TestTrue(TEXT("Confirmed: applied"), WarnedTuned.Model->ApplyChanges(true).bOk);
		TestEqual(TEXT("Confirmed: asset value"), WarnedOrbit->InputActivityThreshold, 45.f);
		DropAsset(Warned.Get());
	}
	return true;
}

// -------------------------------------------------------------------------------------------------------------------
// ACF.Sample.Assist のカメラで調整した値が、そのプリセットの Asset に保存され、次の PIE で戻る。コマンドは Asset そのものを
// 要求し（実行時のコピーではない）、切り替え（Off / On）は調整用のコピーにだけ効く。一時的なテストのルートにある
// DA_ACFSample_Assist のコピーが代わりを務める（CVar ACF.Sample.AssistPreset）ので、サンプルの Asset は書かない。他にも:
// 実行時のコピーは保存できないと報告される、Reset した値は候補に出ない、Stop Tuning（捨てる）は何も保存しない、Apply の
// Undo / Redo、読み直したファイルにその値がある、サンプルのプリセットは変わらない。

namespace ACFTuningApplyTests
{
	const TCHAR* const AssistSamplePath = TEXT("/ActionCameraFramework/Samples/DA_ACFSample_Assist.DA_ACFSample_Assist");
	const TCHAR* const ThirdPersonSamplePath = TEXT("/ActionCameraFramework/Samples/DA_ACFSample_ThirdPerson.DA_ACFSample_ThirdPerson");

	struct FAssistFlow
	{
		FAutomationTestBase* Test = nullptr;
		TUniquePtr<FTestRoot> TestRoot;
		TUniquePtr<FACFCameraTuningPanelModel> Model;
		TStrongObjectPtr<UACFCameraPreset> Asset; // 代わりの保存先（ディスク上の、テストのルートにあるもの）
		FSoftObjectPath AssetPath;
		TArray<TArray<uint8>> SamplesBefore;      // DA_ACFSample_Assist / ThirdPerson（プリセットとノード）
		FString SavedCVar;
		uint64 MarkFrame = 0;
	};
	using FAssistStep = TFunction<bool(FAssistFlow&)>;

	class FAssistCommand : public IAutomationLatentCommand
	{
	public:
		FAssistCommand(TSharedRef<FAssistFlow> InFlow, TArray<FAssistStep> InSteps) : Flow(InFlow), Steps(MoveTemp(InSteps)) {}
		virtual bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			StepStart = StepStart == 0.0 ? Now : StepStart;
			if (Now - StepStart > 90.0)
			{
				Flow->Test->AddError(FString::Printf(TEXT("Assist save flow: step %d timed out."), Index));
				return true;
			}
			if (Index < Steps.Num() && Steps[Index](*Flow))
			{
				++Index;
				StepStart = 0.0;
			}
			return Index >= Steps.Num();
		}
	private:
		TSharedRef<FAssistFlow> Flow;
		TArray<FAssistStep> Steps;
		int32 Index = 0;
		double StepStart = 0.0;
	};

	inline TArray<TArray<uint8>> SnapshotSamples()
	{
		TArray<TArray<uint8>> Out;
		for (const TCHAR* Path : { AssistSamplePath, ThirdPersonSamplePath })
		{
			const UACFCameraPreset* Preset = LoadObject<UACFCameraPreset>(nullptr, Path);
			Out.Add(Preset ? Snapshot(Preset) : TArray<uint8>());
			for (const UACFCameraNode* Node : Preset ? Preset->Nodes : TArray<TObjectPtr<UACFCameraNode>>())
			{
				Out.Add(Snapshot(Node));
			}
			Out.Add({ static_cast<uint8>(Preset && Preset->GetPackage()->IsDirty()) });
		}
		return Out;
	}

	inline UACFCameraSubsystem* PieAcf(UWorld*& OutWorld, ULocalPlayer*& OutPlayer)
	{
		return FirstPiePcm(OutWorld, OutPlayer) && OutPlayer ? OutPlayer->GetSubsystem<UACFCameraSubsystem>() : nullptr;
	}

	/** PIE の World で ACF.Sample.Assist <Args> を実行する。PIE がまだ始まっていなければ false。 */
	inline bool AssistExec(FAssistFlow& F, const TCHAR* Args)
	{
		UWorld* World = nullptr;
		ULocalPlayer* Player = nullptr;
		if (!PieAcf(World, Player) || !Player->GetPlayerController(World) || !Player->GetPlayerController(World)->GetPawn())
		{
			return false;
		}
		GEngine->Exec(World, *FString::Printf(TEXT("ACF.Sample.Assist %s"), Args));
		F.MarkFrame = GFrameCounter;
		return true;
	}

	/** ACF.Sample.Assist の要求（デバッグ名で探す: 最後の評価結果はそれより前のことがあるため）。 */
	inline FACFCameraRequestHandle AssistHandle(UACFCameraSubsystem* Acf)
	{
		TArray<FACFCameraRequestInfo> Infos;
		Acf->GetDirector()->GetRequestInfos(Infos);
		const FACFCameraRequestInfo* Info = Infos.FindByPredicate([](const FACFCameraRequestInfo& I) { return I.DebugName == FName(TEXT("Sample_Assist")); });
		return Info ? Info->Handle : FACFCameraRequestHandle();
	}

	inline bool NoPie(FAssistFlow&)
	{
		FPieFlow Unused;
		return NoPie(Unused);
	}

	inline const UACFCameraNode_OrbitalFollow* FirstOrbit(const UACFCameraPreset* Preset)
	{
		for (const UACFCameraNode* Node : Preset ? Preset->Nodes : TArray<TObjectPtr<UACFCameraNode>>())
		{
			if (const UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(Node))
			{
				return Orbit;
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FACFTuningApplyAssistSampleTest, "ActionCameraFramework.Editor.TuningApply.AssistSampleSaveAcrossPIE", ACFTuningApplyTests::Flags)
bool FACFTuningApplyAssistSampleTest::RunTest(const FString& Parameters)
{
	using namespace ACFTuningApplyTests;
	IConsoleVariable* PresetVar = IConsoleManager::Get().FindConsoleVariable(TEXT("ACF.Sample.AssistPreset"));
	const UACFCameraPreset* Sample = LoadObject<UACFCameraPreset>(nullptr, AssistSamplePath);
	if (!TestNotNull(TEXT("ACF.Sample.AssistPreset exists (sample commands are compiled)"), PresetVar)
		|| !TestNotNull(TEXT("DA_ACFSample_Assist exists (Scripts/CreateManualTestAssets.py)"), Sample))
	{
		return false;
	}
	TSharedRef<FAssistFlow> Flow = MakeShared<FAssistFlow>();
	Flow->Test = this;
	Flow->TestRoot = MakeUnique<FTestRoot>();
	Flow->TestRoot->Test = this;
	Flow->Model = MakeUnique<FACFCameraTuningPanelModel>();
	Flow->SamplesBefore = SnapshotSamples();

	// 実行時のコピー（以前のコマンドが要求していたもの）: その変更は、一時的なオブジェクトに黙って書かれるのではなく、
	// 保存できないものとして表示される。
	{
		TStrongObjectPtr<UACFCameraPreset> RuntimeCopy(DuplicateObject<UACFCameraPreset>(Sample, GetTransientPackage()));
		FTuned Tuned(RuntimeCopy.Get());
		TestEqual(TEXT("Runtime copy: tune Stop Speed"), Tuned.Set(0, UACFCameraNode_OrbitalFollow::StaticClass()->GetFName(), EParam::AssistStopSpeed, FVector(40.0, 0.0, 0.0)), EResult::Ok);
		Tuned.Model->CaptureAll();
		const FACFCameraTuningChangeSet::FReport Check = Tuned.Model->CheckChanges();
		TestEqual(TEXT("Runtime copy: the change is a conflict"), Tuned.Model->GetChangeSet().CountState(EState::Conflict, true), 1);
		const FACFCameraTuningChangeSet::FChange* Change = Tuned.Model->GetChangeSet().GetChanges().FindByPredicate([](const FACFCameraTuningChangeSet::FChange& C) { return C.IsChanged(); });
		const FString Reason = Change ? Tuned.Model->GetChangeSet().GetStatus(static_cast<int32>(Change - Tuned.Model->GetChangeSet().GetChanges().GetData())).Reason : FString();
		TestTrue(FString::Printf(TEXT("Runtime copy: the reason says it cannot be saved (%s)"), *Reason), Reason.Contains(TEXT("not a preset asset on disk")));
		TestFalse(TEXT("Runtime copy: Apply refused"), Tuned.Model->ApplyChanges(true).bOk);
	}

	// 代わりの保存先: テストのルートにある DA_ACFSample_Assist のコピー。ディスクに保存する。
	{
		const FString Short = FString::Printf(TEXT("DA_AssistSave_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Short));
		UPackage* Package = CreatePackage(*(FString(Root) + Short));
		UACFCameraPreset* Asset = DuplicateObject<UACFCameraPreset>(Sample, Package, *Short);
		Asset->SetFlags(RF_Public | RF_Standalone | RF_Transactional);
		FString Error;
		if (!TestTrue(TEXT("Stand-in asset saved"), FACFCameraTuningChangeSet::SavePackage(*Package, Error)))
		{
			AddError(Error);
			return false;
		}
		Flow->Asset.Reset(Asset);
		Flow->AssetPath = FSoftObjectPath(Asset);
		Flow->SavedCVar = PresetVar->GetString();
		PresetVar->Set(*Flow->AssetPath.ToString(), ECVF_SetByCode);
		TestEqual(TEXT("Stand-in: Stop Speed 75"), FirstOrbit(Asset)->StopSpeedThreshold, 75.f);
	}

	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/ActionCameraFramework/Samples/L_ACFCameraTest")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	{
		// PIE、ACF.Sample.Assist On、Start Tuning、Stop Speed を調整する（と、もう一度 Reset する値）。
		TArray<FAssistStep> Steps;
		Steps.Add([](FAssistFlow& F) { return AssistExec(F, TEXT("On")); });
		Steps.Add([](FAssistFlow& F) { return GFrameCounter > F.MarkFrame + 5; });
		Steps.Add([](FAssistFlow& F)
		{
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			UACFCameraSubsystem* Acf = PieAcf(World, Player);
			const FACFCameraRequestHandle Handle = AssistHandle(Acf);
			F.Test->TestTrue(TEXT("PIE: the command requests the asset itself (no runtime copy)"), Acf->GetDirector()->GetRequestPreset(Handle) == F.Asset.Get());
			F.Model->SelectWorld(World);
			F.Model->SelectPlayer(Player);
			F.Model->SelectRequest(Handle);
			F.Test->TestEqual(TEXT("PIE: Start Tuning"), F.Model->Start(), EACFCameraTuningResult::Ok);
			F.Model->SelectNode(0, UACFCameraNode_OrbitalFollow::StaticClass()->GetFName());
			F.Test->TestEqual(TEXT("PIE: Stop Speed 40"), F.Model->SetValue(EParam::AssistStopSpeed, FVector(40.0, 0.0, 0.0)), EResult::Ok);
			F.Test->TestEqual(TEXT("PIE: Max Yaw Speed 45"), F.Model->SetValue(EParam::AssistMaxYawSpeed, FVector(45.0, 0.0, 0.0)), EResult::Ok);
			F.Test->TestEqual(TEXT("PIE: Reset Max Yaw Speed"), F.Model->ResetParameter(EParam::AssistMaxYawSpeed), EResult::Ok);
			F.Test->TestEqual(TEXT("PIE: the asset is not written while PIE runs"), FirstOrbit(F.Asset.Get())->StopSpeedThreshold, 75.f);
			// パネルは更新のときに記録するので、ここでパネルと同じように記録する。
			F.Model->CaptureAll();
			return AssistExec(F, TEXT("Off"));
		});
		Steps.Add([](FAssistFlow& F) { return GFrameCounter > F.MarkFrame + 3; });
		Steps.Add([](FAssistFlow& F)
		{
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			UACFCameraSubsystem* Acf = PieAcf(World, Player);
			const UACFCameraPreset* Used = Acf->GetDirector()->GetRequestPreset(AssistHandle(Acf));
			F.Test->TestTrue(TEXT("Off: on the tuning copy, assistance off"), Used != F.Asset.Get() && FirstOrbit(Used) && !FirstOrbit(Used)->bEnableMovementAssistance);
			F.Test->TestTrue(TEXT("Off: the asset keeps assistance on"), FirstOrbit(F.Asset.Get())->bEnableMovementAssistance);
			return AssistExec(F, TEXT("On Movement"));
		});
		Steps.Add([](FAssistFlow& F) { return GFrameCounter > F.MarkFrame + 3; });
		Steps.Add([](FAssistFlow& F)
		{
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			UACFCameraSubsystem* Acf = PieAcf(World, Player);
			const FACFCameraRequestHandle Handle = AssistHandle(Acf);
			FACFCameraTuningValue Value;
			F.Test->TestTrue(TEXT("Off / On: the same request"), Handle == F.Model->GetRequest());
			F.Test->TestEqual(TEXT("Off / On: Stop Speed readable"), Acf->GetDirector()->GetTuningValue(Handle, EParam::AssistStopSpeed, INDEX_NONE, Value), EResult::Ok);
			F.Test->TestEqual(TEXT("Off / On: the tuned Stop Speed is kept"), Value.Value.X, 40.0);
			const UACFCameraNode_OrbitalFollow* Used = FirstOrbit(Acf->GetDirector()->GetRequestPreset(Handle));
			F.Test->TestTrue(TEXT("On Movement: copy on, Movement Direction; the asset stays Target Facing"), Used && Used->bEnableMovementAssistance
				&& Used->RecenterHeading == EACFCameraRecenterHeading::MovementDirection && FirstOrbit(F.Asset.Get())->RecenterHeading == EACFCameraRecenterHeading::TargetFacing);
			return AssistExec(F, TEXT("Release"));
		});
		ADD_LATENT_AUTOMATION_COMMAND(FAssistCommand(Flow, MoveTemp(Steps)));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	{
		// PIE が終わった。Changes > Check > Apply to Asset（Undo / Redo）> Save Asset。ディスクから読み直す。
		TArray<FAssistStep> Steps;
		Steps.Add([](FAssistFlow& F) { return NoPie(F); });
		Steps.Add([](FAssistFlow& F)
		{
			FACFCameraTuningPanelModel& Model = *F.Model;
			Model.Validate();
			const TArray<FACFCameraTuningChangeSet::FChange>& Changes = Model.GetChangeSet().GetChanges();
			const int32 NumChanged = static_cast<int32>(Algo::CountIf(Changes, [](const FACFCameraTuningChangeSet::FChange& C) { return C.IsChanged(); }));
			const FACFCameraTuningChangeSet::FChange* Change = Changes.FindByPredicate([](const FACFCameraTuningChangeSet::FChange& C) { return C.IsChanged(); });
			F.Test->TestEqual(TEXT("After PIE: one change (the reset value and the toggles are not offered)"), NumChanged, 1);
			F.Test->TestTrue(TEXT("After PIE: Stop Speed 75 -> 40 for the asset (by path), shown with the target"), Change && Change->Parameter == EParam::AssistStopSpeed
				&& Change->Preset == F.AssetPath && Change->BaseValue.X == 75.0 && Change->Value.X == 40.0 && Change->Property == FName(TEXT("StopSpeedThreshold")));
			const FACFCameraTuningChangeSet::FReport Check = Model.CheckChanges();
			F.Test->TestTrue(FString::Printf(TEXT("Check (%s)"), *Check.Message), Check.NumErrors == 0 && Model.GetChangeSet().CountState(EState::Pending, true) == 1);
			const FACFCameraTuningChangeSet::FReport Applied = Model.ApplyChanges(false);
			F.Test->TestTrue(FString::Printf(TEXT("Apply to Asset (%s)"), *Applied.Message), Applied.bOk && Applied.NumDone == 1);
			F.Test->TestEqual(TEXT("Applied: 40"), FirstOrbit(F.Asset.Get())->StopSpeedThreshold, 40.f);
			F.Test->TestTrue(TEXT("Applied: only the number, the toggles of the copy are not applied"), FirstOrbit(F.Asset.Get())->bEnableMovementAssistance
				&& FirstOrbit(F.Asset.Get())->RecenterHeading == EACFCameraRecenterHeading::TargetFacing && FirstOrbit(F.Asset.Get())->MaxAssistanceYawSpeed == 90.f);
			F.Test->TestTrue(TEXT("Undo"), GEditor->UndoTransaction());
			F.Test->TestEqual(TEXT("Undo: 75"), FirstOrbit(F.Asset.Get())->StopSpeedThreshold, 75.f);
			F.Test->TestTrue(TEXT("Redo"), GEditor->RedoTransaction());
			F.Test->TestEqual(TEXT("Redo: 40"), FirstOrbit(F.Asset.Get())->StopSpeedThreshold, 40.f);
			const FACFCameraTuningChangeSet::FReport Saved = Model.SaveChanges();
			F.Test->TestTrue(FString::Printf(TEXT("Save Asset (%s)"), *Saved.Message), Saved.bOk && !F.Asset->GetPackage()->IsDirty());

			// ファイル: パッケージをディスクから読み直す。
			GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
			UPackage* Package = F.Asset->GetPackage();
			F.Asset.Reset();
			FText ReloadError;
			F.Test->TestTrue(TEXT("Reload from disk"), UPackageTools::ReloadPackages({ Package }, ReloadError, EReloadPackagesInteractionMode::AssumePositive));
			UACFCameraPreset* Reloaded = Cast<UACFCameraPreset>(F.AssetPath.TryLoad());
			F.Test->TestTrue(TEXT("Reloaded: Stop Speed 40 on disk"), Reloaded && FirstOrbit(Reloaded) && FirstOrbit(Reloaded)->StopSpeedThreshold == 40.f);
			F.Asset.Reset(Reloaded);
			return true;
		});
		ADD_LATENT_AUTOMATION_COMMAND(FAssistCommand(Flow, MoveTemp(Steps)));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	{
		// もう一度 PIE で ACF.Sample.Assist On: 保存した値になる。その後 Stop Tuning（捨てる）は何も保存しない。
		TArray<FAssistStep> Steps;
		Steps.Add([](FAssistFlow& F) { return AssistExec(F, TEXT("On")); });
		Steps.Add([](FAssistFlow& F) { return GFrameCounter > F.MarkFrame + 5; });
		Steps.Add([](FAssistFlow& F)
		{
			UWorld* World = nullptr;
			ULocalPlayer* Player = nullptr;
			UACFCameraSubsystem* Acf = PieAcf(World, Player);
			const FACFCameraRequestHandle Handle = AssistHandle(Acf);
			const UACFCameraPreset* Used = Acf->GetDirector()->GetRequestPreset(Handle);
			F.Test->TestTrue(TEXT("PIE again: the saved Stop Speed 40 is used"), Used == F.Asset.Get() && FirstOrbit(Used) && FirstOrbit(Used)->StopSpeedThreshold == 40.f);
			F.Test->TestEqual(TEXT("PIE again: nothing is being tuned"), Acf->GetDirector()->GetNumTunedRequests(), 0);
			F.Model->Validate();
			F.Model->SelectWorld(World);
			F.Model->SelectPlayer(Player);
			F.Model->SelectRequest(Handle);
			F.Test->TestEqual(TEXT("Discard: Start"), F.Model->Start(), EResult::Ok);
			F.Model->SelectNode(0, UACFCameraNode_OrbitalFollow::StaticClass()->GetFName());
			F.Test->TestEqual(TEXT("Discard: Stop Speed 10"), F.Model->SetValue(EParam::AssistStopSpeed, FVector(10.0, 0.0, 0.0)), EResult::Ok);
			F.Model->CaptureAll();
			F.Test->TestEqual(TEXT("Discard: Stop Tuning (discard)"), F.Model->Stop(), EResult::Ok);
			return AssistExec(F, TEXT("Release"));
		});
		ADD_LATENT_AUTOMATION_COMMAND(FAssistCommand(Flow, MoveTemp(Steps)));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	{
		TArray<FAssistStep> Steps;
		Steps.Add([](FAssistFlow& F) { return NoPie(F); });
		Steps.Add([](FAssistFlow& F)
		{
			FACFCameraTuningPanelModel& Model = *F.Model;
			Model.Validate();
			Model.CaptureAll();
			F.Test->TestEqual(TEXT("Discard: nothing pending"), Model.GetChangeSet().CountState(EState::Pending, true), 0);
			F.Test->TestFalse(TEXT("Discard: no change with 10"), Model.GetChangeSet().GetChanges().ContainsByPredicate([](const FACFCameraTuningChangeSet::FChange& C) { return C.IsChanged() && C.Value.X == 10.0; }));
			F.Test->TestEqual(TEXT("Discard: the asset keeps the saved 40"), FirstOrbit(F.Asset.Get())->StopSpeedThreshold, 40.f);
			F.Test->TestFalse(TEXT("Discard: the asset is clean"), F.Asset->GetPackage()->IsDirty());
			F.Test->TestTrue(TEXT("The sample presets (DA_ACFSample_Assist / ThirdPerson) are untouched and clean"), SnapshotSamples() == F.SamplesBefore);

			IConsoleManager::Get().FindConsoleVariable(TEXT("ACF.Sample.AssistPreset"))->Set(*F.SavedCVar, ECVF_SetByCode);
			GEditor->ResetTransaction(FText::FromString(TEXT("ACF tuning apply test")));
			DropAsset(F.Asset.Get());
			F.Asset.Reset();
			F.Model.Reset();
			F.TestRoot.Reset();
			return true;
		});
		ADD_LATENT_AUTOMATION_COMMAND(FAssistCommand(Flow, MoveTemp(Steps)));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
