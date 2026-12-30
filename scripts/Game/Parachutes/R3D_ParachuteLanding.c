class R3D_ParachuteLandingClass : R3D_ParachuteBoardingClass
{
}

//! The landing: touching down, caught in a tree or on a roof, cutting away, and letting the jumper out
class R3D_ParachuteLanding : R3D_ParachuteBoarding
{
	[Attribute("0.8", UIWidgets.EditBox, "Height above ground at which the load counts as landed, m (the jumper's seat, the bottom of cargo)", category: "Landing")]
	protected float m_fLandHeight;

	[Attribute("2", UIWidgets.EditBox, "Seconds the collapsed canopy stays on the ground before it is removed (counted from the end of the collapse)", category: "Landing")]
	protected float m_fRemoveDelay;
	protected bool m_bCaught;					// jumper's machine: hanging from a tree
	protected bool m_bCaughtHint;
	protected vector m_vCutAt;					// where the jumper was when they came free
	protected float m_fFreeAt = -1;				// when they came free (-2: their height has been seen to)
	protected float m_fCutHeld;					// s the cut-away key has been held
	protected float m_fCutKeyUp;				// s it has been up since boarding (the eject key is the same one)
	protected float m_fExitAskedAt = -10;
	protected float m_fStillSince = -1;
	protected bool m_bLandSent;

	//------------------------------------------------------------------------------------------------
	static const string CUT_ACTION = "R3D_ParachuteCutAway";
	static const string CUT_CONTEXT = "R3D_ParachuteContext";
	static const float CUT_HOLD = 1;			// s the key is held
	static const float CUT_REMOVE = 20;			// s until the empty canopy goes, if it has not landed by then

	//! The jumper can cut away now: hanging under the open canopy, not landed
	bool CanCutAway()
	{
		return m_bJumper && IsOpen() && !m_bCut && !m_bLanded && !m_bLandSent && JumperAboard();
	}

	//! Cut away from the canopy: the jumper drops from where they hang, with the game's own fall damage. Call it on the
	//! jumper's machine.
	void CutAway()
	{
		if (!CanCutAway() || !Simulates())
			return;
		MarkCut();
		// in a tree: the canopy slips off beside the branches first, or the jumper would come to rest on top of them
		// (getting out always leaves them where the seat is)
		if (m_bCaught)
			GetOwner().SetOrigin(ClearDrop(GetOwner().GetOrigin()));
		m_vCutAt = GetLoad().GetOrigin();
		DropJumper();
	}

