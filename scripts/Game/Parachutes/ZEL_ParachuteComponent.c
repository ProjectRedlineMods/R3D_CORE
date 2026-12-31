//! Parachute canopy, after Zelik's DragComponent and DeployableParachuteComponent (Parachute_MANW); the ZEL_ prefix is
//! his credit. Two ways to carry a load:
//! - a jumper: the canopy (a vehicle prefab with a physics body and one seat) falls, the jumper rides in its seat
//! - cargo (a pallet, a vehicle): the load keeps its own physics body and the canopy hangs above it as a child with no
//!   physics; the canopy's drag is applied to the load. (Parenting a physics load to the canopy instead left the load
//!   without collision after it was released: it sank through the ground.)
//!
//! The canopy is attached packed, the moment the load leaves the aircraft, and opens later: after a delay (static line,
//! cargo) or when the jumper pulls the ripcord (Open()). Packed, it is hidden and gives only the drag of the falling body.
//! A jumper must be seated before they start falling: the game refuses to seat a falling character.
//!
//! Who runs what:
//! - the server spawns the canopy (Deploy); a jumper's canopy is given to the jumper's player
//! - the machine that simulates the falling body applies the drag: the canopy's owner for a jumper, the load's owner
//!   for cargo; positions reach the others through R3D_NwkPlaneMovementComponent on the canopy and on the cargo prefabs
//! - the jumper boards on their own machine, from replicated state (not a one-off message, which could arrive before
//!   the canopy exists there)
//! - on landing the simulating machine lets its jumper out and tells the server, which collapses and removes the canopy
class ZEL_ParachuteComponentClass : R3D_ParachuteLandingClass {}

//! How a jumper is launched out of an aircraft instead of stepping out of it (an ejection seat, see
//! R3D_EjectionSeatComponent). Given to ZEL_ParachuteComponent.DeployAt; it starts once the jumper is aboard.
class R3D_CanopyLaunch
{
	vector m_vAcceleration;			// world, m/s2, on top of gravity
	float m_fTime;					// s the acceleration lasts
	float m_fPackedArea;			// drag area until the canopy opens, m2 (0: the canopy's own setting)
	float m_fOpenMaxSpeed;			// the canopy waits for this airspeed, m/s (0: it only waits for openAfter)
	float m_fOpenAnywayBelow;		// ... but opens at any speed when coming down below this height above ground, m
	float m_fOpenTime = -1;			// s to fill the canopy (-1: the canopy's own setting)
}

class ZEL_ParachuteComponent : R3D_ParachuteLanding
{
	[Attribute("1.0", UIWidgets.EditBox, "Drag coefficient of the open canopy", category: "Canopy")]
	protected float m_fDragCoefficient;

	[Attribute("75", UIWidgets.EditBox, "Canopy area, m2 (a personnel round canopy about 75: about 5.5 m/s with 140 kg)", category: "Canopy")]
	protected float m_fArea;

	[Attribute("0 8 0", UIWidgets.EditBox, "Where the drag acts, local to the canopy entity (for a jumper the canopy origin is the seat; for cargo the top of the load)", category: "Canopy")]
	protected vector m_vCanopyCentre;

	[Attribute("0.05", UIWidgets.EditBox, "Share of the area at release (the pilot chute and the bag)", category: "Canopy")]
	protected float m_fStartArea;

	[Attribute("2", UIWidgets.EditBox, "Angular damping that keeps the load from spinning", category: "Canopy")]
	protected float m_fSpinDamping;

	[Attribute("0.7", UIWidgets.EditBox, "Drag area of the load falling with the canopy packed, m2 (a jumper in free fall about 0.7: about 50 m/s)", category: "Canopy")]
	protected float m_fPackedArea;

	[RplProp()]
	protected float m_fOpenAfter = -1;			// s after release to open by itself (static line, cargo); -1 waits for Open()
	[RplProp()]
	protected vector m_vStartVelocity;		// the aircraft's velocity at the exit, for the machine the canopy is given to
	[RplProp()]
	protected vector m_vLaunchAccel;			// launched (R3D_CanopyLaunch): world, m/s2
	[RplProp()]
	protected float m_fLaunchPackedArea;
	protected bool m_bStartVelocitySet;			// clustered canopies: a heavy load gets several (cargo)
	protected bool m_bHolding;					// gravity off until the jumper is aboard
	protected bool m_bPackedChecked;
	protected bool m_bCargoFell;				// the cargo has started coming down (it leaves the aircraft level)

