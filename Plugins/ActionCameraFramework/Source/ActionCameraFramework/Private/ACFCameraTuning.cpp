#include "ACFCameraTuning.h"
#include "ACFCameraDirector.h"
#include "ACFCameraHealth.h"
#include "ACFCameraNode.h"
#include "ACFCameraPreset.h"
#include "Nodes/ACFCameraNode_Collision.h"
#include "Nodes/ACFCameraNode_FixedPose.h"
#include "Nodes/ACFCameraNode_Follow.h"
#include "Nodes/ACFCameraNode_LockOn.h"
#include "Nodes/ACFCameraNode_OrbitalFollow.h"
#include "Nodes/ACFCameraNode_ShotAnchor.h"
#include "UObject/Package.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

// 実行時の調整（README の調整の章）。パラメータの表はあえて明示的にしている（ノードのクラス → メンバー）: パラメータは少なく、
// 読みやすく、汎用のリフレクションの層は無い。パラメータを足す = enum の値1つと、Access() のその case。

namespace ACFTuningImpl
{
	/** ツール用の、カメラの対象の「Actor (Component)」。無い・破棄されたなら空。 */
	static FString DescribeTarget(const FACFCameraTarget& Target)
	{
		const AActor* Actor = Target.Actor.Get();
		const USceneComponent* Component = Target.Component.Get();
		if (Actor && Component)
		{
			return FString::Printf(TEXT("%s (%s)"), *Actor->GetActorNameOrLabel(), *Component->GetName());
		}
		return Actor ? Actor->GetActorNameOrLabel() : Component ? Component->GetName() : FString();
	}

	/**
	 * Orbital Follow の Recenter / Movement Assistance のスカラー（1行に1つ: メンバー、プロパティ名、範囲）。
	 * bAssistanceOnly = Enable Movement Assistance がオンの間だけ持つ。それ以外は Recenter When Idle でも持つ。
	 */
	struct FAssistScalar
	{
		EACFCameraTuningParameter Parameter;
		float UACFCameraNode_OrbitalFollow::* Member;
		const TCHAR* Property;
		const TCHAR* DisplayName;
		double Min;
		double Max;
		bool bAssistanceOnly;
	};
	static constexpr double Unbounded = std::numeric_limits<double>::infinity();
	static const FAssistScalar AssistScalars[] = {
		{ EACFCameraTuningParameter::RecenterDelay, &UACFCameraNode_OrbitalFollow::RecenterDelay, TEXT("RecenterDelay"), TEXT("Recenter Delay"), 0.0, Unbounded, false },
		{ EACFCameraTuningParameter::RecenterTime, &UACFCameraNode_OrbitalFollow::RecenterTime, TEXT("RecenterTime"), TEXT("Recenter Time"), 0.01, Unbounded, false },
		{ EACFCameraTuningParameter::AssistStartSpeed, &UACFCameraNode_OrbitalFollow::StartSpeedThreshold, TEXT("StartSpeedThreshold"), TEXT("Start Speed Threshold"), 0.0, Unbounded, true },
		{ EACFCameraTuningParameter::AssistStopSpeed, &UACFCameraNode_OrbitalFollow::StopSpeedThreshold, TEXT("StopSpeedThreshold"), TEXT("Stop Speed Threshold"), 0.0, Unbounded, true },
		{ EACFCameraTuningParameter::AssistMovementDuration, &UACFCameraNode_OrbitalFollow::RequiredMovementDuration, TEXT("RequiredMovementDuration"), TEXT("Required Movement Duration"), 0.0, Unbounded, true },
		{ EACFCameraTuningParameter::AssistBackwardExclusion, &UACFCameraNode_OrbitalFollow::BackwardExclusionAngle, TEXT("BackwardExclusionAngle"), TEXT("Backward Exclusion Angle"), 0.0, 180.0, true },
		{ EACFCameraTuningParameter::AssistDeadZone, &UACFCameraNode_OrbitalFollow::AngularDeadZone, TEXT("AngularDeadZone"), TEXT("Angular Dead Zone"), 0.0, 180.0, true },
		{ EACFCameraTuningParameter::AssistMaxYawSpeed, &UACFCameraNode_OrbitalFollow::MaxAssistanceYawSpeed, TEXT("MaxAssistanceYawSpeed"), TEXT("Max Assistance Yaw Speed"), 0.01, Unbounded, true },
		{ EACFCameraTuningParameter::AssistInputThreshold, &UACFCameraNode_OrbitalFollow::InputActivityThreshold, TEXT("InputActivityThreshold"), TEXT("Input Activity Threshold"), 0.0, Unbounded, true },
	};

