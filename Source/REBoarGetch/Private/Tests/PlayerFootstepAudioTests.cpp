#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Audio/BoarAudioTypes.h"
#include "Player/PlayerFootstepAudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Player/BoarPlayerCharacter.h"
#include "Sound/SoundBase.h"

// Playerの接地面別足音の回帰テスト。
// 音の聞こえ方・Animationとの同期はPIEで確認する。ここでは「足元のPhysical MaterialからSurface Typeを得る」
// 「材質未設定とTrace失敗を区別する」「接地面の音源を選び、直前と同じ音を避ける」ことだけを検証する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarPlayerFootstepAudioTest, "REBoarGetch.Spec.PlayerFootstepAudio",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarPlayerFootstepAudioTest::RunTest(const FString& Parameters)
{
	// 候補の選択：0件は無し、1件は常に同じ、複数なら直前を避けつつ全候補を使う。
	{
		FRandomStream Stream(1234);
		TestEqual(TEXT("候補0件はINDEX_NONE"), UPlayerFootstepAudioComponent::PickVariationIndex(0, INDEX_NONE, Stream), INDEX_NONE);
		TestEqual(TEXT("候補1件は直前と同じでも0"), UPlayerFootstepAudioComponent::PickVariationIndex(1, 0, Stream), 0);

		int32 Previous = INDEX_NONE;
		TArray<int32> Counts = { 0, 0, 0 };
		bool bRepeated = false;
		for (int32 Step = 0; Step < 300; ++Step)
		{
			const int32 Index = UPlayerFootstepAudioComponent::PickVariationIndex(3, Previous, Stream);
			bRepeated |= Index == Previous;
			if (!TestTrue(TEXT("候補の範囲内"), Counts.IsValidIndex(Index)))
				break;
			++Counts[Index];
			Previous = Index;
		}
		TestFalse(TEXT("複数候補では同じ音を連続させない"), bRepeated);
		TestTrue(TEXT("全候補が選ばれる"), Counts[0] > 0 && Counts[1] > 0 && Counts[2] > 0);
	}

	// 接地面の設定：登録済みかつ音源ありだけを返し、空の項目・未登録・Defaultは既定の足音へ回す。
	{
		USoundBase* GrassSound = LoadObject<USoundBase>(nullptr, TEXT("/Engine/EngineSounds/WhiteNoise.WhiteNoise"));
		FBoarPlayerAudioSettings Settings;
		FBoarFootstepSurfaceSound& Grass = Settings.SurfaceFootsteps.AddDefaulted_GetRef();
		Grass.Surface = SurfaceType1;
		Grass.Sounds.Add(GrassSound);
		FBoarFootstepSurfaceSound& Empty = Settings.SurfaceFootsteps.AddDefaulted_GetRef();
		Empty.Surface = SurfaceType2;
		Empty.Sounds.Add(nullptr);

		if (GrassSound)
			TestTrue(TEXT("登録済みの接地面は設定を返す"), UPlayerFootstepAudioComponent::FindSurfaceSound(Settings, SurfaceType1) == &Settings.SurfaceFootsteps[0]);
		TestNull(TEXT("音源が空の項目は既定へ"), UPlayerFootstepAudioComponent::FindSurfaceSound(Settings, SurfaceType2));
		TestNull(TEXT("未登録の接地面は既定へ"), UPlayerFootstepAudioComponent::FindSurfaceSound(Settings, SurfaceType3));
		TestNull(TEXT("Defaultは常に既定へ"), UPlayerFootstepAudioComponent::FindSurfaceSound(Settings, SurfaceType_Default));
	}

	// 足元の判定：Physical Materialあり・なし・Trace失敗を区別する。
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	if (!TestNotNull(TEXT("検証World"), World))
		return false;

	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const auto PlayerClass = LoadClass<ABoarPlayerCharacter>(
		nullptr, TEXT("/Game/REBoarGetch/BP/Player/BP_PlayerCharacter.BP_PlayerCharacter_C"));
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("既存Player BP"), PlayerClass) || !TestNotNull(TEXT("Cube Mesh"), Cube))
		return false;

	// 2枚の床（Physical Materialあり／なし）を離して置く。Cubeは1辺100cm、上面はZ=50。
	const auto SpawnFloor = [&](const FVector& Location, UPhysicalMaterial* PhysMaterial)
	{
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator, Spawn);
		UStaticMeshComponent* Mesh = Floor ? Floor->GetStaticMeshComponent() : nullptr;
		if (Mesh)
		{
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(Cube);
			Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
			if (PhysMaterial)
				Mesh->SetPhysMaterialOverride(PhysMaterial);
		}
		return Floor;
	};

	UPhysicalMaterial* GrassMaterial = NewObject<UPhysicalMaterial>(GetTransientPackage());
	GrassMaterial->SurfaceType = SurfaceType1;
	const FVector PhysFloor(0.0, 0.0, 0.0);
	const FVector PlainFloor(1000.0, 0.0, 0.0);
	if (!TestNotNull(TEXT("Physical Materialありの床"), SpawnFloor(PhysFloor, GrassMaterial))
		|| !TestNotNull(TEXT("Physical Materialなしの床"), SpawnFloor(PlainFloor, nullptr)))
		return false;

	ABoarPlayerCharacter* Player = World->SpawnActor<ABoarPlayerCharacter>(PlayerClass, FVector(0.0, 3000.0, 300.0), FRotator::ZeroRotator, Spawn);
	UPlayerFootstepAudioComponent* FootstepAudio = Player ? Player->FindComponentByClass<UPlayerFootstepAudioComponent>() : nullptr;
	if (!TestNotNull(TEXT("PlayerにFootstepAudioComponentがある"), FootstepAudio))
		return false;

	// 生成直後の物体をScene Queryへ反映させる。
	World->Tick(LEVELTICK_All, 0.016f);

	// 足のBoneは床の上面（Z=50）付近にあるものとして調べる。
	const FVector FootOffset(0.0, 0.0, 52.0);
	const FPlayerFootstepSurface OnPhys = FootstepAudio->ResolveSurfaceAt(PhysFloor + FootOffset);
	TestEqual(TEXT("Physical Materialの床はSurface Typeを返す"), static_cast<int32>(OnPhys.Surface), static_cast<int32>(SurfaceType1));
	TestTrue(TEXT("Physical Materialから決まった"), OnPhys.Source == EPlayerFootstepSurfaceSource::PhysicalMaterial);

	const FPlayerFootstepSurface OnPlain = FootstepAudio->ResolveSurfaceAt(PlainFloor + FootOffset);
	TestEqual(TEXT("材質未設定の床はDefault"), static_cast<int32>(OnPlain.Surface), static_cast<int32>(SurfaceType_Default));
	TestTrue(TEXT("材質未設定として区別する"), OnPlain.Source == EPlayerFootstepSurfaceSource::NoPhysicalMaterial);

	const FPlayerFootstepSurface InAir = FootstepAudio->ResolveSurfaceAt(FVector(5000.0, 0.0, 52.0));
	TestEqual(TEXT("足元に何も無ければDefault"), static_cast<int32>(InAir.Surface), static_cast<int32>(SurfaceType_Default));
	TestTrue(TEXT("Trace失敗として区別する"), InAir.Source == EPlayerFootstepSurfaceSource::TraceMissed);

	// Player自身のCapsuleの中から調べても、Player自身を地面と誤認しない。
	Player->SetActorLocation(PlainFloor + FVector(0.0, 0.0, 150.0), false, nullptr, ETeleportType::TeleportPhysics);
	World->Tick(LEVELTICK_All, 0.016f);
	const FPlayerFootstepSurface UnderSelf = FootstepAudio->ResolveSurfaceAt(PlainFloor + FootOffset);
	TestTrue(TEXT("Player自身を無視して床に当たる"), UnderSelf.Source == EPlayerFootstepSurfaceSource::NoPhysicalMaterial);

	return true;
}

