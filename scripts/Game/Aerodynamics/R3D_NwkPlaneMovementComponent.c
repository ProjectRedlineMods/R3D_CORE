class R3D_NwkPlaneMovementComponentClass: ScriptGameComponentClass {}
class R3D_NwkPlaneMovementComponent : ScriptGameComponent
{
	protected IEntity m_Owner;
	protected RplComponent m_RplComponent;
	
	// Smoothing on the machines that do not simulate it (see EOnPostFrame)
	[Attribute(defvalue: "1", desc: "Smooth the movement between updates on the machines that do not simulate it; off: jump to each update")]
	protected bool m_bInterpolate;

	protected vector m_aRemote[4];			// the last update: transform, velocities, and the sender's time of it
	protected vector m_vRemoteVel;
	protected vector m_vRemoteAngVel;
	protected float m_fRemoteStamp;			// ms, the sender's world time
	protected float m_fClockOffset;			// ms, this machine's world time minus the sender's, less the travel time
	protected bool m_bHasRemote;			// false until the first update after it was simulated here or let go
	protected vector m_vShownOffset;		// where it is drawn minus where the updates put it: fades out
	protected float m_qShown[4];			// the rotation drawn: follows the updates' rotation
	protected float m_fShownTime;			// ms, this machine's world time it was last drawn
	protected vector m_vShownPos;			// where it was last drawn

	static const float EXTRAPOLATE_MAX = 1;	// s an update is carried forward on its velocity, waiting for the next (two lost ones at the slow rate)
	static const float OFFSET_FADE = 0.12;		// s for a correction to fade to about a third
	static const float ROTATION_FADE = 0.08;	// s for the drawn rotation to close about two thirds of the gap
	static const float SNAP_DISTANCE = 30;		// m off: jumped there instead (teleported, or no update for long)

	[Attribute(defvalue: "500", desc: "Fastest movement the server accepts from the client that simulates it, m/s: well above anything it can reach (see R3D_OwnerMoveCheck)", params: "10 2000")]
	protected float m_fMaxOwnerSpeed;

	[Attribute(defvalue: "0", desc: "The same from 15 s after the server let go of it, m/s: for something that starts at an aircraft's speed and slows down (a parachute). 0: no other limit", params: "0 2000")]
	protected float m_fMaxSettledSpeed;

	[Attribute(defvalue: "0", desc: "Has no engine (a parachute, a pallet): from 15 s after the server let go of it the server refuses movement that gains height or speed out of nothing. An aircraft is looked at this way by itself while its engines are off")]
	protected bool m_bNoEngine;

	static const float ENGINE_RUNDOWN = 45000;	// ms an engine switched off may still push
	static const float MAP_MARGIN = 15000;		// m outside the world's bounds an owner may go
	static const float MAX_HEIGHT = 25000;		// m
	static const float MAX_DEPTH = 30;			// m under the ground

	protected ADM_AirplaneControllerComponent m_Airplane;
	protected float m_fPoweredAt;				// ms, server's time an engine last ran

	override void OnPostInit(IEntity owner)
	{
		m_Owner = owner;
		if (Replication.IsServer())
		{
			m_Check = new R3D_OwnerMoveCheck();
			m_Check.m_fMaxSpeed = m_fMaxOwnerSpeed;
			m_Check.m_fSettledSpeed = m_fMaxSettledSpeed;
			m_Airplane = ADM_AirplaneControllerComponent.Cast(owner.FindComponent(ADM_AirplaneControllerComponent));
			m_fMadeAt = CheckTime();
			m_Check.Restart(owner.GetOrigin(), vector.Zero, m_fMadeAt);
		}
		m_RplComponent = RplComponent.Cast(owner.FindComponent(RplComponent));
		
		SetEventMask(owner, EntityEvent.POSTFRAME);
		// placed once a frame by R3D_AircraftPresentationSystem, after physics and before the cameras
		R3D_AircraftPresentationSystem presentation = R3D_AircraftPresentationSystem.Get(owner.GetWorld());
		if (presentation)
			presentation.RegisterMovement(this);
		// where the scheduler placed the node: kept from here, so a move before the first frame is still reported
		m_vNodePos = owner.GetOrigin();
		if (Replication.IsServer() && m_RplComponent && GetGame().GetCallqueue())
			GetGame().GetCallqueue().CallLater(KeepAboardStreamed, 1000, true);
	}
	