	static const FAssistScalar* FindAssistScalar(EACFCameraTuningParameter Parameter)
	{
		for (const FAssistScalar& Row : AssistScalars)
		{
			if (Row.Parameter == Parameter)
			{
				return &Row;
			}
		}
		return nullptr;
	}

	/** Parameter を持つ Node のメンバー: ベクトル（OutVector）か float（OutScalar）。Node が持たなければ false。 */
	static bool Access(UACFCameraNode& Node, EACFCameraTuningParameter Parameter, FVector*& OutVector, float*& OutScalar, FName& OutProperty)
	{
		OutVector = nullptr;
		OutScalar = nullptr;
		if (const FAssistScalar* Row = FindAssistScalar(Parameter))
		{
			// ノードがそれを使うところだけ（Field Of View とその Override の切り替えと同じ）。
			UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(&Node);
			if (Orbit && (Orbit->bEnableMovementAssistance || (!Row->bAssistanceOnly && Orbit->bRecenterWhenIdle)))
			{
				OutScalar = &(Orbit->*(Row->Member));
				OutProperty = Row->Property;
			}
			return OutScalar != nullptr;
		}
		switch (Parameter)
		{
		case EACFCameraTuningParameter::FollowDamping:
			if (UACFCameraNode_Follow* Follow = Cast<UACFCameraNode_Follow>(&Node))
			{
				OutVector = &Follow->Damping.Time;
				OutProperty = TEXT("Damping.Time");
			}
			else if (UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(&Node))
			{
				OutVector = &Orbit->PivotDamping.Time;
				OutProperty = TEXT("PivotDamping.Time");
			}
			else if (UACFCameraNode_LockOn* LockOn = Cast<UACFCameraNode_LockOn>(&Node))
			{
				OutVector = &LockOn->PivotDamping.Time;
				OutProperty = TEXT("PivotDamping.Time");
			}
			break;
		case EACFCameraTuningParameter::FieldOfView:
			// ノードが実際に FOV を設定するところだけ（その Override の切り替えがオン）。
			if (UACFCameraNode_FixedPose* Fixed = Cast<UACFCameraNode_FixedPose>(&Node); Fixed && Fixed->bOverrideFieldOfView)
			{
				OutScalar = &Fixed->FieldOfView;
				OutProperty = TEXT("FieldOfView");
			}
			else if (UACFCameraNode_ShotAnchor* Shot = Cast<UACFCameraNode_ShotAnchor>(&Node); Shot && Shot->bOverrideFieldOfView)
			{
				OutScalar = &Shot->FieldOfView;
				OutProperty = TEXT("FieldOfView");
			}
			break;
		case EACFCameraTuningParameter::CameraOffset:
			if (UACFCameraNode_Follow* Follow = Cast<UACFCameraNode_Follow>(&Node))
			{
				OutVector = &Follow->Offset;
				OutProperty = TEXT("Offset");
			}
			else if (UACFCameraNode_OrbitalFollow* Orbit = Cast<UACFCameraNode_OrbitalFollow>(&Node))
			{
				OutVector = &Orbit->ShoulderOffset;
				OutProperty = TEXT("ShoulderOffset");
			}
			else if (UACFCameraNode_LockOn* LockOn = Cast<UACFCameraNode_LockOn>(&Node))
			{
				OutVector = &LockOn->ShoulderOffset;
				OutProperty = TEXT("ShoulderOffset");
			}
			else if (UACFCameraNode_ShotAnchor* Shot = Cast<UACFCameraNode_ShotAnchor>(&Node))
			{
				OutVector = &Shot->CameraOffset;
				OutProperty = TEXT("CameraOffset");
			}
			break;
		case EACFCameraTuningParameter::CollisionRadius:
			if (UACFCameraNode_Collision* Collision = Cast<UACFCameraNode_Collision>(&Node))
			{
				OutScalar = &Collision->ProbeRadius;
				OutProperty = TEXT("ProbeRadius");
			}
			break;
		default:
			break;
		}
		return OutVector || OutScalar;
	}

