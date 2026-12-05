#include "Animation/BoarAnimAuthoringLibrary.h"

#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

#if WITH_EDITOR
bool UBoarAnimAuthoringLibrary::ResampleBlendSpace(UBlendSpace* BlendSpace)
{
	if (!BlendSpace)
	{
		return false;
	}
	BlendSpace->Modify();
	BlendSpace->ResampleData();
	BlendSpace->MarkPackageDirty();
	return true;
}

FString UBoarAnimAuthoringLibrary::DescribeBlendWeights(UBlendSpace* BlendSpace, float X)
{
	if (!BlendSpace)
	{
		return TEXT("None");
	}
	TArray<FBlendSampleData> Samples;
	int32 TriangulationIndex = 0;
	BlendSpace->GetSamplesFromBlendInput(FVector(X, 0.0, 0.0), Samples, TriangulationIndex, false);
	TArray<FString> Parts;
	for (const FBlendSampleData& Sample : Samples)
	{
		const FBlendSample& Data = BlendSpace->GetBlendSample(Sample.SampleDataIndex);
		Parts.Add(FString::Printf(TEXT("%s=%.3f"), Data.Animation ? *Data.Animation->GetName() : TEXT("None"), Sample.TotalWeight));
	}
	return FString::Join(Parts, TEXT(", "));
}
#endif
