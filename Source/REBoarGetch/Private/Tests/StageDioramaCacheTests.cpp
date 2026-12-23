#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UI/StageSelect/BoarStagePreviewActor.h"
#include "UI/StageSelect/StageDioramaCache.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStageDioramaCacheTest, "REBoarGetch.Spec.StageDiorama.CacheLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FStageDioramaCacheTest::RunTest(const FString& Parameters)
{
	const auto Initialization = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
	UWorld* FirstWorld = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	UWorld* SecondWorld = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
		ERHIFeatureLevel::Num, &Initialization);
	FStageDioramaCache Cache;
	ON_SCOPE_EXIT
	{
		Cache.Release();
		if (SecondWorld)
			SecondWorld->DestroyWorld(false);
		if (FirstWorld)
			FirstWorld->DestroyWorld(false);
	};
	if (!TestNotNull(TEXT("元のWorld"), FirstWorld) || !TestNotNull(TEXT("遷移先World"), SecondWorld))
		return false;

	UMaterial* Material = UMaterial::GetDefaultMaterial(MD_Surface);
	const FName StageId(TEXT("Stage01"));
	const TSoftClassPtr<ABoarStagePreviewActor> EmptyClass(ABoarStagePreviewActor::StaticClass());
	const TSoftClassPtr<ABoarStagePreviewActor> DioramaClass(FSoftObjectPath(
		TEXT("/Game/REBoarGetch/UI/StagePreview/BP_Stage01_Diorama.BP_Stage01_Diorama_C")));
	TestNull(TEXT("撮影する部品がない場合はサムネイルに委ねる"),
		Cache.GetOrCreate(FirstWorld, *FirstWorld, StageId, EmptyClass, Material));
	TestFalse(TEXT("失敗した一時Actorを残さない"), static_cast<bool>(TActorIterator<ABoarStagePreviewActor>(FirstWorld)));

	auto* First = Cache.GetOrCreate(FirstWorld, *FirstWorld, StageId, DioramaClass, Material);
	if (!TestNotNull(TEXT("失敗後も同じStageで生成できる"), First))
		return false;
	TestTrue(TEXT("同じStageのMaterialを再利用する"),
		Cache.GetOrCreate(FirstWorld, *FirstWorld, StageId, DioramaClass, Material) == First);
	Cache.Retain([StageId](FName Id) { return Id == StageId; });
	TestTrue(TEXT("表示範囲内のStageを保持する"), Cache.OwnsBrush(First));

	auto* Second = Cache.GetOrCreate(SecondWorld, *SecondWorld, StageId, DioramaClass, Material);
	TestTrue(TEXT("別Worldでは既存のStage IDでも生成し直す"), Second && Second != First);
	TestFalse(TEXT("旧WorldのActorを残さない"), static_cast<bool>(TActorIterator<ABoarStagePreviewActor>(FirstWorld)));
	Cache.Release();
	Cache.Release();
	TestFalse(TEXT("閉じた画面のActorを残さない"), static_cast<bool>(TActorIterator<ABoarStagePreviewActor>(SecondWorld)));
	TestFalse(TEXT("閉じた画面のMaterialをキャッシュから外す"), Cache.OwnsBrush(Second));
	return true;
}
#endif