	//------------------------------------------------------------------------------------------------
	// Server, once a second: which players always get this aircraft, whatever the normal streaming says.
	// - Players aboard: streamed by distance, a fast aircraft flown by the server (AI, autopilot) dropped out of a seated
	//   player's streaming within seconds, seat and all, leaving them falling on their machine while the server still
	//   had them aboard.
	// - Players within m_fStreamRange: the normal streaming sends an entity only to players about 1.1 km from it, so an
	//   aircraft, seen in the sky from much farther, appeared out of nowhere and vanished again 1.1 km past.
	// A player who is neither gets the normal streaming back (past the range plus STREAM_RANGE_MARGIN, so one at the
	// edge does not flicker).
	// The engine counts EnableStreamingConNode(false) calls: each needs its own (true) to undo it, so it is called once
	// when a player is added and once when let go. (Set every second, a single (true) no longer let the aircraft go.)
	// The game master editor's own calls for the same entity come in pairs too, so the two do not undo each other.
	[Attribute(defvalue: "3000", desc: "Players within this many metres always get this entity sent to them (an aircraft is seen from far away; the normal streaming range is about 1.1 km). 0: normal streaming, except for players aboard", params: "0 10000")]
	protected float m_fStreamRange;

	static const float STREAM_RANGE_MARGIN = 1.1;	// let go past this times the range
	protected ref set<int> m_aStreamedTo = new set<int>();	// player ids this aircraft is always sent to

	// Where the players are, looked up once for all aircraft in the same moment instead of by each of them
	protected static ref array<int> s_aPlayerIds = {};
	protected static ref array<vector> s_aPlayerAt = {};
	protected static ref array<IEntity> s_aPlayerIn = {};	// the vehicle, null on foot
	protected static int s_iPlayersAt;
	static const int PLAYERS_KEPT = 200;	// ms

	protected static void LookAtPlayers(notnull PlayerManager players)
	{
		int now = System.GetTickCount();
		if (s_iPlayersAt != 0 && now - s_iPlayersAt >= 0 && now - s_iPlayersAt < PLAYERS_KEPT)
			return;
		s_iPlayersAt = now;
		s_aPlayerIds.Clear();
		s_aPlayerAt.Clear();
		s_aPlayerIn.Clear();
		array<int> ids = {};
		players.GetPlayers(ids);
		foreach (int id : ids)
		{
			IEntity who = players.GetPlayerControlledEntity(id);
			if (!who)
				continue;
			s_aPlayerIds.Insert(id);
			s_aPlayerAt.Insert(who.GetOrigin());
			s_aPlayerIn.Insert(VehicleOf(who));
		}
	}

	//------------------------------------------------------------------------------------------------
	// Server: how often the movement goes out. A machine carries an aircraft on along its velocity between updates, so
	// with fewer of them it is off by half its acceleration times the gap squared: 0.6 m in a 3 g turn at 5 a second.
	// From 1.5 km that cannot be seen. The nearest player decides for all: an update is broadcast, not sent one by one.
	// The distance is looked at once a second, so an aircraft coming in at 300 m/s is back at the full rate long before
	// anyone could tell.
	[Attribute(defvalue: "1500", desc: "With no player aboard or within this many metres, the movement is sent less often (m_fFarDelay). 0: always at the full rate", params: "0 10000")]
	protected float m_fNearRange;

	[Attribute(defvalue: "200", desc: "Milliseconds between two updates then (near: 50)", params: "50 500")]
	protected float m_fFarDelay;

	protected bool m_bAllFar;
	protected int m_iLastRelay;				// ms (tick count, kept whole: a float is too coarse for it after hours), an owner's update was last passed on