	//------------------------------------------------------------------------------------------------
	//! Server: attach a canopy to a load (a character, or cargo such as a pallet) as it leaves the aircraft. It opens
	//! openAfter seconds later (a static line: about 1.5; cargo: about 2), at once with 0, or with -1 only when Open()
	//! is called (the ripcord). A jumper is seated at once, before they start falling. Returns the canopy.
	static IEntity Deploy(notnull IEntity load, ResourceName canopyPrefab, float openAfter = 0)
	{
		vector velocity;
		Physics lp = load.GetPhysics();
		if (lp)
			velocity = lp.GetVelocity();
		vector mat[4];
		Math3D.AnglesToMatrix(Vector(load.GetYawPitchRoll()[0], 0, 0), mat);
		mat[3] = load.GetOrigin();
		return DeployAt(load, canopyPrefab, openAfter, mat, velocity);
	}

	//! Server: as Deploy, with the canopy placed at an exit (a door, the ramp) and moving at the aircraft's velocity.
	//! A jumper still seated in the aircraft is moved straight from their seat into the canopy; until they are aboard
	//! the canopy holds its path (no gravity), and if they are not aboard within a few seconds it is removed.
	//! With a launch (an ejection seat) the jumper is pushed away from the aircraft first; openAfter counts from there.
	static IEntity DeployAt(notnull IEntity load, ResourceName canopyPrefab, float openAfter, vector transform[4], vector velocity, R3D_CanopyLaunch launch = null)
	{
		if (!Replication.IsServer())
			return null;
		Resource res = Resource.Load(canopyPrefab);
		if (!res || !res.IsValid())
		{
			Print("ZEL_ParachuteComponent: canopy prefab not found: " + canopyPrefab, LogLevel.ERROR);
			return null;
		}
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform = transform;
		IEntity canopy = GetGame().SpawnEntityPrefab(res, load.GetWorld(), sp);
		if (!canopy)
			return null;
		ZEL_ParachuteComponent chute = ZEL_ParachuteComponent.Cast(canopy.FindComponent(ZEL_ParachuteComponent));
		if (!chute)
		{
			Print("ZEL_ParachuteComponent: " + canopyPrefab + " has no ZEL_ParachuteComponent", LogLevel.ERROR);
			SCR_EntityHelper.DeleteEntityAndChildren(canopy);
			return null;
		}
		if (launch)
			chute.SetLaunch(launch);
		chute.HangLoad(load, openAfter, velocity);
		return canopy;
	}

	//! Server, before the load is taken on (HangLoad replicates it all together)
	protected void SetLaunch(notnull R3D_CanopyLaunch launch)
	{
		m_vLaunchAccel = launch.m_vAcceleration;
		m_fLaunchTime = launch.m_fTime;
		m_fLaunchPackedArea = launch.m_fPackedArea;
		m_fOpenMaxSpeed = launch.m_fOpenMaxSpeed;
		m_fOpenAnywayBelow = launch.m_fOpenAnywayBelow;
		m_fLaunchOpenTime = launch.m_fOpenTime;
	}

	//------------------------------------------------------------------------------------------------
	//! Server: take on the load
	protected void HangLoad(IEntity load, float openAfter, vector velocity)
	{
		IEntity canopy = GetOwner();
		m_fOpenAfter = openAfter;
		m_Load = load;
		RplComponent loadRpl = RplComponent.Cast(load.FindComponent(RplComponent));
		if (loadRpl)
			m_LoadId = loadRpl.Id();
		m_bJumper = ChimeraCharacter.Cast(load) != null;
		m_bOpen = openAfter == 0;
		if (m_bOpen)
			m_fOpenedAt = Now();
		ShowCanopy(m_bOpen);
		if (m_bJumper)
		{
			m_fLoadMass = JumperMass(load);
			ApplyMass();
			Physics ph = canopy.GetPhysics();
			if (ph)
			{
				ph.SetActive(ActiveState.ACTIVE);
				ph.SetVelocity(velocity);
			}
			m_vStartVelocity = velocity;
			m_bStartVelocitySet = true;
			// the jumper's machine simulates the canopy (as it simulates the jumper), and boards it there
			int playerId = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(load);
			PlayerController pc = GetGame().GetPlayerManager().GetPlayerController(playerId);
			if (pc && m_Rpl)
				m_Rpl.GiveExt(pc.GetRplIdentity(), false);
		}
		else
		{
			// the canopy rides on top of the cargo, which keeps falling as itself; the canopy's collider would fight it
			Physics own = canopy.GetPhysics();
			if (own)
				own.Destroy();
			load.AddChild(canopy, -1, EAddChildFlags.AUTO_TRANSFORM);
			Physics lp = load.GetPhysics();
			if (lp)
			{
				lp.SetActive(ActiveState.ACTIVE);
				// more than one canopy carries: a cluster
				if (m_fMaxLoad > 0)
					m_fAreaScale = Math.Max(lp.GetMass() / m_fMaxLoad, 1);
			}
			PlaceOnLoad(load);
		}
		m_fDeployedAt = Now();
		Replication.BumpMe();
		// an AI jumper (or one with no player) boards on the server, which simulates it
		if (m_bJumper && (!m_Rpl || m_Rpl.IsOwner()))
			Board();
	}

