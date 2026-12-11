class NwkPlaneMovementComponentClass: ScriptGameComponentClass {}
class NwkPlaneMovementComponent : ScriptGameComponent
{
	protected IEntity m_Owner;
	protected RplComponent m_RplComponent;
	
	// interpolation
	[Attribute(defvalue: "1")]
	protected bool m_bInterpolate;
	
	protected vector prevState[4];
	protected vector prevVelocity;
	protected vector prevAngularVelocity;
	protected float prevStateTime;
	
	protected vector curState[4];
	protected vector curVelocity;
	protected vector curAngularVelocity;
	protected float curStateTime;
	protected bool m_bNoRemoteState;	// simulated here until now: the next remote update starts the interpolation afresh
	
	override void OnPostInit(IEntity owner)
	{
		m_Owner = owner;
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		
		m_Owner.GetTransform(prevState);
		m_Owner.GetTransform(curState);
		prevStateTime = System.GetTickCount();
		curStateTime = System.GetTickCount();
		
		SetEventMask(owner, EntityEvent.POSTFRAME);
		// where the scheduler placed the node: kept from here, so a move before the first frame is still reported
		m_vNodePos = owner.GetOrigin();
		if (Replication.IsServer() && m_RplComponent && GetGame().GetCallqueue())
			GetGame().GetCallqueue().CallLater(KeepAboardStreamed, 1000, true);
	}
	
	//------------------------------------------------------------------------------------------------
	// Players aboard keep the aircraft: streamed by distance, a fast aircraft flown by the server (AI, autopilot)
	// dropped out of a seated player's streaming within seconds, seat and all, leaving them falling on their machine
	// while the server still had them aboard. Server: every player seated aboard has the aircraft always sent to their
	// connection; one who leaves gets the normal streaming back.
	protected ref array<int> m_aStreamedTo = {};
	
	protected void KeepAboardStreamed()
	{
		if (!m_Owner || !m_RplComponent)
			return;
		// by player, not by seat list: a seat on a child part counts however its compartments are registered
		array<int> aboard = {};
		PlayerManager players = GetGame().GetPlayerManager();
		if (players)
		{
			array<int> ids = {};
			players.GetPlayers(ids);
			foreach (int pid : ids)
			{
				ChimeraCharacter who = ChimeraCharacter.Cast(players.GetPlayerControlledEntity(pid));
				if (!who || !who.GetCompartmentAccessComponent())
					continue;
				BaseCompartmentSlot seat = who.GetCompartmentAccessComponent().GetCompartment();
				if (seat && seat.GetOwner() && seat.GetOwner().GetRootParent() == m_Owner)
					aboard.Insert(pid);
			}
		}
		foreach (int id : aboard)
		{
			if (m_aStreamedTo.Contains(id))
				continue;
			PlayerController pc = players.GetPlayerController(id);
			if (!pc)
				continue;
			m_RplComponent.EnableStreamingConNode(pc.GetRplIdentity(), false);
			m_aStreamedTo.Insert(id);
		}
		for (int i = m_aStreamedTo.Count() - 1; i >= 0; i--)
		{
			int id = m_aStreamedTo[i];
			if (aboard.Contains(id))
				continue;
			PlayerController pc = players.GetPlayerController(id);
			if (pc)
				m_RplComponent.EnableStreamingConNode(pc.GetRplIdentity(), true);
			m_aStreamedTo.Remove(i);
		}
	}
	