	static bool IsKnown(EACFCameraTuningParameter Parameter)
	{
		return Parameter == EACFCameraTuningParameter::FollowDamping || Parameter == EACFCameraTuningParameter::FieldOfView
			|| Parameter == EACFCameraTuningParameter::CameraOffset || Parameter == EACFCameraTuningParameter::CollisionRadius
			|| FindAssistScalar(Parameter) != nullptr;
	}

	static constexpr EACFCameraTuningParameter AllParameters[] = { EACFCameraTuningParameter::FollowDamping, EACFCameraTuningParameter::FieldOfView,
		EACFCameraTuningParameter::CameraOffset, EACFCameraTuningParameter::CollisionRadius,
		EACFCameraTuningParameter::RecenterDelay, EACFCameraTuningParameter::RecenterTime, EACFCameraTuningParameter::AssistStartSpeed,
		EACFCameraTuningParameter::AssistStopSpeed, EACFCameraTuningParameter::AssistMovementDuration, EACFCameraTuningParameter::AssistBackwardExclusion,
		EACFCameraTuningParameter::AssistDeadZone, EACFCameraTuningParameter::AssistMaxYawSpeed, EACFCameraTuningParameter::AssistInputThreshold };
}

TConstArrayView<EACFCameraTuningParameter> ACFCameraTuning::GetAllParameters()
{
	return ACFTuningImpl::AllParameters;
}

bool ACFCameraTuning::IsAlwaysListed(EACFCameraTuningParameter Parameter)
{
	return ACFTuningImpl::IsKnown(Parameter) && ACFTuningImpl::FindAssistScalar(Parameter) == nullptr;
}

const TCHAR* ACFCameraTuning::LexToString(EACFCameraTuningResult Result)
{
	switch (Result)
	{
	case EACFCameraTuningResult::Ok: return TEXT("Ok");
	case EACFCameraTuningResult::NotAvailable: return TEXT("NotAvailable");
	case EACFCameraTuningResult::NoPlayer: return TEXT("NoPlayer");
	case EACFCameraTuningResult::NoRequest: return TEXT("NoRequest");
	case EACFCameraTuningResult::NotTuning: return TEXT("NotTuning");
	case EACFCameraTuningResult::NoNode: return TEXT("NoNode");
	case EACFCameraTuningResult::InvalidValue: return TEXT("InvalidValue");
	case EACFCameraTuningResult::InvalidParameter: return TEXT("InvalidParameter");
	default: return TEXT("?");
	}
}

bool ACFCameraTuning::HasParameter(const UACFCameraNode& Node, EACFCameraTuningParameter Parameter)
{
	FVector* Vector;
	float* Scalar;
	FName Property;
	return ACFTuningImpl::Access(const_cast<UACFCameraNode&>(Node), Parameter, Vector, Scalar, Property);
}

int32 ACFCameraTuning::FindNode(const UACFCameraPreset& Preset, EACFCameraTuningParameter Parameter, int32 NodeIndex)
{
	if (NodeIndex != INDEX_NONE)
	{
		return Preset.Nodes.IsValidIndex(NodeIndex) && Preset.Nodes[NodeIndex] && HasParameter(*Preset.Nodes[NodeIndex], Parameter) ? NodeIndex : INDEX_NONE;
	}
	int32 FirstDisabled = INDEX_NONE;
	for (int32 Index = 0; Index < Preset.Nodes.Num(); ++Index)
	{
		const UACFCameraNode* Node = Preset.Nodes[Index];
		if (Node && HasParameter(*Node, Parameter))
		{
			if (Node->bEnabled)
			{
				return Index;
			}
			FirstDisabled = FirstDisabled == INDEX_NONE ? Index : FirstDisabled;
		}
	}
	return FirstDisabled;
}

bool ACFCameraTuning::Read(const UACFCameraNode& Node, EACFCameraTuningParameter Parameter, FACFCameraTuningValue& Out)
{
	FVector* Vector;
	float* Scalar;
	FName Property;
	if (!ACFTuningImpl::Access(const_cast<UACFCameraNode&>(Node), Parameter, Vector, Scalar, Property))
	{
		return false;
	}
	Out.Value = Vector ? *Vector : FVector(*Scalar, 0.0, 0.0);
	Out.bScalar = Scalar != nullptr;
	Out.NodeClass = Node.GetClass()->GetFName();
	Out.Property = Property;
	return true;
}