	protected void KeepAboardStreamed()
	{
		if (!m_Owner || !m_RplComponent)
			return;
		PlayerManager players = GetGame().GetPlayerManager();
		set<int> keep = new set<int>();
		float nearestSq = float.MAX;
		if (players)
		{
			vector here = m_Owner.GetOrigin();
			LookAtPlayers(players);
			foreach (int i, int pid : s_aPlayerIds)
			{
				float range = m_fStreamRange;
				if (m_aStreamedTo.Contains(pid))
					range *= STREAM_RANGE_MARGIN;
				bool aboard = s_aPlayerIn[i] == m_Owner;
				float distSq = vector.DistanceSq(s_aPlayerAt[i], here);
				if (aboard)
					distSq = 0;
				nearestSq = Math.Min(nearestSq, distSq);
				if (aboard || distSq < range * range)
					keep.Insert(pid);
			}
		}
		// (the one flying it always counts as near: aboard)
		m_bAllFar = m_fNearRange > 0 && nearestSq > m_fNearRange * m_fNearRange;
		bool same = keep.Count() == m_aStreamedTo.Count();
		foreach (int kept : keep)
			same = same && m_aStreamedTo.Contains(kept);
		if (same)
			return;
		set<int> streamed = new set<int>();
		foreach (int id : keep)
		{
			if (m_aStreamedTo.Contains(id))
			{
				streamed.Insert(id);
				continue;
			}
			PlayerController pc = players.GetPlayerController(id);
			if (!pc)
				continue;
			m_RplComponent.EnableStreamingConNode(pc.GetRplIdentity(), false);
			streamed.Insert(id);
		}
		foreach (int id : m_aStreamedTo)
		{
			if (!keep.Contains(id))
				Release(id);
		}
		m_aStreamedTo = streamed;
	}

	//! Normal streaming again for this player (nothing if they have left the game)
	protected void Release(int playerId)
	{
		PlayerController pc = GetGame().GetPlayerManager().GetPlayerController(playerId);
		if (pc)
			m_RplComponent.EnableStreamingConNode(pc.GetRplIdentity(), true);
	}