	//! Where the canopy is simulated: from now on it flies without its jumper; the server takes it away later
	protected void MarkCut()
	{
		m_bCut = true;
		m_fStillSince = -1;
		m_fLoadMass = 0;
		ApplyMass();
		if (Replication.IsServer())
			ServerCut();
		else
			Rpc(RpcAsk_Cut);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Cut()
	{
		if (!m_bJumper || !m_bOpen || m_bCut || m_bLanded || !m_CallLimit.TakeNow())
			return;
		m_bCut = true;
		m_fLoadMass = 0;
		ServerCut();
	}

	protected void ServerCut()
	{
		Replication.BumpMe();
		GetGame().GetCallqueue().CallLater(RemoveCanopy, CUT_REMOVE * 1000);
	}

	//! On the jumper's machine: out of the seat in the air, where they hang; the game's
	//! own fall and fall damage do the rest
	protected void DropJumper()
	{
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(GetLoad().FindComponent(CompartmentAccessComponent));
		if (!access)
			return;
		m_fExitAskedAt = Now();
		vector mat[4];
		GetOwner().GetTransform(mat);
		access.GetOutVehicle_NoDoor(mat, false, true);
	}

	//! On the jumper's machine, just after they are out: the game's get-out puts a character up to 3 m lower at once. They
	//! are put back where they came free, so the fall (and its damage) is the whole one.
	protected void KeepHeight()
	{
		if (m_fFreeAt < -1 || m_vCutAt == vector.Zero)
			return;
		if (m_fFreeAt < 0)
			m_fFreeAt = Now();
		// by then they have fallen less than a metre by themselves
		if (Now() - m_fFreeAt > 0.4)
		{
			m_fFreeAt = -2;
			return;
		}
		BaseGameEntity jumper = BaseGameEntity.Cast(GetLoad());
		if (!jumper || m_vCutAt[1] - jumper.GetOrigin()[1] < 1.5)
			return;
		m_fFreeAt = -2;
		vector mat[4];
		jumper.GetWorldTransform(mat);
		mat[3] = m_vCutAt;
		jumper.Teleport(mat);
	}

	//! The nearest point at this height with only the ground around and below it, at most 7 m to the side. In a dense wood there may
	//! be none: then the nearest with nothing to stand on right below (inside a crown, which they fall out of).
	protected vector ClearDrop(vector pos)
	{
		vector at;
		if (FindClear(pos, 15, 10, false, at) || FindClear(pos, 1.2, 5, true, at))
			return at;
		return pos;
	}

	protected bool FindClear(vector pos, float above, int rings, bool treesOnly, out vector at)
	{
		for (int ring = 0; ring <= rings; ring++)
		{
			for (int i = 0; i < 8; i++)
			{
				at = pos + Vector(Math.Sin(i * 45 * Math.DEG2RAD), 0, Math.Cos(i * 45 * Math.DEG2RAD)) * (ring * 0.7);
				if (!Blocked(at, above, treesOnly))
					return true;
				if (ring == 0)
					break;
			}
		}
		return false;
	}

	//! Anything (or only a tree) in the way from this far above a point down to the ground (from above: a trace that starts inside a crown
	//! does not see it)
	protected bool Blocked(vector pos, float above, bool treesOnly)
	{
		TraceSphere trace = new TraceSphere();
		trace.Radius = 0.4;
		trace.Start = pos + Vector(0, above, 0);
		trace.End = Vector(pos[0], Math.Min(GroundBelow(pos), pos[1]), pos[2]);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		array<IEntity> skip = {GetOwner()};
		IEntity load = GetLoad();
		if (load)
			skip.Insert(load);
		trace.ExcludeArray = skip;
		GetOwner().GetWorld().TraceMove(trace, null);
		if (!trace.TraceEnt)
			return false;
		if (treesOnly)
			return IsTree(trace.TraceEnt);
		return !GenericTerrainEntity.Cast(trace.TraceEnt);
	}

	//! A tree right below the jumper's seat, with the ground more than 2 m down
	protected bool InTree()
	{
		vector pos = GetOwner().GetOrigin();
		if (pos[1] - GroundBelow(pos) < 2)
			return false;
		TraceParam trace = new TraceParam();
		trace.Start = pos + Vector(0, 1, 0);
		trace.End = pos - Vector(0, 0.3, 0);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		array<IEntity> skip = {GetOwner()};
		IEntity load = GetLoad();
		if (load)
			skip.Insert(load);
		trace.ExcludeArray = skip;
		GetOwner().GetWorld().TraceMove(trace, null);
		if (!trace.TraceEnt || !IsTree(trace.TraceEnt))
			return false;
		Print(string.Format("ZEL_ParachuteComponent: %1 is caught at %2 in %3", load, pos, trace.TraceEnt));
		return true;
	}

	//! On the machine that simulates it: the jumper hangs in a tree
	bool IsCaught()
	{
		return m_bCaught && !m_bCut;
	}

	protected void Catch(notnull Physics ph)
	{
		m_bCaught = true;
		ph.EnableGravity(false);
		ph.SetVelocity(vector.Zero);
		ph.SetAngularVelocity(vector.Zero);
	}

	//! Where it is simulated: the jumper hangs in the tree until they cut away. Returns false for one who cannot (they are
	//! let out as after a landing).
	protected bool HangCaught()
	{
		ChimeraCharacter jumper = ChimeraCharacter.Cast(GetLoad());
		if (!jumper || !CanCutAway() || !PlayerJumps())
			return false;
		CharacterControllerComponent ctl = jumper.GetCharacterController();
		if (!ctl || ctl.GetLifeState() == ECharacterLifeState.DEAD)
			return false;
		if (!m_bCaughtHint)
		{
			m_bCaughtHint = true;
			if (jumper == SCR_PlayerController.GetLocalControlledEntity())
				SCR_HintManagerComponent.ShowCustomHint("#R3D-UI_CutAwayHint", "#R3D-UI_Caught", 10, true);
		}
		return true;
	}

	//! The local player hangs under this canopy and holds the cut-away key
	protected void UpdateCutKey(float timeSlice)
	{
		if (System.IsConsoleApp() || !m_bBoarded || GetLoad() != SCR_PlayerController.GetLocalControlledEntity() || !CanCutAway())
			return;
		InputManager input = GetGame().GetInputManager();
		if (!input)
			return;
		input.ActivateContext(CUT_CONTEXT);
		if (input.GetActionValue(CUT_ACTION) < 0.5)
		{
			m_fCutKeyUp += timeSlice;
			m_fCutHeld = 0;
			return;
		}
		// a key still held from ejecting does not count; it reads as up for the first frames, until the context is on
		if (m_fCutKeyUp < 0.25)
			return;
		m_fCutHeld += timeSlice;
		if (m_fCutHeld >= CUT_HOLD)
			CutAway();
	}

	//------------------------------------------------------------------------------------------------
	//! On the jumper's machine: out of the seat, standing on the ground below
	protected void LetJumperOut()
	{
		if (!m_bJumper)
			return;
		IEntity load = GetLoad();
		if (!load)
			return;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(load.FindComponent(CompartmentAccessComponent));
		if (!access || !access.IsInCompartment())
			return;
		// only the character's own machine can move it
		RplComponent loadRpl = RplComponent.Cast(load.FindComponent(RplComponent));
		if (loadRpl && !loadRpl.IsOwner())
			return;
		BaseCompartmentSlot seat = access.GetCompartment();
		if (!seat || seat.GetOwner() != GetOwner())
			return;
		m_fExitAskedAt = Now();
		vector mat[4];
		GetOwner().GetTransform(mat);
		vector at = mat[3];
		at[1] = SurfaceBelow(at) + 0.1;
		mat[3] = at;
		access.GetOutVehicle_NoDoor(mat, false, true);
	}

	//! The first thing below a point (a roof, a tree, the ground, water), not just the terrain
	protected float SurfaceBelow(vector pos)
	{
		BaseWorld world = GetOwner().GetWorld();
		float ground = GroundBelow(pos);
		if (!m_bJumper && pos[1] - ground > NO_ROOF_ABOVE + 60)
			return ground;
		TraceParam trace = new TraceParam();
		trace.Start = pos + Vector(0, 1, 0);
		trace.End = pos - Vector(0, 60, 0);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
		array<IEntity> skip = {GetOwner()};
		IEntity load = GetLoad();
		if (load)
			skip.Insert(load);
		trace.ExcludeArray = skip;
		float hit = world.TraceMove(trace, null);
		float y = trace.Start[1] + (trace.End[1] - trace.Start[1]) * hit;
		if (hit >= 1)
			y = ground;
		return Math.Max(y, ground);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Landed()
	{
		if (m_bLanded || m_fLandAskedAt >= 0 || !m_CallLimit.TakeNow())
			return;
		m_fLandAskedAt = Now();
		CheckLanded();
	}

	protected float m_fSlowSince = -1;
	protected float m_fLandAskedAt = -1;	// server: world time, s, the jumper's machine reported the landing
	static const float LAND_WAIT = 3;		// s for its last movement to get here

	//! Server: the reported landing, once the canopy is near the ground (or a roof, a tree) or has stopped here too
	protected void CheckLanded()
	{
		if (m_bLanded)
			return;
		Physics ph = GetOwner().GetPhysics();
		vector at = GetOwner().GetOrigin();
		// near the ground, a roof or a tree, or at rest here too for a while (one slow moment is not a landing)
		if (!ph || Math.AbsFloat(ph.GetVelocity()[1]) >= 0.5)
			m_fSlowSince = -1;
		else if (m_fSlowSince < 0)
			m_fSlowSince = Now();
		bool down = m_bCut || at[1] - SurfaceBelow(at) < m_fLandHeight + 5 || (m_fSlowSince >= 0 && Now() - m_fSlowSince >= 1);
		if (down)
		{
			Land();
			return;
		}
		if (Now() - m_fLandAskedAt < LAND_WAIT)
		{
			GetGame().GetCallqueue().CallLater(CheckLanded, 200);
			return;
		}
		Print(string.Format("ZEL_ParachuteComponent: landing of %1 reported %2 m above the ground: canopy taken away", GetLoad(), Math.Round(HeightAboveGround())), LogLevel.WARNING);
		m_bLanded = true;
		Replication.BumpMe();
		RemoveCanopy();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: the canopy collapses and goes after a few seconds
	protected void Land()
	{
		if (m_bLanded)
			return;
		m_bLanded = true;
		Replication.BumpMe();
		SettleCargo();
		StopCanopy();
		StartCollapse();
		R3D_CargoRiggingComponent rig = CargoRig();
		if (rig)
			rig.SetRig(R3D_ECargoRig.LANDED);
		if (!m_bJumper && GetLoad())
			GetGame().GetCallqueue().CallLater(R3D_AircraftCargoComponent.FileResources, 1000, false, GetLoad());
		// cleaned up shortly after the collapse has finished
		GetGame().GetCallqueue().Remove(RemoveCanopy);
		GetGame().GetCallqueue().CallLater(RemoveCanopy, (Math.Max(m_fCollapseTime, 0) + m_fRemoveDelay) * 1000);
	}

	static const float CUSHION = 0.15;	// how much of a load's speed is left once the crushed cushion has taken it up

	//! Server: the skid's cushion takes up the touchdown, so a fast load stays the right way up
	protected void SettleCargo()
	{
		IEntity cargo = GetLoad();
		if (m_bJumper || !cargo || !R3D_CargoRiggingComponent.Find(cargo))
			return;
		Physics ph = cargo.GetPhysics();
		if (!ph || !ph.IsDynamic())
			return;
		ph.SetVelocity(ph.GetVelocity() * CUSHION);
		ph.SetAngularVelocity(vector.Zero);
	}

	//! Every machine: the landed canopy collapses where it is, its physics stopped (the owner would keep simulating it)
	override protected void StopCanopy()
	{
		if (!m_bJumper)
			return;
		IEntity canopy = GetOwner();
		Physics ph = canopy.GetPhysics();
		if (ph)
		{
			if (m_fOwnMass > 0)
				ph.SetMass(m_fOwnMass);
			ph.SetVelocity(vector.Zero);
			ph.SetAngularVelocity(vector.Zero);
			ph.SetActive(ActiveState.INACTIVE);
		}
		// movement still on its way from the jumper's machine must not move it again, on the server either (a dedicated
		// server does not play the collapse); the plain canopies on clients still settle to their last position
		if (Replication.IsServer() || IsAnimated() || AwaitsGraph())
			StopRemotePlacement();
	}

	override protected void StopRemotePlacement()
	{
		R3D_NwkPlaneMovementComponent movement = R3D_NwkPlaneMovementComponent.Cast(GetOwner().FindComponent(R3D_NwkPlaneMovementComponent));
		if (movement)
			movement.SetRemotePlacement(false);
	}
}
