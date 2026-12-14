#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Animation/AnimMontage.h"
#include "Presentation/Common/PresentationMontage.h"
#include "UObject/Package.h"

// FPresentationMontageのうち、MontageからSlot名とSingle Nodeで再生するアニメを取り出す部分を確かめる。
// 実際の切り替え（AnimInstanceのSlotの重みを見る部分）は、AnimGraphを持つMeshが要るためPIEで確かめる。

// Slot名と代替アニメの取り出し。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPresentationMontageFallbackTest, "REBoarGetch.Spec.PresentationMontage.Fallback",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPresentationMontageFallbackTest::RunTest(const FString& Parameters)
{
	UAnimMontage* Empty = NewObject<UAnimMontage>(GetTransientPackage());
	UAnimMontage* Preferred = NewObject<UAnimMontage>(GetTransientPackage());
	UAnimMontage* Segment = NewObject<UAnimMontage>(GetTransientPackage());

	// 新しいMontageには既定のSlot（DefaultSlot）が1つ入っているため、Slotの無いMontageとして空にする。
	Empty->SlotAnimTracks.Reset();

	TestEqual(TEXT("Slotが無ければNAME_None"), FPresentationMontage::GetSlotName(*Empty), FName(NAME_None));
	TestNull(TEXT("指定もSegmentも無ければ代替アニメは無い"), FPresentationMontage::GetFallbackSequence(*Empty, nullptr));
	TestTrue(TEXT("指定があればそれを使う"), FPresentationMontage::GetFallbackSequence(*Empty, Preferred) == Preferred);

	UAnimMontage* WithTrack = NewObject<UAnimMontage>(GetTransientPackage());
	WithTrack->SlotAnimTracks.Reset();
	FSlotAnimationTrack& Track = WithTrack->SlotAnimTracks.AddDefaulted_GetRef();
	Track.SlotName = TEXT("FullBody");
	FAnimSegment& First = Track.AnimTrack.AnimSegments.AddDefaulted_GetRef();
	First.SetAnimReference(Segment);

	TestEqual(TEXT("最初のSlot名"), FPresentationMontage::GetSlotName(*WithTrack), FName(TEXT("FullBody")));
	TestTrue(TEXT("指定が無ければ最初のSegmentのアニメ"), FPresentationMontage::GetFallbackSequence(*WithTrack, nullptr) == Segment);
	TestTrue(TEXT("指定があればSegmentより優先する"), FPresentationMontage::GetFallbackSequence(*WithTrack, Preferred) == Preferred);
	return true;
}
#endif