bool ACFCameraTuning::IsValidValue(EACFCameraTuningParameter Parameter, const FVector& Value)
{
	if (!ACFCameraValidation::IsFinite(Value))
	{
		return false;
	}
	switch (Parameter)
	{
	case EACFCameraTuningParameter::FollowDamping: return Value.X >= 0.0 && Value.Y >= 0.0 && Value.Z >= 0.0; // 負の Damping は Damping ではない
	case EACFCameraTuningParameter::FieldOfView: return ACFCameraValidation::IsValidFov(static_cast<float>(Value.X));
	case EACFCameraTuningParameter::CameraOffset: return true;
	case EACFCameraTuningParameter::CollisionRadius: return Value.X >= 0.0; // 負の半径はライントレースになってしまう
	default:
		if (const ACFTuningImpl::FAssistScalar* Row = ACFTuningImpl::FindAssistScalar(Parameter))
		{
			return Value.X >= Row->Min && Value.X <= Row->Max; // プロパティの ClampMin / ClampMax
		}
		return false;
	}
}

EACFCameraTuningResult ACFCameraTuning::Write(UACFCameraNode& Node, EACFCameraTuningParameter Parameter, const FVector& Value)
{
	FVector* Vector;
	float* Scalar;
	FName Property;
	if (!ACFTuningImpl::IsKnown(Parameter))
	{
		return EACFCameraTuningResult::InvalidParameter;
	}
	if (!ACFTuningImpl::Access(Node, Parameter, Vector, Scalar, Property))
	{
		return EACFCameraTuningResult::NoNode;
	}
	if (!IsValidValue(Parameter, Value))
	{
		return EACFCameraTuningResult::InvalidValue;
	}
	if (Vector)
	{
		*Vector = Value;
	}
	else
	{
		*Scalar = static_cast<float>(Value.X);
	}
	return EACFCameraTuningResult::Ok;
}

int32 ACFCameraTuning::CountChanged(const UACFCameraPreset& Original, const UACFCameraPreset& Copy)
{
	int32 Changed = 0;
	for (int32 Index = 0; Index < Original.Nodes.Num() && Index < Copy.Nodes.Num(); ++Index)
	{
		const UACFCameraNode* From = Original.Nodes[Index];
		const UACFCameraNode* To = Copy.Nodes[Index];
		for (const EACFCameraTuningParameter Parameter : ACFTuningImpl::AllParameters)
		{
			FACFCameraTuningValue A;
			FACFCameraTuningValue B;
			if (From && To && Read(*From, Parameter, A) && Read(*To, Parameter, B) && A.Value != B.Value)
			{
				++Changed;
			}
		}
	}
	return Changed;
}

// -------------------------------------------------------------------------------------------------
// Director 側（セッションは Director ごと = ローカルプレイヤーごと）

#if ACF_WITH_RUNTIME_TUNING

FACFCameraTuningSession* UACFCameraDirector::FindTuningSession(FACFCameraRequestHandle Handle)
{
	return Handle.IsValid() ? TuningSessions.FindByPredicate([Handle](const FACFCameraTuningSession& Session) { return Session.Handle == Handle; }) : nullptr;
}

EACFCameraTuningResult UACFCameraDirector::StartTuning(FACFCameraRequestHandle Handle)
{
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	FACFCameraRequestEntry* Entry = FindLiveEntry(Target);
	const UACFCameraPreset* Original = Entry ? Entry->Rig.GetPreset() : nullptr;
	if (!Original)
	{
		return EACFCameraTuningResult::NoRequest;
	}
	if (FindTuningSession(Target))
	{
		return EACFCameraTuningResult::Ok; // 既に調整中: 今の値を保つ
	}
	// 深いコピー: DuplicateObject は Instanced のノードのサブオブジェクトも複製する（Outer はコピー）ので、Asset と共有するノードは無い。
	// 一時的なもので、この Director が持つ: 保存されず、プレイヤーと一緒に・セッションが終わると消える。
	const FName Name = MakeUniqueObjectName(this, UACFCameraPreset::StaticClass(), *FString::Printf(TEXT("%s_Tuning"), *Original->GetName()));
	UACFCameraPreset* Copy = DuplicateObject<UACFCameraPreset>(Original, this, Name);
	Copy->SetFlags(RF_Transient);
	for (UACFCameraNode* Node : Copy->Nodes)
	{
		if (Node)
		{
			Node->SetFlags(RF_Transient);
		}
	}
	const bool bStateKept = Entry->Rig.RebindPreset(Copy);
	FACFCameraTuningSession& Session = TuningSessions.AddDefaulted_GetRef();
	Session.Handle = Target;
	Session.Original = Original;
	Session.Copy = Copy;
	Session.World = EffectsWorld; // 最後の評価の World（そうでなければ最初の更新で設定する）
	UE_LOG(LogActionCamera, Log, TEXT("ACF tuning started: request %s, preset %s (copy %s, rig state %s)."), *Target.ToString(), *Original->GetName(),
		*Copy->GetName(), bStateKept ? TEXT("kept") : TEXT("partly re-created"));
	return EACFCameraTuningResult::Ok;
}