	//------------------------------------------------------------------------------------------------
	//! The canopy's drag on the falling body, at the canopy (above the load: it hangs, and swings back under).
	//! Always an impulse: a jumper's canopy once per physics step, cargo, whose canopy has no body of its own, once per
	//! frame. A force given in EOnSimulate stays on for the frame's remaining steps, so it counted two or three times
	//! over at a low frame rate.
	protected void ApplyDrag(Physics ph, float timeSlice)
	{
		// the machine that simulates it times the opening (the server's spawn time is not shared)
		if (m_fDeployedAt < 0)
			m_fDeployedAt = Now();
		if (!m_bOpen && m_fOpenedAt < 0 && m_fOpenAfter > 0 && Now() - m_fDeployedAt >= m_fOpenAfter && MayOpen(ph))
			OpenHere();
		if (m_bOpen && m_fOpenedAt < 0)
			m_fOpenedAt = Now();
		// packed: the falling body's own drag, low on the load; opening: the canopy's area grows, high above it
		float packed = m_fPackedArea;
		if (m_fLaunchPackedArea > 0)
			packed = m_fLaunchPackedArea;
		float dragArea = packed;	// m2 times its drag coefficient (packed: 1)
		vector centre = GetOwner().GetOrigin();
		if (m_fOpenedAt >= 0)
		{
			float open = 1;
			if (OpenTime() > 0)
				open = Math.Clamp((Now() - m_fOpenedAt) / OpenTime(), 0, 1);
			dragArea = Math.Max(packed, m_fDragCoefficient * m_fArea * m_fAreaScale * (m_fStartArea + (1 - m_fStartArea) * open * open));
			centre = GetOwner().CoordToParent(m_vCanopyCentre);
		}
		if (!m_bJumper && m_fOpenedAt >= 0)
		{
			// above the top of the cargo, which is the body (not where the canopy entity happens to be drawn)
			IEntity load = GetLoad();
			if (load)
			{
				vector mins, maxs;
				load.GetBounds(mins, maxs);
				centre = load.CoordToParent(Vector(0, maxs[1], 0) + m_vCanopyCentre);
			}
		}
		vector flow = ph.GetVelocity() + WindVector();
		float speed = flow.Length();
		if (speed > 0.01)
		{
			float rho = ADM_InternationalStandardAtmosphere.GetValue(centre[1], ADM_ISAProperties.Density);	// takes metres (it converts to km itself)
			float drag = 0.5 * rho * speed * speed * dragArea;
			// no more than stops the flow in one step: stable at any frame time
			float dt = Math.Max(timeSlice, 0.001);
			drag = Math.Min(drag, ph.GetMass() * speed / dt);
			vector force = flow * (-drag / speed);
			// with AlignCanopy turning the body the drag has no lever about the centre of mass: nothing swings the
			// jumper or tumbles the cargo under the canopy
			if (m_fAlignRate > 0)
				ph.ApplyImpulse(force * dt);
			else
				ph.ApplyImpulseAt(centre, force * dt);
		}
		// the load does not spin up
		vector w = ph.GetAngularVelocity();
		ph.SetAngularVelocity(w * Math.Max(0, 1 - m_fSpinDamping * timeSlice));
	}

	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		if (!m_bJumper || !IsFlying() || !Simulates())
			return;
		Physics ph = owner.GetPhysics();
		if (!ph)
			return;
		if (!m_bMassSet)
			ApplyMass();
		// a player's machine is given the canopy just after the server set it moving: it starts it at the aircraft's
		// velocity itself (the server's velocity does not travel with the ownership)
		if (!m_bStartVelocitySet)
		{
			m_bStartVelocitySet = true;
			ph.SetActive(ActiveState.ACTIVE);
			ph.SetVelocity(m_vStartVelocity);
		}
		// until the jumper is aboard the canopy keeps the aircraft's path (it would otherwise fall away from them)
		if (!m_bBoarded)
		{
			if (!m_bHolding)
			{
				ph.EnableGravity(false);
				m_bHolding = true;
			}
			return;
		}
		if (m_bHolding)
		{
			ph.EnableGravity(true);
			m_bHolding = false;
			m_fDeployedAt = Now();
		}
		if (m_fLaunchTime > 0 && !m_bLaunchStarted)
		{
			m_bLaunchStarted = true;
			m_fDeployedAt = Now();
		}
		// caught in a tree: held there, also the empty canopy once its jumper has cut away
		if (m_bCaught)
		{
			ph.SetVelocity(vector.Zero);
			ph.SetAngularVelocity(vector.Zero);
			return;
		}
		WeighJumper(timeSlice);
		// counted in simulated time, so the push is the same at any frame rate; the last step gives what is left of it
		if (IsLaunching())
		{
			float push = Math.Min(timeSlice, m_fLaunchTime - m_fLaunched);
			ph.ApplyImpulse(m_vLaunchAccel * (ph.GetMass() * push));
			m_fLaunched += timeSlice;
		}
		ApplyDrag(ph, timeSlice);
		AlignCanopy(ph, GetOwner());
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!HasLoad())
			return;
		// cargo: once attached to its load on this machine, the canopy is put on top of it here too (see PlaceOnLoad)
		if (!m_bJumper && !m_bPlacedOnLoad)
		{
			IEntity load = GetLoad();
			if (load && owner.GetParent() == load)
				PlaceOnLoad(load);
		}
		// a machine that receives the canopy packed hides it too (the open flag only reports changes)
		if (!m_bPackedChecked)
		{
			m_bPackedChecked = true;
			if (!IsOpen())
				ShowCanopy(false);
			m_bArrivedOpen = m_bOpen && m_fOpenedAt < 0;
			m_bArrivedDown = m_bLanded && m_fCollapseStart < 0;
			ShowStreamedState();
		}
		UpdateAnimation(timeSlice);
		// the canopy's animation writes the bones too
		if (m_bClothAway)
			ScaleCloth(false);
		if (m_bJumper)
			UpdateHarness();
		else if (IsOpen())
			UpdateSlings(GetLoad());
		// jumper on their own machine: get into the seat once the canopy is theirs
		if (m_bJumper && !m_bBoarded && !m_bLanded && !m_bLandSent)
			Board();
		// a canopy given to the jumper's machine can arrive with its physics asleep there; the simulate step (which
		// starts it) is not called for a sleeping body, so it is woken here, every frame it is found asleep in flight
		if (m_bJumper && !m_bLanded && !m_bLandSent && Simulates())
		{
			Physics own = GetOwner().GetPhysics();
			if (own && !own.IsActive())
				own.SetActive(ActiveState.ACTIVE);
		}
		if (Replication.IsServer())
			UpdatePack();
		// landed: the jumper's machine keeps trying until they are out (getting out can be refused for a moment)
		if (m_bLandSent || m_bLanded)
		{
			UpdateCollapse();
			if (m_bJumper && Now() - m_fExitAskedAt > 1)
				LetJumperOut();
			return;
		}
		// server: a jumper who never got aboard is not left with a canopy flying off empty: soon when still in the
		// aircraft's seat (they can be sent again); one already out of it is falling, and gets much longer to reach it
		if (Replication.IsServer() && !m_bWasAboard)
			m_bWasAboard = JumperAboard();
		if (m_bJumper && !m_bWasAboard && !m_bCut && Replication.IsServer() && !m_bAborted && m_fLandAskedAt < 0 && HasGivenUp())
		{
			m_bAborted = true;
			Print(string.Format("ZEL_ParachuteComponent: %1 did not get into the canopy within %2 s; canopy removed", GetLoad(), BoardWait()), LogLevel.WARNING);
			SCR_EntityHelper.DeleteEntityAndChildren(GetOwner());
			return;
		}
		if (!Simulates())
			return;
		Physics ph = Body();
		if (!ph)
			return;
		// a jumper's canopy does nothing until they are aboard (it holds the aircraft's path)
		if (m_bJumper && !m_bBoarded)
			return;
		if (m_bJumper)
		{
			UpdateCutKey(timeSlice);
			// getting out can be refused for a moment
			if (m_bCut && !JumperAboard())
				KeepHeight();
			if (m_bCut && JumperAboard())
			{
				m_vCutAt = GetLoad().GetOrigin();
				if (Now() - m_fExitAskedAt > 0.5)
					DropJumper();
			}
		}
		if (!m_bJumper)
		{
			ApplyDrag(ph, timeSlice);
			// cargo hangs under its canopy as one: the load is turned with the canopy against the airflow (upright
			// until it opens, then leaning back at most m_fMaxTilt while the aircraft's speed bleeds off), not left
			// to tumble under it
			IEntity cargo = GetLoad();
			// not once it is down to the ground, or has come down and stopped (on a roof or a tree, also when it still
			// slides there): the contact settles it
			float climb = ph.GetVelocity()[1];
			if (climb < -2)
				m_bCargoFell = true;
			if (cargo && !m_bLanded && !m_bLandSent && (!m_bCargoFell || climb < -1) && HeightAboveGround() > m_fLandHeight + 1 && ph.GetVelocity().Length() > 1)
				AlignCanopy(ph, cargo);
		}

		float now = Now();
		vector v = ph.GetVelocity();
		// coming down into a tree: the seated jumper has no collision, so the canopy is stopped here
		if (m_bJumper && !m_bCaught && !m_bCut && IsOpen() && v[1] < 0 && PlayerJumps() && InTree())
			Catch(ph);
		if (m_bCaught && (m_bCut || HangCaught()))
			return;

		// landed: near the ground, or (a roof, a mast) not coming down any more
		bool low = HeightAboveGround() < m_fLandHeight;
		// cargo comes down up to 15 m/s: within the next frame or two counts as down, or it hits the ground at full speed at a low frame rate
		if (!m_bJumper && v[1] < 0)
			low = HeightAboveGround() < Math.Max(m_fLandHeight, -v[1] * Math.Clamp(timeSlice * 2, 0.03, 0.3));
		// launched: not down before the push has begun, nor while going up (a parked aircraft's seat is near the ground);
		// launched downwards out of an inverted aircraft, the ground counts at once
		if (m_fLaunchTime > 0 && !m_bLaunchStarted)
			return;
		if (low && m_fLaunchTime > 0 && v[1] > -1)
			low = now - m_fDeployedAt > m_fLaunchTime + 1;
		bool still = m_fDeployedAt >= 0 && now - m_fDeployedAt > OpenTime() + 1 && Math.AbsFloat(v[1]) < 0.3;
		if (still)
		{
			if (m_fStillSince < 0)
				m_fStillSince = now;
		}
		else
			m_fStillSince = -1;
		if (!low && !(m_fStillSince >= 0 && now - m_fStillSince > 1))
			return;

		m_bLandSent = true;
		LetJumperOut();
		if (Replication.IsServer())
			Land();
		else
		{
			// stopped here at once: until the server's answer it would go on down, through the roof it landed on
			StopCanopy();
			Rpc(RpcAsk_Landed);
		}
	}

	override void OnPostInit(IEntity owner)
	{
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));
		BindAnimation(owner);
		SetEventMask(owner, EntityEvent.FRAME | EntityEvent.SIMULATE);
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(RemoveCanopy);
		GetGame().GetCallqueue().Remove(OpenAsked);
		GetGame().GetCallqueue().Remove(CheckLanded);
		PutRucksackBack();
	}
}

//------------------------------------------------------------------------------------------------
//! "Cut away" at a parachute's seat, for its jumper (gamepads, and the key's reminder on screen)
class R3D_CutAwayAction : ScriptedUserAction
{
	protected ZEL_ParachuteComponent m_Chute;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Chute = ZEL_ParachuteComponent.Cast(pOwnerEntity.FindComponent(ZEL_ParachuteComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Chute && m_Chute.CanCutAway() && m_Chute.IsJumper(user);
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_CutAway";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// sent to every machine; only the jumper's own acts on it
		if (m_Chute && m_Chute.IsJumper(pUserEntity))
			m_Chute.CutAway();
	}
}