	//! What they sit in (null on foot), by seat rather than by the seat list: a seat on a child part counts however its
	//! compartments are registered
	protected static IEntity VehicleOf(IEntity who)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(who);
		if (!character || !character.GetCompartmentAccessComponent())
			return null;
		BaseCompartmentSlot seat = character.GetCompartmentAccessComponent().GetCompartment();
		if (!seat || !seat.GetOwner())
			return null;
		return seat.GetOwner().GetRootParent();
	}

	override protected void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(KeepAboardStreamed);
		R3D_AircraftPresentationSystem presentation = R3D_AircraftPresentationSystem.Get(owner.GetWorld());
		if (presentation)
			presentation.UnregisterMovement(this);
		PlayerManager players;
		if (GetGame())
			players = GetGame().GetPlayerManager();
		if (players && m_RplComponent)
		{
			foreach (int id : m_aStreamedTo)
				Release(id);
		}
		m_aStreamedTo.Clear();
		super.OnDelete(owner);
	}
	
	override event protected bool OnTicksOnRemoteProxy() { return true; };
	
	protected int m_iLastSendTime;			// ms, tick count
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
		// while the server simulates or carries it, a client that takes it over starts from where it is now
		if (m_Check && (m_RplComponent.IsOwner() || owner.GetParent()))
			RestartCheck(owner, physics);
		// riding on something (a pallet in a cargo slot): the parent carries it, so nothing is streamed or replayed,
		// and the first update after it is let go starts the interpolation afresh
		if (owner.GetParent())
		{
			m_bHasRemote = false;
			return;
		}

		if (Replication.IsServer())
			MoveStreamingNode(owner);

		int curTime = System.GetTickCount();
		if (m_RplComponent.IsOwner())
		{
			// a parked or stopped aircraft does not stream its position: after it comes to rest it sends the final
			// state a few times, then only a slow heartbeat (lost packets, players who join later)
			// no stored update while it simulates here: if ownership moves away, nothing stale is replayed before the
			// new owner's first update
			m_bHasRemote = false;
			float delay = m_fUpdateDelay;
			bool resting = IsResting(physics);
			if (resting)
			{
				if (m_iRestSends >= REST_FINAL_SENDS)
					delay = m_fRestDelay;
			}
			else
			{
				m_iRestSends = 0;
				if (m_bAllFar)
					delay = Math.Max(delay, m_fFarDelay);	// (only the server knows: a player's machine sends to it alone)
			}
			int dtSend = curTime - m_iLastSendTime;
			if (dtSend > delay || dtSend < 0)
			{
				if (resting)
					m_iRestSends++;
				vector mat[4];
				owner.GetTransform(mat);
				vector turn;
				float turnW = PackRotation(mat, turn);
				// the server, when it simulates the aircraft (AI, autopilot, empty), broadcasts directly instead of
				// sending an RPC to itself; a client owner sends to the server, which applies it and broadcasts
				float stamp = owner.GetWorld().GetWorldTime();
				if (Replication.IsServer())
					Rpc(Rpc_Broadcast_ReceiveNewStates, mat[3], turn, turnW, physics.GetVelocity(), physics.GetAngularVelocity(), stamp);
				else
					Rpc(Rpc_Server_ReceiveNewStates, mat[3], turn, turnW, physics.GetVelocity(), physics.GetAngularVelocity(), stamp);
				m_iLastSendTime = curTime;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	// Machines that do not simulate it draw it from the updates (about 15-20 a second). Each update carries the
	// sender's world time, and is carried forward on its velocity to the sender's time now (this machine's time less
	// the measured clock offset), so it moves on evenly between updates however unevenly they arrive. Where a new
	// update puts it somewhere else than it is drawn, the difference fades out over OFFSET_FADE instead of showing as
	// a jump; the rotation follows the updates the same way.
	// It is placed once a frame, by R3D_AircraftPresentationSystem after this machine's physics steps (which move the
	// body on by itself, most of a metre at 300 km/h) and before the cameras follow it, so the camera, the HUD and
	// what is drawn all see the same place. Placed in the frame and again after it, the camera saw it a frame late:
	// a jitter for a camera following close, and no HUD for a player aboard.
	// (Before: it was moved from the previous update to the last over a fixed 50 ms, so it stood still a frame or two
	// before each update and jumped when one came late.)
	//! Stops (or resumes) placing the remote copy from the movement it receives: for something that has come to rest
	//! and is then posed by its own code on each machine (a landed parachute canopy collapsing)
	void SetRemotePlacement(bool on)
	{
		m_bPlacementOff = !on;
	}

	protected bool m_bPlacementOff;

	void PlaceRemote()
	{
		if (m_bPlacementOff || !m_bHasRemote || !m_bInterpolate || !m_RplComponent || m_RplComponent.IsOwner() || !m_Owner || m_Owner.GetParent())
			return;
		Physics physics = m_Owner.GetPhysics();
		if (physics)
			DrawRemote(m_Owner, physics);
	}

	protected void DrawRemote(IEntity owner, Physics physics)
	{
		float now = owner.GetWorld().GetWorldTime();
		float dt = Math.Clamp((now - m_fShownTime) / 1000, 0, 0.2);
		m_fShownTime = now;

		m_vShownOffset = m_vShownOffset * Fade(dt, OFFSET_FADE);

		vector rot[3];
		rot[0] = m_aRemote[0];
		rot[1] = m_aRemote[1];
		rot[2] = m_aRemote[2];
		float target[4], q[4];
		Math3D.MatrixToQuat(rot, target);
		// q and -q are the same rotation: take the one nearer the drawn rotation, or the lerp goes the long way round
		if (Math3D.QuatDot(m_qShown, target) < 0)
		{
			for (int i = 0; i < 4; i++)
				target[i] = -target[i];
		}
		Math3D.QuatLerp(q, m_qShown, target, 1 - Fade(dt, ROTATION_FADE));
		Math3D.QuatNormalize(q);
		Math3D.QuatCopy(q, m_qShown);

		vector mat[4];
		Math3D.QuatToMatrix(m_qShown, rot);
		mat[0] = rot[0];
		mat[1] = rot[1];
		mat[2] = rot[2];
		mat[3] = RemotePositionAt(now) + m_vShownOffset;
		m_vShownPos = mat[3];
		owner.SetTransform(mat);
		owner.Update();		// children (seats, screens, characters aboard) follow now, not a frame later
		physics.SetVelocity(m_vRemoteVel);
		physics.SetAngularVelocity(m_vRemoteAngVel);
	}

	//! Where the last update puts it at this machine's world time `now` (ms): carried forward on its velocity
	protected vector RemotePositionAt(float now)
	{
		float age = Math.Clamp((now - m_fClockOffset - m_fRemoteStamp) / 1000, 0, EXTRAPOLATE_MAX);
		return m_aRemote[3] + m_vRemoteVel * age;
	}

	//! What is left of a difference after dt seconds, fading over `time` seconds
	protected static float Fade(float dt, float time)
	{
		return 1 / (1 + dt / time);
	}

	static const float CLOCK_RESET = 1000;	// ms: an offset this far from the last (a new sender, a pause) is taken as it is

	void UpdateStateInformation(vector mat[4], vector velocity, vector angularVelocity, float stamp)
	{
		if (m_bPlacementOff || m_RplComponent.IsOwner())
			return;

		IEntity owner = GetOwner();
		auto physics = owner.GetPhysics();
		if (!physics || owner.GetParent())
			return;

		if (!m_bInterpolate)
		{
			owner.SetTransform(mat);
			physics.SetVelocity(velocity);
			physics.SetAngularVelocity(angularVelocity);
			return;
		}

		float now = owner.GetWorld().GetWorldTime();
		// the clock offset: the lowest (now - sender's time) seen is the one with the least delay on the way; it is let
		// creep up slowly so a lasting change in the delay or a drifting clock is followed
		float sample = now - stamp;
		bool fresh = !m_bHasRemote || Math.AbsFloat(sample - m_fClockOffset) > CLOCK_RESET;
		vector shownNow;
		if (!fresh)
			shownNow = m_vShownPos + m_vRemoteVel * Math.Clamp((now - m_fShownTime) / 1000, 0, 0.2);
		if (fresh || sample < m_fClockOffset)
			m_fClockOffset = sample;
		else
			m_fClockOffset += (sample - m_fClockOffset) * 0.02;

		m_aRemote = mat;
		m_vRemoteVel = velocity;
		m_vRemoteAngVel = angularVelocity;
		m_fRemoteStamp = stamp;

		if (fresh)
		{
			// first update since it was simulated here or let go (or after a long gap): start from it
			m_bHasRemote = true;
			m_vShownOffset = vector.Zero;
			vector rot[3];
			rot[0] = mat[0];
			rot[1] = mat[1];
			rot[2] = mat[2];
			Math3D.MatrixToQuat(rot, m_qShown);
			m_fShownTime = now;
			m_vShownPos = mat[3];
			return;
		}
		// keep it drawn where it is: the difference to where the new update puts it fades out (a big one is jumped)
		m_vShownOffset = shownNow - RemotePositionAt(now);
		if (m_vShownOffset.LengthSq() > SNAP_DISTANCE * SNAP_DISTANCE)
			m_vShownOffset = vector.Zero;
	}

	// The rotation is sent as a quaternion at full precision, not as three axes: 56 bytes an update instead of 76, and the
	// same rotation drawn (the receiver turned the axes into a quaternion anyway)
	//! The rotation of mat as a quaternion: x, y, z in turn, w returned
	protected static float PackRotation(vector mat[4], out vector turn)
	{
		vector rot[3];
		rot[0] = mat[0];
		rot[1] = mat[1];
		rot[2] = mat[2];
		float q[4];
		Math3D.MatrixToQuat(rot, q);
		turn = Vector(q[0], q[1], q[2]);
		return q[3];
	}

	protected void ApplyUpdate(vector pos, vector turn, float turnW, vector velocity, vector angularVelocity, float stamp)
	{
		float q[4];
		q[0] = turn[0];
		q[1] = turn[1];
		q[2] = turn[2];
		q[3] = turnW;
		vector rot[3];
		Math3D.QuatToMatrix(q, rot);
		vector mat[4];
		mat[0] = rot[0];
		mat[1] = rot[1];
		mat[2] = rot[2];
		mat[3] = pos;
		UpdateStateInformation(mat, velocity, angularVelocity, stamp);
	}

	[RplRpc(RplChannel.Unreliable, RplRcver.Server)]
	void Rpc_Server_ReceiveNewStates(vector pos, vector turn, float turnW, vector velocity, vector angularVelocity, float stamp)
	{
		if (!m_Check || !m_Owner || m_RplComponent.IsOwner() || m_Owner.GetParent())
			return;
		// handed over before its first frame here (a canopy): it starts from where it was made
		bool unseen = !m_bGood;
		if (unseen && m_Owner.GetPhysics())
			RestartCheck(m_Owner, m_Owner.GetPhysics());
		LookUpSender();
		if (unseen)
			m_Check.SetOwnedSince(m_fMadeAt);
		float now = CheckTime();
		if (!m_Airplane || m_Airplane.IsAnyEngineOn())
			m_fPoweredAt = now;
		m_Check.m_bPowered = !m_bNoEngine && now - m_fPoweredAt < ENGINE_RUNDOWN;
		if (!IsInWorld(pos))
		{
			m_Check.m_sWhy = "outside the world or under the ground";
			OnRefused(now);
			return;
		}
		R3D_EMoveCheck result = m_Check.Check(pos, turn, turnW, velocity, angularVelocity, stamp, now);
		if (result == R3D_EMoveCheck.SKIP)
			return;
		if (result == R3D_EMoveCheck.REFUSE)
		{
			OnRefused(now);
			return;
		}
		m_fRefusedSince = -1;
		m_vGoodPos = pos;
		m_vGoodTurn = turn;
		m_fGoodTurnW = turnW;
		m_vGoodVel = velocity;
		m_bGood = true;
		ApplyUpdate(pos, turn, turnW, velocity, angularVelocity, stamp);
		// passed on to the others: less often while they are all far away
		int tick = System.GetTickCount();
		int sinceRelay = tick - m_iLastRelay;
		if (m_bAllFar && sinceRelay >= 0 && sinceRelay < m_fFarDelay && velocity.LengthSq() > 1)
			return;
		m_iLastRelay = tick;
		Rpc(Rpc_Broadcast_ReceiveNewStates, pos, turn, turnW, velocity, angularVelocity, stamp);
	}

	//------------------------------------------------------------------------------------------------
	// Server: the updates of a client owner are checked before they are used or passed on (R3D_OwnerMoveCheck). Refused
	// ones go nowhere; an owner that keeps sending them is put back where the last accepted update had it.
	protected ref R3D_OwnerMoveCheck m_Check;	// server only
	protected float m_fMadeAt;					// ms, CheckTime
	protected RplIdentity m_Sender;
	protected float m_fRefusedSince = -1;		// ms, -1: the last update was accepted
	protected float m_fNextPutBack;
	protected bool m_bGood;						// the state below is set
	protected vector m_vGoodPos;
	protected vector m_vGoodTurn;
	protected float m_fGoodTurnW;
	protected vector m_vGoodVel;

	//! Somewhere an aircraft can be: near the map, not far under its ground. (Not a number: left to the check)
	protected bool IsInWorld(vector pos)
	{
		if (!R3D_OwnerMoveCheck.IsUsable(pos))
			return true;
		vector low, high;
		m_Owner.GetWorld().GetBoundBox(low, high);
		if (pos[0] < low[0] - MAP_MARGIN || pos[2] < low[2] - MAP_MARGIN || pos[0] > high[0] + MAP_MARGIN || pos[2] > high[2] + MAP_MARGIN || pos[1] > MAX_HEIGHT)
			return false;
		return pos[1] > m_Owner.GetWorld().GetSurfaceY(pos[0], pos[2]) - MAX_DEPTH;
	}

	static const float PUT_BACK_AFTER = 500;	// ms of refused updates
	static const float PUT_BACK_EVERY = 2000;	// ms

	//! The server has it: a client that takes it over is checked from here, and would be put back here
	protected void RestartCheck(IEntity owner, Physics physics)
	{
		vector mat[4];
		owner.GetWorldTransform(mat);
		m_vGoodPos = mat[3];
		m_fGoodTurnW = PackRotation(mat, m_vGoodTurn);
		m_vGoodVel = physics.GetVelocity();
		m_bGood = true;
		m_fRefusedSince = -1;
		m_Check.Restart(m_vGoodPos, m_vGoodVel, CheckTime());
	}

	protected void OnRefused(float now)
	{
		if (m_fRefusedSince < 0)
			m_fRefusedSince = now;
		if (now - m_fRefusedSince < PUT_BACK_AFTER || now < m_fNextPutBack)
			return;
		m_fNextPutBack = now + PUT_BACK_EVERY;
		Print(string.Format("R3D_NwkPlaneMovementComponent: movement from the owner of %1 refused (%2)", m_Owner, m_Check.m_sWhy), LogLevel.WARNING);
		if (!m_bGood)
			return;
		// the game master has just moved it: the owner has been told that place already, not to be sent back from it
		vector moved;
		if (m_Check.IsJumpPending(now, moved))
			return;
		m_Check.AllowPutBack(m_vGoodPos, now);
		Rpc(Rpc_Owner_PutBack, m_vGoodPos, m_vGoodTurn, m_fGoodTurnW, m_vGoodVel);
	}

	//! Server: it is being moved to this place on purpose (game master), so its owner's updates may jump there
	void AllowJump(vector pos)
	{
		if (!m_Check || !m_Owner)
			return;
		LookUpSender();	// a new owner that has not sent anything yet: the permission is for that one
		m_Check.AllowJump(pos, CheckTime());
	}

	//! Server: whether another client simulates it than before
	protected void LookUpSender()
	{
		RplIdentity sender = Replication.FindOwner(m_RplComponent.Id());
		if (sender == m_Sender)
			return;
		m_Sender = sender;
		m_Check.NewOwner();
		m_fRefusedSince = -1;
	}

	protected static int s_iCheckTimeBase = System.GetTickCount();

	//! ms of real time for the check. The world's time stands still while the server is held up; the owner flies on
	protected static float CheckTime()
	{
		return System.GetTickCount(s_iCheckTimeBase);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void Rpc_Owner_PutBack(vector pos, vector turn, float turnW, vector velocity)
	{
		if (!m_Owner || Replication.IsServer() || !m_RplComponent.IsOwner() || m_Owner.GetParent())
			return;
		float q[4];
		q[0] = turn[0];
		q[1] = turn[1];
		q[2] = turn[2];
		q[3] = turnW;
		vector rot[3];
		Math3D.QuatToMatrix(q, rot);
		vector mat[4];
		mat[0] = rot[0];
		mat[1] = rot[1];
		mat[2] = rot[2];
		mat[3] = pos;
		BaseGameEntity entity = BaseGameEntity.Cast(m_Owner);
		if (entity)
			entity.Teleport(mat);
		else
			m_Owner.SetWorldTransform(mat);
		Physics physics = m_Owner.GetPhysics();
		if (physics)
		{
			physics.SetVelocity(velocity);
			physics.SetAngularVelocity(vector.Zero);
		}
	}
	
	// not back to the owner, which sent it (and would discard it): one stream fewer per client-owned aircraft
	[RplRpc(RplChannel.Unreliable, RplRcver.Broadcast, RplCondition.NoOwner)]
	void Rpc_Broadcast_ReceiveNewStates(vector pos, vector turn, float turnW, vector velocity, vector angularVelocity, float stamp)
	{
		ApplyUpdate(pos, turn, turnW, velocity, angularVelocity, stamp);
	}
}