	override protected void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(KeepAboardStreamed);
		PlayerManager players;
		if (GetGame())
			players = GetGame().GetPlayerManager();
		if (players && m_RplComponent)
		{
			foreach (int id : m_aStreamedTo)
			{
				PlayerController pc = players.GetPlayerController(id);
				if (pc)
					m_RplComponent.EnableStreamingConNode(pc.GetRplIdentity(), true);
			}
		}
		m_aStreamedTo.Clear();
		super.OnDelete(owner);
	}
	
	override event protected bool OnTicksOnRemoteProxy() { return true; };
	
	private float m_fLastSendTime = -float.MAX;
	private float m_fUpdateDelay = 50;
	private float m_fRestDelay = 2000;		// ms between updates while at rest
	private int m_iRestSends;				// updates sent since it came to rest
	static const int REST_FINAL_SENDS = 3;	// the resting state is sent this many times at the normal rate

	//! Not moving: no physics, asleep, or slower than about 0.1 m/s and 0.6 deg/s
	protected bool IsResting(Physics physics)
	{
		if (!physics || !physics.IsActive())
			return true;
		return physics.GetVelocity().LengthSq() < 0.01 && physics.GetAngularVelocity().LengthSq() < 0.0001;
	}
	//------------------------------------------------------------------------------------------------
	// Server: the replication scheduler streams an entity to the players near its node, and moves the node only for
	// the engine's own movement components. This one is a script component, so without telling the scheduler the node
	// stayed where the aircraft spawned: players on the ground never got an aircraft flying past them.
	protected vector m_vNodePos;			// where the scheduler has the node (set in OnPostInit)
	static const float NODE_STEP = 20;	// metres the aircraft moves before its node is moved

	protected void MoveStreamingNode(IEntity owner)
	{
		vector pos = owner.GetOrigin();
		if (vector.DistanceSq(pos, m_vNodePos) < NODE_STEP * NODE_STEP)
			return;
		m_RplComponent.ForceNodeMovement(m_vNodePos);
		m_vNodePos = pos;
	}

	override event protected void EOnPostFrame(IEntity owner, float timeSlice)
	{
		super.EOnPostFrame(owner, timeSlice);
		auto physics = owner.GetPhysics();
		if (!physics)
			return;
		// riding on something (a pallet in a cargo slot): the parent carries it, so nothing is streamed or replayed,
		// and the first update after it is let go starts the interpolation afresh
		if (owner.GetParent())
		{
			m_bNoRemoteState = true;
			curStateTime = prevStateTime;
			return;
		}

		if (Replication.IsServer())
			MoveStreamingNode(owner);

		float curTime = System.GetTickCount();
		if (m_RplComponent.IsOwner())
		{
			// a parked or stopped aircraft does not stream its position: after it comes to rest it sends the final
			// state a few times, then only a slow heartbeat (lost packets, players who join later)
			// no stored remote states while it simulates here: if ownership moves away, nothing stale is replayed
			// before the new owner's first update
			prevStateTime = curStateTime;
			m_bNoRemoteState = true;
			float delay = m_fUpdateDelay;
			bool resting = IsResting(physics);
			if (resting)
			{
				if (m_iRestSends >= REST_FINAL_SENDS)
					delay = m_fRestDelay;
			}
			else
				m_iRestSends = 0;
			float dtSend = curTime - m_fLastSendTime;
			if (dtSend > delay)
			{
				if (resting)
					m_iRestSends++;
				vector mat[4];
				owner.GetTransform(mat);
				// the server, when it simulates the aircraft (AI, autopilot, empty), broadcasts directly instead of
				// sending an RPC to itself; a client owner sends to the server, which applies it and broadcasts
				if (Replication.IsServer())
					Rpc(Rpc_Broadcast_ReceiveNewStates, mat, physics.GetVelocity(), physics.GetAngularVelocity());
				else
					Rpc(Rpc_Server_ReceiveNewStates, mat, physics.GetVelocity(), physics.GetAngularVelocity());
				m_fLastSendTime = curTime;
			}
		} else {
			if (curStateTime != prevStateTime)
			{
				float percentReplay = (curTime - curStateTime) / m_fUpdateDelay;
				percentReplay = Math.Clamp(percentReplay, 0, 1);
				vector ds = curState[3] - prevState[3];
				vector dv = curVelocity - prevVelocity;
				vector dw = curAngularVelocity - prevAngularVelocity;
				
				vector prevRot[3], curRot[3], outRot[3];
				prevRot[0] = prevState[0];
				prevRot[1] = prevState[1];
				prevRot[2] = prevState[2];
				
				curRot[0] = curState[0];
				curRot[1] = curState[1];
				curRot[2] = curState[2];
				
				float q1[4], q2[4], qout[4];
				Math3D.MatrixToQuat(prevRot, q1);
				Math3D.MatrixToQuat(curRot, q2);
				Math3D.QuatLerp(qout, q1, q2, percentReplay);
				Math3D.QuatToMatrix(qout, outRot);
				
				vector interpolatedMat[4]; 
				Math3D.MatrixIdentity4(interpolatedMat);
				interpolatedMat[0] = outRot[0];
				interpolatedMat[1] = outRot[1];
				interpolatedMat[2] = outRot[2];
				interpolatedMat[3] = prevState[3] + ds*percentReplay;
				
				m_Owner.SetTransform(interpolatedMat);
				physics.SetVelocity(prevVelocity + dv*percentReplay);
				physics.SetAngularVelocity(prevAngularVelocity + dw*percentReplay);
			}
		}
	}
	
	void UpdateStateInformation(vector mat[4], vector velocity, vector angularVelocity)
	{
		if (m_RplComponent.IsOwner())
			return;
		
		auto physics = GetOwner().GetPhysics();
		if (!physics || GetOwner().GetParent())
			return;

		physics.SetVelocity(velocity);
		physics.SetAngularVelocity(angularVelocity);
		
		if (!m_bInterpolate)
		{
			m_Owner.SetTransform(mat);
		} else {
			if (m_bNoRemoteState)
			{
				// first update since it stopped simulating here: start from it, not from an old stored state
				m_bNoRemoteState = false;
				prevState = mat;
				prevVelocity = velocity;
				prevAngularVelocity = angularVelocity;
				prevStateTime = System.GetTickCount() - 1;
			}
			else if (System.GetTickCount() != curStateTime)
			{
				prevState = curState;
				prevStateTime = curStateTime;
				prevVelocity = curVelocity;
				prevAngularVelocity = curAngularVelocity;
			}
				
			curState = mat;
			curStateTime = System.GetTickCount();
			curVelocity = velocity;
			curAngularVelocity = angularVelocity;
		}
	}
	
	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	void Rpc_Server_ReceiveNewStates(vector mat[4], vector velocity, vector angularVelocity)
	{
		UpdateStateInformation(mat, velocity, angularVelocity);
		Rpc(Rpc_Broadcast_ReceiveNewStates, mat, velocity, angularVelocity);
	}
	
	// not back to the owner, which sent it (and would discard it): one stream fewer per client-owned aircraft
	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast, RplCondition.NoOwner)]
	void Rpc_Broadcast_ReceiveNewStates(vector mat[4], vector velocity, vector angularVelocity)
	{
		UpdateStateInformation(mat, velocity, angularVelocity);
	}
}