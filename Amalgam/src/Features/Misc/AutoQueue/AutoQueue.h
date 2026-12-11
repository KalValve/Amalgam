#pragma once
#include "../../../SDK/SDK.h"

class CAutoQueue
{
private:
	int m_iPendingKickVoteID = -1;
	bool m_bLocalKickVoteActive = false;
	bool m_bKickVotePassed = false;
	bool m_bPendingKickRequeue = false;
	bool m_bPendingAbandonRequeue = false;
	bool m_bWasInGame = false;
	bool m_bAbandonRequested = false;
	bool m_bQueuedByRequeueIf = false;
	bool m_bQueuedOnce = false;
	float m_flDisconnectTime = -1.0f;
	float m_flNextQueueAttempt = 0.0f;
	float m_flLastQueueTime = 0.0f;

public:
	void Run();
	void OnKickVoteStart(int iVoteID, int iTarget);
	void OnVoteEnd(int iVoteID, bool bPassed);
};

ADD_FEATURE(CAutoQueue, AutoQueue);