// 実際のLevelで、足元の判定がどの接地面を返すかを数える調査用テスト（合否は出さず、結果をログへ出す）。
// Editorのヘッドレス読み込みではWorldがTickせず、読み込み直後のPhysical MaterialがScene Queryへ反映されないことがあるため、
// -gameで対象Levelを起動し、Tick済みのゲームWorldでPlayerのUPlayerFootstepAudioComponentの判定をそのまま使って調べる。
// Playerが居ないWorld（Spec実行時のEditor等）では何もしない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoarFootstepSurfaceSurveyTest, "REBoarGetch.Survey.FootstepSurfaces",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoarFootstepSurfaceSurveyTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World())
			World = Context.World();
	}

	ABoarPlayerCharacter* Player = nullptr;
	for (TActorIterator<ABoarPlayerCharacter> It(World ? World : static_cast<UWorld*>(nullptr)); World && It; ++It)
		Player = *It;
	UPlayerFootstepAudioComponent* FootstepAudio = Player ? Player->FindComponentByClass<UPlayerFootstepAudioComponent>() : nullptr;
	if (!FootstepAudio)
	{
		AddInfo(TEXT("ゲームWorldにPlayerが無いため調査しない（-gameで対象Levelを開いて実行する）"));
		return true;
	}

	// 調査範囲：Pawnを止める静的な地形・床の外接範囲。
	FBox Bounds(ForceInit);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<UStaticMeshComponent*> Meshes(*It);
		for (const UStaticMeshComponent* Mesh : Meshes)
		{
			if (Mesh->IsCollisionEnabled() && Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
				Bounds += Mesh->Bounds.GetBox();
		}
	}
	if (!TestTrue(TEXT("地面の範囲がある"), Bounds.IsValid != 0))
		return false;

	TMap<FString, int32> Counts;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(FootstepSurfaceSurvey), true, Player);
	const FCollisionObjectQueryParams Objects(Player->GetPlayerAudio().FootstepTraceObjectTypes);
	constexpr int32 GridSteps = 40;
	// 地面の位置へ足を置いたとして判定する（足のBoneは接地面のわずかに上にある）。
	constexpr double FootHeightAboveGround = 5.0;
	for (int32 IX = 0; IX < GridSteps; ++IX)
	{
		for (int32 IY = 0; IY < GridSteps; ++IY)
		{
			const double X = FMath::Lerp(Bounds.Min.X, Bounds.Max.X, (IX + 0.5) / GridSteps);
			const double Y = FMath::Lerp(Bounds.Min.Y, Bounds.Max.Y, (IY + 0.5) / GridSteps);
			FHitResult Ground;
			if (!World->LineTraceSingleByObjectType(Ground, FVector(X, Y, Bounds.Max.Z + 100.0), FVector(X, Y, Bounds.Min.Z - 100.0), Objects, Query))
				continue;
			if (!Ground.GetComponent() || Ground.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
				continue;

			const FPlayerFootstepSurface Surface = FootstepAudio->ResolveSurfaceAt(Ground.ImpactPoint + FVector(0.0, 0.0, FootHeightAboveGround));
			FString Key = Surface.Source == EPlayerFootstepSurfaceSource::PhysicalMaterial
				? FString::Printf(TEXT("SurfaceType%d"), static_cast<int32>(Surface.Surface))
				: (Surface.Source == EPlayerFootstepSurfaceSource::NoPhysicalMaterial ? TEXT("Default(NoPhysMat)") : TEXT("Default(TraceMissed)"));
			if (Surface.Source != EPlayerFootstepSurfaceSource::PhysicalMaterial)
			{
				const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Ground.GetComponent());
				Key += FString::Printf(TEXT(" %s"), Mesh && Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : *GetNameSafe(Ground.GetComponent()));
			}
			++Counts.FindOrAdd(Key);
		}
	}

	Counts.ValueSort([](int32 A, int32 B) { return A > B; });
	for (const TPair<FString, int32>& Pair : Counts)
		AddInfo(FString::Printf(TEXT("FootstepSurvey %s: %s = %d"), *World->GetMapName(), *Pair.Key, Pair.Value));
	return true;
}

#endif