EACFCameraTuningResult UACFCameraDirector::StopTuning(FACFCameraRequestHandle Handle)
{
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	const int32 Index = Target.IsValid() ? TuningSessions.IndexOfByPredicate([Target](const FACFCameraTuningSession& S) { return S.Handle == Target; }) : INDEX_NONE;
	if (Index == INDEX_NONE)
	{
		return EACFCameraTuningResult::NotTuning;
	}
	if (FACFCameraRequestEntry* Entry = FindLiveEntry(Target))
	{
		Entry->Rig.RebindPreset(TuningSessions[Index].Original); // Asset に戻す。Rig の状態は保つ
	}
	UE_LOG(LogActionCamera, Log, TEXT("ACF tuning stopped: request %s (%d value(s) discarded)."), *Target.ToString(),
		TuningSessions[Index].Original && TuningSessions[Index].Copy ? ACFCameraTuning::CountChanged(*TuningSessions[Index].Original, *TuningSessions[Index].Copy) : 0);
	TuningSessions.RemoveAt(Index); // コピーはもう参照されない（GC される）
	return EACFCameraTuningResult::Ok;
}

void UACFCameraDirector::StopAllTuning()
{
	while (TuningSessions.Num() > 0)
	{
		StopTuning(TuningSessions.Last().Handle);
	}
}

void UACFCameraDirector::UpdateTuningSessions(const UWorld* World)
{
	for (int32 Index = TuningSessions.Num() - 1; Index >= 0; --Index)
	{
		FACFCameraTuningSession& Session = TuningSessions[Index];
		if (!FindLiveEntry(Session.Handle))
		{
			TuningSessions.RemoveAt(Index); // 要求が終わった（Blend Out も終わった）: コピーも一緒に消える
			continue;
		}
		if (Session.World.IsExplicitlyNull())
		{
			Session.World = World; // 最初の評価の前に始めた
		}
		else if (Session.World.IsStale() || Session.World.Get() != World) // 破棄された World は null として読めるので、古いものは変わったとして数える
		{
			UE_LOG(LogActionCamera, Log, TEXT("ACF tuning of request %s ended: the World changed."), *Session.Handle.ToString());
			StopTuning(Session.Handle);
		}
	}
}

EACFCameraTuningResult UACFCameraDirector::GetTuningValue(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter, int32 NodeIndex, FACFCameraTuningValue& Out)
{
	Out = FACFCameraTuningValue();
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	FACFCameraRequestEntry* Entry = FindLiveEntry(Target);
	const UACFCameraPreset* Current = Entry ? Entry->Rig.GetPreset() : nullptr;
	if (!Current)
	{
		return EACFCameraTuningResult::NoRequest;
	}
	if (!ACFTuningImpl::IsKnown(Parameter))
	{
		return EACFCameraTuningResult::InvalidParameter;
	}
	const int32 Index = ACFCameraTuning::FindNode(*Current, Parameter, NodeIndex);
	if (Index == INDEX_NONE)
	{
		return EACFCameraTuningResult::NoNode;
	}
	ACFCameraTuning::Read(*Current->Nodes[Index], Parameter, Out);
	Out.NodeIndex = Index;
	Out.OriginalValue = Out.Value;
	const FACFCameraTuningSession* Session = FindTuningSession(Target);
	FACFCameraTuningValue Asset;
	if (Session && Session->Original && Session->Original->Nodes.IsValidIndex(Index) && Session->Original->Nodes[Index]
		&& ACFCameraTuning::Read(*Session->Original->Nodes[Index], Parameter, Asset))
	{
		Out.OriginalValue = Asset.Value;
	}
	return EACFCameraTuningResult::Ok;
}

