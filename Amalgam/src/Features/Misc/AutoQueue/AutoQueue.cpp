#include "AutoQueue.h"
#include "../../Players/PlayerUtils.h"
#ifdef TEXTMODE
#include "../NamedPipe/NamedPipe.h"
#endif

void CAutoQueue::OnKickVoteStart(const int iVoteID, const int iTarget)
{
	if (!Vars::Misc::Queueing::RQif.Value || !Vars::Misc::Queueing::RQkick.Value || !I::EngineClient)
		return;

	m_iPendingKickVoteID = -1;
	m_bLocalKickVoteActive = false;
	m_bKickVotePassed = false;
	if (iTarget == I::EngineClient->GetLocalPlayer())
	{
		m_iPendingKickVoteID = iVoteID;
		m_bLocalKickVoteActive = true;
	}
}

void CAutoQueue::OnVoteEnd(const int iVoteID, const bool bPassed)
{
	if (iVoteID != m_iPendingKickVoteID)
		return;

	m_bKickVotePassed = bPassed;
	m_iPendingKickVoteID = -1;
	m_bLocalKickVoteActive = false;
	if (bPassed)
		m_bPendingKickRequeue = true;
}

void CAutoQueue::Run()
{
	if (!I::EngineClient || !I::GlobalVars || !I::TFPartyClient)
		return;

	const bool bAutoCasualQueue = Vars::Misc::Queueing::AutoCasualQueue.Value;
	const bool bRequeueIfEnabled = Vars::Misc::Queueing::RQif.Value;
	const bool bRequeueIfKicked = Vars::Misc::Queueing::RQkick.Value;
	const bool bInGame = I::EngineClient->IsInGame();
	const bool bIsConnected = I::EngineClient->IsConnected();
	const bool bIsLoadingMap = I::EngineClient->IsDrawingLoadingImage();
	const bool bRQLTM = Vars::Misc::Queueing::RQLTM.Value;
	const float flCurrentTime = I::GlobalVars->realtime;

	if (!bAutoCasualQueue && !bRequeueIfEnabled)
	{
		m_iPendingKickVoteID = -1;
		m_bLocalKickVoteActive = false;
		m_bKickVotePassed = false;
		m_bPendingKickRequeue = false;
		m_bPendingAbandonRequeue = false;
		m_bWasInGame = bInGame;
		m_bAbandonRequested = false;
		m_bQueuedByRequeueIf = false;
		m_bQueuedOnce = false;
		m_flDisconnectTime = -1.0f;
		m_flNextQueueAttempt = 0.0f;
		m_flLastQueueTime = 0.0f;
		return;
	}

	if (!bRequeueIfEnabled || !bRequeueIfKicked)
	{
		m_iPendingKickVoteID = -1;
		m_bLocalKickVoteActive = false;
		m_bKickVotePassed = false;
		m_bPendingKickRequeue = false;
	}
	if (!bRequeueIfEnabled)
	{
		m_bPendingAbandonRequeue = false;
		m_bQueuedByRequeueIf = false;
	}

	// A passed kick vote only schedules a requeue when its target was the local
	// player. Ordinary disconnects and manual leaves do not trigger this path.
	if (m_bKickVotePassed && bRequeueIfEnabled && bRequeueIfKicked)
	{
		m_bPendingKickRequeue = true;
		m_bKickVotePassed = false;
		m_flLastQueueTime = 0.0f;
		m_bQueuedOnce = false;
	}

	if (m_bWasInGame && !bInGame)
	{
		// If the server drops us before VotePass reaches the client, the active
		// local kick vote plus this disconnect is sufficient evidence to requeue.
		if (m_bLocalKickVoteActive && bRequeueIfEnabled && bRequeueIfKicked)
			m_bPendingKickRequeue = true;
		m_bLocalKickVoteActive = false;
		m_iPendingKickVoteID = -1;
		m_bWasInGame = false;
		m_flDisconnectTime = flCurrentTime;
		m_bAbandonRequested = false;
	}
	else if (bInGame && !bIsLoadingMap)
	{
		m_bWasInGame = true;
		m_flDisconnectTime = -1.0f;
	}

	// The recorded crashes occurred in AutoQueue while the game was active,
	// inside the client matchmaking path. Do not call TFPartyClient or abandon
	// the match from CL_Move while attached to a server. Pending kick requeues
	// are still processed after disconnect below.
	if (bInGame && bRequeueIfEnabled)
		return;

	// Wait out connection teardown, but do not use the potentially stale
	// ClientState NetChannel pointer as a connection test.
	if (!bInGame && bIsConnected)
	{
		if (m_flDisconnectTime < 0.0f)
			m_flDisconnectTime = flCurrentTime;
		return;
	}
	if (!bInGame && m_flDisconnectTime >= 0.0f)
	{
		if (flCurrentTime - m_flDisconnectTime < 2.0f)
			return;
		m_flDisconnectTime = -1.0f;
	}

	bool bRequeueConditionMet = false;
	if (bInGame && !bIsLoadingMap && bRequeueIfEnabled)
	{
		if (auto pResource = H::Entities.GetResource())
		{
			int nPlayerCount = 0;
			for (int i = 1; i <= I::EngineClient->GetMaxClients(); i++)
			{
				if (!pResource->m_bValid(i) || !pResource->m_bConnected(i) || pResource->m_iUserID(i) == -1 || pResource->IsFakePlayer(i))
					continue;

				bool bShouldCount = true;
				const uint32_t uAccountID = pResource->m_iAccountID(i);
				if (Vars::Misc::Queueing::RQIgnoreFriends.Value)
				{
#ifdef TEXTMODE
					if (uAccountID && F::NamedPipe.IsLocalBot(uAccountID))
						bShouldCount = false;
#endif
					if (bShouldCount && (H::Entities.IsFriend(uAccountID) || H::Entities.InParty(uAccountID) ||
						F::PlayerUtils.HasTag(uAccountID, F::PlayerUtils.TagToIndex(FRIEND_TAG)) ||
						F::PlayerUtils.HasTag(uAccountID, F::PlayerUtils.TagToIndex(IGNORED_TAG)) ||
						F::PlayerUtils.HasTag(uAccountID, F::PlayerUtils.TagToIndex(PARTY_TAG))))
						bShouldCount = false;
				}

				if (bShouldCount)
					nPlayerCount++;
			}

			const int nPlayersLT = Vars::Misc::Queueing::RQplt.Value;
			const int nPlayersGT = Vars::Misc::Queueing::RQpgt.Value;
			bRequeueConditionMet = (nPlayersLT > 0 && nPlayerCount < nPlayersLT) ||
				(nPlayersGT > 0 && nPlayerCount > nPlayersGT);
		}
	}

	if (bInGame && !bIsLoadingMap && bRequeueIfEnabled)
	{
		const bool bIsQueued = I::TFPartyClient->BInQueueForMatchGroup(k_eTFMatchGroup_Casual_Default);
		if (bIsQueued)
		{
			if (m_bQueuedByRequeueIf && !bRequeueConditionMet)
			{
				I::TFPartyClient->CancelMatchQueueRequest(k_eTFMatchGroup_Casual_Default);
				m_bQueuedByRequeueIf = false;
				m_flNextQueueAttempt = flCurrentTime + 2.0f;
			}
			else
				return;
		}

		if (bRequeueConditionMet)
		{
			if (Vars::Misc::Queueing::RQnoAbandon.Value)
			{
				if (flCurrentTime >= m_flNextQueueAttempt)
				{
					I::TFPartyClient->RequestQueueForMatch(k_eTFMatchGroup_Casual_Default);
					m_bQueuedByRequeueIf = true;
					m_flNextQueueAttempt = flCurrentTime + 2.0f;
				}
				return;
			}

			if (!m_bAbandonRequested && I::TFGCClientSystem)
			{
				m_bAbandonRequested = true;
				m_bPendingAbandonRequeue = true;
				I::TFGCClientSystem->AbandonCurrentMatch();
			}
			return;
		}
	}

	const bool bStillAttachedToServer = bInGame || bIsConnected;
	const bool bShouldQueueForKick = m_bPendingKickRequeue && !bStillAttachedToServer && !bIsLoadingMap;
	const bool bShouldQueueAfterAbandon = m_bPendingAbandonRequeue && !bStillAttachedToServer && !bIsLoadingMap;
	const float flQueueDelay = Vars::Misc::Queueing::QueueDelay.Value == 0.0f
		? 20.0f : Vars::Misc::Queueing::QueueDelay.Value * 60.0f;
	bool bShouldAutoQueue = bAutoCasualQueue &&
		!(bRQLTM && (bInGame || bIsLoadingMap)) &&
		(!m_bQueuedOnce || flCurrentTime - m_flLastQueueTime >= flQueueDelay);
	if (!bIsConnected && !bIsLoadingMap)
		bShouldAutoQueue = bAutoCasualQueue && !(bRQLTM && bInGame);

	if (bInGame || bIsConnected)
		return;
	if (!bShouldAutoQueue && !bShouldQueueForKick && !bShouldQueueAfterAbandon)
		return;
	if (flCurrentTime < m_flNextQueueAttempt)
		return;

	if (I::TFPartyClient->BInQueueForMatchGroup(k_eTFMatchGroup_Casual_Default))
	{
		m_bPendingKickRequeue = false;
		m_bPendingAbandonRequeue = false;
		m_bQueuedOnce = true;
		m_bQueuedByRequeueIf = false;
		return;
	}

	if (!I::TFPartyClient->AnySelected())
		I::TFPartyClient->LoadSavedCasualCriteria();
	I::TFPartyClient->RequestQueueForMatch(k_eTFMatchGroup_Casual_Default);
	m_flLastQueueTime = flCurrentTime;
	m_flNextQueueAttempt = flCurrentTime + 2.0f;
	m_bQueuedOnce = true;
	// Keep kick/abandon reasons pending until BInQueueForMatchGroup observes
	// the request, so a transiently rejected request can be retried.
}
