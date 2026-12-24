#include "Stage/NetPracticeBoar.h"
#include "Capture/CaptureComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Stage/BoarFacilityVisualSettings.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"

ANetPracticeBoar::ANetPracticeBoar()
{
	AutoPossessAI = EAutoPossessAI::Disabled;
	// 当たり判定（cm）：半径58・半分の高さ70。下の仮の見た目（胴の長さ約150cm）を包む大きさ。
	GetCapsuleComponent()->SetCapsuleSize(58, 70);

	// 見た目はキューブを組み合わせた仮のBoar（胴・鼻・両耳）。数値は位置（cm）とScale。
	const auto* Visuals = GetDefault<UBoarFacilityVisualSettings>();
	UStaticMesh* Shape = Visuals->DefaultShape.LoadSynchronous();
	UMaterialInterface* Surface = Visuals->PracticeBoar.LoadSynchronous();
	auto Add = [&](FName Name, FVector P, FVector S)
	{
		auto* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(GetRootComponent());
		C->SetStaticMesh(Shape);
		C->SetMaterial(0, Surface);
		C->SetRelativeLocation(P);
		C->SetRelativeScale3D(S);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
	};

	Add(TEXT("Body"), FVector(0, 0, 0), FVector(1.5, .8, .8));
	Add(TEXT("Snout"), FVector(87, 0, -10), FVector(.35, .5, .35));
	Add(TEXT("EarLeft"), FVector(45, -26, 45), FVector(.25, .15, .4));
	Add(TEXT("EarRight"), FVector(45, 26, 45), FVector(.25, .15, .4));

	// 頭上に捕獲の成否を表示する文字（中心から125cm上、文字の高さ24cm）。
	Feedback = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Feedback"));
	Feedback->SetupAttachment(GetRootComponent());
	Feedback->SetRelativeLocation(FVector(0, 0, 125));
	Feedback->SetWorldSize(24);
	Feedback->SetHorizontalAlignment(EHTA_Center);
	Feedback->SetText(ReadyText);
}

void ANetPracticeBoar::BeginPlay()
{
	Super::BeginPlay();
	GetCharacterMovement()->DisableMovement();
	// 配置済みのComponentは保存時の文字を持つため、Actorに設定した文をここで反映する。
	Feedback->SetText(ReadyText);

	if (auto* C = FindComponentByClass<UCaptureComponent>())
	{
		C->OnCaptured.AddUniqueDynamic(this, &ANetPracticeBoar::Captured);
	}
}

void ANetPracticeBoar::Captured(AActor*)
{
	Feedback->SetText(CapturedText);
	Feedback->SetTextRenderColor(FColor::Yellow);

	// 表示を読めるよう、最低0.5秒は「CAPTURE OK」を残す。
	constexpr float MinResetDelay = .5f;
	GetWorldTimerManager().SetTimer(ResetTimer, this, &ANetPracticeBoar::ResetDummy, FMath::Max(MinResetDelay, ResetDelay), false);
}

void ANetPracticeBoar::ResetDummy()
{
	if (auto* C = FindComponentByClass<UCaptureComponent>())
		C->Release();

	GetCharacterMovement()->DisableMovement();
	Feedback->SetText(ReadyText);
	Feedback->SetTextRenderColor(FColor::Cyan);
}

void ANetPracticeBoar::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(ResetTimer);
	Super::EndPlay(Reason);
}