EACFCameraTuningResult UACFCameraDirector::SetTuningValue(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter, const FVector& Value, int32 NodeIndex)
{
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	if (!FindLiveEntry(Target))
	{
		return EACFCameraTuningResult::NoRequest;
	}
	FACFCameraTuningSession* Session = FindTuningSession(Target);
	if (!Session || !Session->Copy)
	{
		return EACFCameraTuningResult::NotTuning;
	}
	if (!ACFTuningImpl::IsKnown(Parameter))
	{
		return EACFCameraTuningResult::InvalidParameter;
	}
	const int32 Index = ACFCameraTuning::FindNode(*Session->Copy, Parameter, NodeIndex);
	if (Index == INDEX_NONE)
	{
		return EACFCameraTuningResult::NoNode;
	}
	// 無効な入力はここで拒否する（何も変わらない）ので、カメラの健全性の確認はそれを見ることはない。
	return ACFCameraTuning::Write(*Session->Copy->Nodes[Index], Parameter, Value);
}

EACFCameraTuningResult UACFCameraDirector::ResetTuningValue(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter, int32 NodeIndex)
{
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	if (!FindLiveEntry(Target))
	{
		return EACFCameraTuningResult::NoRequest;
	}
	FACFCameraTuningSession* Session = FindTuningSession(Target);
	if (!Session || !Session->Copy || !Session->Original)
	{
		return EACFCameraTuningResult::NotTuning;
	}
	if (!ACFTuningImpl::IsKnown(Parameter))
	{
		return EACFCameraTuningResult::InvalidParameter;
	}
	const int32 Index = ACFCameraTuning::FindNode(*Session->Copy, Parameter, NodeIndex);
	FACFCameraTuningValue Asset;
	if (Index == INDEX_NONE || !Session->Original->Nodes.IsValidIndex(Index) || !Session->Original->Nodes[Index]
		|| !ACFCameraTuning::Read(*Session->Original->Nodes[Index], Parameter, Asset))
	{
		return EACFCameraTuningResult::NoNode;
	}
	return ACFCameraTuning::Write(*Session->Copy->Nodes[Index], Parameter, Asset.Value);
}

EACFCameraTuningResult UACFCameraDirector::ResetAllTuningValues(FACFCameraRequestHandle Handle)
{
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	if (!FindLiveEntry(Target))
	{
		return EACFCameraTuningResult::NoRequest;
	}
	FACFCameraTuningSession* Session = FindTuningSession(Target);
	if (!Session || !Session->Copy || !Session->Original)
	{
		return EACFCameraTuningResult::NotTuning;
	}
	for (int32 Index = 0; Index < Session->Original->Nodes.Num() && Index < Session->Copy->Nodes.Num(); ++Index)
	{
		const UACFCameraNode* From = Session->Original->Nodes[Index];
		UACFCameraNode* To = Session->Copy->Nodes[Index];
		for (const EACFCameraTuningParameter Parameter : ACFTuningImpl::AllParameters)
		{
			FACFCameraTuningValue Asset;
			if (From && To && ACFCameraTuning::Read(*From, Parameter, Asset))
			{
				ACFCameraTuning::Write(*To, Parameter, Asset.Value);
			}
		}
	}
	return EACFCameraTuningResult::Ok;
}

FACFCameraTuningStatus UACFCameraDirector::GetTuningStatus(FACFCameraRequestHandle Handle)
{
	FACFCameraTuningStatus Status;
	Status.NumTunedRequests = TuningSessions.Num();
	const FACFCameraRequestHandle Target = ResolveTuningHandle(Handle);
	FACFCameraRequestEntry* Entry = FindLiveEntry(Target);
	if (!Entry)
	{
		return Status;
	}
	Status.Handle = Target;
	const FACFCameraTuningSession* Session = FindTuningSession(Target);
	Status.bTuning = Session != nullptr;
	const UACFCameraPreset* Asset = Session ? Session->Original.Get() : Entry->Rig.GetPreset();
	Status.OriginalPreset = Asset ? Asset->GetFName() : NAME_None;
	Status.NumChangedValues = Session && Session->Original && Session->Copy ? ACFCameraTuning::CountChanged(*Session->Original, *Session->Copy) : 0;
	return Status;
}

#else // ACF_WITH_RUNTIME_TUNING

