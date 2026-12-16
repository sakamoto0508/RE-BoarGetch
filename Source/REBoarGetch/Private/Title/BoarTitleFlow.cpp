#include "Title/BoarTitleFlow.h"

bool FBoarTitleFlow::BeginIntro()
{
	if (State != EBoarTitleState::Loading)
		return false;

	State = EBoarTitleState::Intro;
	return true;
}

EBoarTitleConfirmResult FBoarTitleFlow::HandleConfirm()
{
	switch (State)
	{
	case EBoarTitleState::Intro:
		// スキップを受け付けた後のロゴ登場中に押しても、Lobbyへは進めない（同じ連打で遷移まで行かせない）。
		if (bSkipRequested || bBackgroundLoopRequested)
			return EBoarTitleConfirmResult::Ignored;

		bSkipRequested = true;
		return EBoarTitleConfirmResult::SkipIntro;

	case EBoarTitleState::WaitingForInput:
		// 状態を先に進めてから実行させ、遷移処理中の再入や連打で2回目の遷移を許可しない。
		State = EBoarTitleState::Transitioning;
		return EBoarTitleConfirmResult::StartTransition;

	default:
		return EBoarTitleConfirmResult::Ignored;
	}
}

bool FBoarTitleFlow::RequestLogo()
{
	if (bLogoRequested || State == EBoarTitleState::Loading || State == EBoarTitleState::Transitioning)
		return false;

	bLogoRequested = true;
	return true;
}

bool FBoarTitleFlow::RequestBackgroundLoop()
{
	if (bBackgroundLoopRequested || State != EBoarTitleState::Intro)
		return false;

	bBackgroundLoopRequested = true;
	return true;
}

bool FBoarTitleFlow::TryEnterWaitingForInput()
{
	if (State != EBoarTitleState::Intro || !bBackgroundLoopRequested || !bLogoEntranceFinished)
		return false;

	State = EBoarTitleState::WaitingForInput;
	return true;
}

void FBoarTitleFlow::CancelTransition()
{
	if (State == EBoarTitleState::Transitioning)
		State = EBoarTitleState::WaitingForInput;
}

bool FBoarTitleFlow::OpenOptions() { return Advance(EBoarTitleState::WaitingForInput, EBoarTitleState::Options); }
bool FBoarTitleFlow::CloseOptions() { return Advance(EBoarTitleState::Options, EBoarTitleState::WaitingForInput); }
bool FBoarTitleFlow::OpenResetConfirm() { return Advance(EBoarTitleState::Options, EBoarTitleState::ResetConfirm); }
bool FBoarTitleFlow::CancelResetConfirm() { return Advance(EBoarTitleState::ResetConfirm, EBoarTitleState::Options); }
bool FBoarTitleFlow::BeginReset() { return Advance(EBoarTitleState::ResetConfirm, EBoarTitleState::Resetting); }
bool FBoarTitleFlow::FinishReset() { return Advance(EBoarTitleState::Resetting, EBoarTitleState::ResetResult); }
bool FBoarTitleFlow::CloseResetResult() { return Advance(EBoarTitleState::ResetResult, EBoarTitleState::Options); }
bool FBoarTitleFlow::OpenControls() { return Advance(EBoarTitleState::Options, EBoarTitleState::Controls); }
bool FBoarTitleFlow::CloseControls() { return Advance(EBoarTitleState::Controls, EBoarTitleState::Options); }

bool FBoarTitleFlow::IsOptionsActive() const
{
	return State == EBoarTitleState::Options || State == EBoarTitleState::ResetConfirm
		|| State == EBoarTitleState::Resetting || State == EBoarTitleState::ResetResult || State == EBoarTitleState::Controls;
}

bool FBoarTitleFlow::Advance(EBoarTitleState From, EBoarTitleState To)
{
	if (State != From)
		return false;

	State = To;
	return true;
}