FACFCameraTuningSession* UACFCameraDirector::FindTuningSession(FACFCameraRequestHandle) { return nullptr; }
EACFCameraTuningResult UACFCameraDirector::StartTuning(FACFCameraRequestHandle) { return EACFCameraTuningResult::NotAvailable; }
EACFCameraTuningResult UACFCameraDirector::StopTuning(FACFCameraRequestHandle) { return EACFCameraTuningResult::NotAvailable; }
void UACFCameraDirector::StopAllTuning() {}
void UACFCameraDirector::UpdateTuningSessions(const UWorld*) {}
EACFCameraTuningResult UACFCameraDirector::GetTuningValue(FACFCameraRequestHandle, EACFCameraTuningParameter, int32, FACFCameraTuningValue& Out) { Out = FACFCameraTuningValue(); return EACFCameraTuningResult::NotAvailable; }
EACFCameraTuningResult UACFCameraDirector::SetTuningValue(FACFCameraRequestHandle, EACFCameraTuningParameter, const FVector&, int32) { return EACFCameraTuningResult::NotAvailable; }
EACFCameraTuningResult UACFCameraDirector::ResetTuningValue(FACFCameraRequestHandle, EACFCameraTuningParameter, int32) { return EACFCameraTuningResult::NotAvailable; }
EACFCameraTuningResult UACFCameraDirector::ResetAllTuningValues(FACFCameraRequestHandle) { return EACFCameraTuningResult::NotAvailable; }
FACFCameraTuningStatus UACFCameraDirector::GetTuningStatus(FACFCameraRequestHandle) { return FACFCameraTuningStatus(); }

#endif // ACF_WITH_RUNTIME_TUNING

const UACFCameraPreset* UACFCameraDirector::GetRequestPreset(FACFCameraRequestHandle Handle)
{
	const FACFCameraRequestEntry* Entry = FindLiveEntry(ResolveTuningHandle(Handle));
	return Entry ? Entry->Rig.GetPreset() : nullptr;
}

// -------------------------------------------------------------------------------------------------
// ツール（Editor の調整パネル）のための読み取り専用の情報。全てのビルドで使える（状態は変えない）。

void ACFCameraTuning::GetValueRange(EACFCameraTuningParameter Parameter, double& OutMin, double& OutMax)
{
	const double Infinity = std::numeric_limits<double>::infinity();
	switch (Parameter)
	{
	case EACFCameraTuningParameter::FollowDamping: OutMin = 0.0; OutMax = Infinity; break;
	case EACFCameraTuningParameter::FieldOfView: OutMin = 0.0; OutMax = 180.0; break; // 両端を含まない（IsValidFov）
	case EACFCameraTuningParameter::CollisionRadius: OutMin = 0.0; OutMax = Infinity; break;
	default:
		if (const ACFTuningImpl::FAssistScalar* Row = ACFTuningImpl::FindAssistScalar(Parameter))
		{
			OutMin = Row->Min;
			OutMax = Row->Max;
		}
		else
		{
			OutMin = -Infinity;
			OutMax = Infinity;
		}
		break;
	}
}

bool ACFCameraTuning::IsScalar(EACFCameraTuningParameter Parameter)
{
	return Parameter == EACFCameraTuningParameter::FieldOfView || Parameter == EACFCameraTuningParameter::CollisionRadius
		|| ACFTuningImpl::FindAssistScalar(Parameter) != nullptr;
}

FString ACFCameraTuning::GetParameterName(EACFCameraTuningParameter Parameter)
{
	switch (Parameter)
	{
	case EACFCameraTuningParameter::FollowDamping: return TEXT("Follow Damping");
	case EACFCameraTuningParameter::FieldOfView: return TEXT("Field Of View");
	case EACFCameraTuningParameter::CameraOffset: return TEXT("Camera Offset");
	case EACFCameraTuningParameter::CollisionRadius: return TEXT("Collision Radius");
	default:
		if (const ACFTuningImpl::FAssistScalar* Row = ACFTuningImpl::FindAssistScalar(Parameter))
		{
			return Row->DisplayName;
		}
		return TEXT("?");
	}
}

void ACFCameraTuning::GetNodes(const UACFCameraPreset& Preset, TArray<FACFCameraTuningNodeInfo>& Out)
{
	Out.Reset();
	for (int32 Index = 0; Index < Preset.Nodes.Num(); ++Index)
	{
		const UACFCameraNode* Node = Preset.Nodes[Index];
		if (!Node)
		{
			continue;
		}
		FACFCameraTuningNodeInfo& Info = Out.AddDefaulted_GetRef();
		Info.NodeIndex = Index;
		Info.NodeClass = Node->GetClass()->GetFName();
		Info.Stage = Node->GetStage();
		Info.bEnabled = Node->bEnabled;
		for (const EACFCameraTuningParameter Parameter : ACFTuningImpl::AllParameters)
		{
			if (HasParameter(*Node, Parameter))
			{
				Info.Parameters.Add(Parameter);
			}
		}
	}
}

FString ACFCameraTuning::GetUnavailableReason(const UACFCameraPreset& Preset, EACFCameraTuningParameter Parameter)
{
	if (!ACFTuningImpl::IsKnown(Parameter))
	{
		return TEXT("Unknown parameter.");
	}
	if (FindNode(Preset, Parameter, INDEX_NONE) != INDEX_NONE)
	{
		return FString();
	}
	switch (Parameter)
	{
	case EACFCameraTuningParameter::FollowDamping:
		return TEXT("No Follow / Orbital Follow / Lock-On node in the preset.");
	case EACFCameraTuningParameter::FieldOfView:
		for (int32 Index = 0; Index < Preset.Nodes.Num(); ++Index)
		{
			const UACFCameraNode* Node = Preset.Nodes[Index];
			if (Node && (Node->IsA<UACFCameraNode_FixedPose>() || Node->IsA<UACFCameraNode_ShotAnchor>()))
			{
				return FString::Printf(TEXT("%s (node %d): Override Field Of View is off, so the node does not set the FOV."), *Node->GetClass()->GetName(), Index);
			}
		}
		return TEXT("No node sets the field of view: it comes from the UE camera (the view target's Camera Component or the PCM Default FOV), "
			"changed only by Lock-On (Adjust Field Of View), Combat, Group Framing and effects. Add a Fixed Pose with only Override Field Of View on, first in the node list, to tune it (README 25).");
	case EACFCameraTuningParameter::CameraOffset:
		return TEXT("No Follow / Orbital Follow / Lock-On / Shot Anchor node in the preset.");
	case EACFCameraTuningParameter::CollisionRadius:
		return TEXT("No Collision node in the preset.");
	default:
		if (const ACFTuningImpl::FAssistScalar* Row = ACFTuningImpl::FindAssistScalar(Parameter))
		{
			return Row->bAssistanceOnly ? TEXT("No Orbital Follow with Enable Movement Assistance in the preset (README 29).")
				: TEXT("No Orbital Follow with Recenter When Idle or Enable Movement Assistance in the preset.");
		}
		return FString();
	}
}

void UACFCameraDirector::GetRequestInfos(TArray<FACFCameraRequestInfo>& Out)
{
	Out.Reset();
	for (const FACFCameraRequestEntry& Entry : Requests)
	{
		FACFCameraRequestInfo& Info = Out.AddDefaulted_GetRef();
		Info.Handle = Entry.Handle;
		const FACFCameraTuningSession* Session = FindTuningSession(Entry.Handle);
		const UACFCameraPreset* Asset = Session ? Session->Original.Get() : Entry.Rig.GetPreset();
		Info.Preset = Asset ? Asset->GetFName() : NAME_None;
		Info.PresetPath = FSoftObjectPath(Asset);
		Info.FollowTarget = ACFTuningImpl::DescribeTarget(Entry.Params.FollowTarget);
		Info.LookAtTarget = ACFTuningImpl::DescribeTarget(Entry.Params.LookAtTarget);
		Info.DebugName = Entry.Params.DebugName;
		Info.Priority = Entry.Params.Priority;
		Info.bActive = Entry.Handle == ActiveHandle;
		Info.bTuning = Session != nullptr;
	}
}

EACFCameraTuningResult UACFCameraDirector::GetRequestNodes(FACFCameraRequestHandle Handle, TArray<FACFCameraTuningNodeInfo>& Out)
{
	Out.Reset();
	const UACFCameraPreset* Preset = GetRequestPreset(Handle);
	if (!Preset)
	{
		return EACFCameraTuningResult::NoRequest;
	}
	ACFCameraTuning::GetNodes(*Preset, Out);
	return EACFCameraTuningResult::Ok;
}

FString UACFCameraDirector::GetTuningUnavailableReason(FACFCameraRequestHandle Handle, EACFCameraTuningParameter Parameter)
{
	const UACFCameraPreset* Preset = GetRequestPreset(Handle);
	return Preset ? ACFCameraTuning::GetUnavailableReason(*Preset, Parameter) : FString(TEXT("The request does not exist (any more)."));
}
