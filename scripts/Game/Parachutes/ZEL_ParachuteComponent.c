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
class ZEL_ParachuteComponentClass : ScriptGameComponentClass {}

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

class ZEL_ParachuteComponent : ScriptGameComponent
{
	[Attribute("1.0", UIWidgets.EditBox, "Drag coefficient of the open canopy", category: "Canopy")]
	protected float m_fDragCoefficient;

	[Attribute("75", UIWidgets.EditBox, "Canopy area, m2 (a personnel round canopy about 75: about 5.5 m/s with 140 kg)", category: "Canopy")]
	protected float m_fArea;

	[Attribute("0 8 0", UIWidgets.EditBox, "Where the drag acts, local to the canopy entity (for a jumper the canopy origin is the seat; for cargo the top of the load)", category: "Canopy")]
	protected vector m_vCanopyCentre;

	[Attribute("2.5", UIWidgets.EditBox, "Seconds from release to fully open (the area grows over this time)", category: "Canopy")]
	protected float m_fOpenTime;

	[Attribute("0.05", UIWidgets.EditBox, "Share of the area at release (the pilot chute and the bag)", category: "Canopy")]
	protected float m_fStartArea;

	[Attribute("0.8", UIWidgets.EditBox, "Height above ground at which the load counts as landed, m (the jumper's seat, the bottom of cargo)", category: "Landing")]
	protected float m_fLandHeight;

	[Attribute("2", UIWidgets.EditBox, "Seconds the collapsed canopy stays on the ground before it is removed (counted from the end of the collapse)", category: "Landing")]
	protected float m_fRemoveDelay;

	[Attribute("2.5", UIWidgets.EditBox, "Seconds the canopy takes to fall over and collapse after landing (0: it stays as it is)", category: "Landing")]
	protected float m_fCollapseTime;

	[Attribute("80", UIWidgets.EditBox, "Degrees the canopy tips over downwind as it collapses", category: "Landing")]
	protected float m_fCollapseTilt;

	[Attribute("0.6", UIWidgets.EditBox, "Size of the collapsed canopy against the open one (it crumples toward the load)", category: "Landing")]
	protected float m_fCollapseScale;

	[Attribute("0.3", UIWidgets.EditBox, "Height of the collapsed canopy against the tipped-over one (the air goes out: it lies flat on the ground)", category: "Landing")]
	protected float m_fCollapseFlatten;

	[Attribute("", UIWidgets.EditBox, "Root bone of the canopy's rig, tipped over to collapse it; empty: the whole canopy entity is tipped (a canopy without a rig)", category: "Landing")]
	protected string m_sCollapseBone;

	[Attribute("0 0 0", UIWidgets.EditBox, "Point the canopy tips over about, local to the canopy entity (its height measured from the ground below the canopy's origin)", category: "Landing")]
	protected vector m_vCollapsePivot;

	[Attribute("2", UIWidgets.EditBox, "Angular damping that keeps the load from spinning", category: "Canopy")]
	protected float m_fSpinDamping;

	[Attribute("1.2", UIWidgets.EditBox, "How fast (1/s) the canopy with its jumper or cargo turns to hang against the airflow, overhead in still air (0: left to the drag's own torque, which swings it about the centre of mass)", category: "Canopy")]
	protected float m_fAlignRate;

	[Attribute("35", UIWidgets.EditBox, "Most the canopy with its jumper or cargo leans from overhead, degrees (it trails back while the aircraft's speed bleeds off)", category: "Canopy")]
	protected float m_fMaxTilt;

	[Attribute("8", UIWidgets.EditBox, "Animated canopy: wind speed (m/s) at which the billow is at its liveliest (the graph's Wind variable goes 0..1)", category: "Animation")]
	protected float m_fGustWind;

	[Attribute("0", UIWidgets.EditBox, "Animated canopy: height of the canopy's origin above the ground that the collapse animation was made for, m (the canopy is lowered by the difference as it collapses)", category: "Animation")]
	protected float m_fCollapseGround;

	[Attribute("0.7", UIWidgets.EditBox, "Drag area of the load falling with the canopy packed, m2 (a jumper in free fall about 0.7: about 50 m/s)", category: "Canopy")]
	protected float m_fPackedArea;

	[Attribute("0", UIWidgets.EditBox, "Most one canopy carries, kg: heavier cargo gets a cluster (0: the aircraft's own mass per canopy)", category: "Canopy")]
	protected float m_fMaxLoad;

	[Attribute("85", UIWidgets.EditBox, "Weight of a jumper without their equipment, kg. What they carry at the time is added, so a heavier load comes down faster", category: "Canopy")]
	protected float m_fJumperMass;

	[RplProp()]
	protected float m_fOpenAfter = -1;			// s after release to open by itself (static line, cargo); -1 waits for Open()
	[RplProp(onRplName: "OnOpenChanged")]
	protected bool m_bOpen;

	[RplProp()]
	protected RplId m_LoadId = RplId.Invalid();	// the jumper or the cargo
	[RplProp()]
	protected bool m_bJumper;					// the load is a character riding in the canopy's seat
	[RplProp()]
	protected float m_fLoadMass;				// kg, a jumper's weight added to the canopy's own while it flies
	[RplProp()]
	protected float m_fAreaScale = 1;
	[RplProp()]
	protected vector m_vStartVelocity;		// the aircraft's velocity at the exit, for the machine the canopy is given to
	[RplProp()]
	protected vector m_vLaunchAccel;			// launched (R3D_CanopyLaunch): world, m/s2
	[RplProp()]
	protected float m_fLaunchTime;				// s; 0: not launched
	[RplProp()]
	protected float m_fLaunchPackedArea;
	[RplProp()]
	protected float m_fOpenMaxSpeed;
	[RplProp()]
	protected float m_fOpenAnywayBelow;
	[RplProp()]
	protected float m_fLaunchOpenTime = -1;
	protected float m_fLaunched;				// s of the push applied so far, where it is simulated
	protected float m_fWeighIn;					// s until the jumper is weighed again
	[RplProp()]
	protected bool m_bCut;						// the jumper has cut away: the canopy drifts off empty
	protected bool m_bCaught;					// jumper's machine: hanging from a tree
	protected bool m_bCaughtHint;
	protected vector m_vCutAt;					// where the jumper was when they came free
	protected float m_fFreeAt = -1;				// when they came free (-2: their height has been seen to)
	protected float m_fCutHeld;					// s the cut-away key has been held
	protected float m_fCutKeyUp;				// s it has been up since boarding (the eject key is the same one)
	protected bool m_bLaunchStarted;			// where it is simulated: boarded, and the push has begun
	protected bool m_bBoardFromSeat;			// the last boarding request was made from a seat in the aircraft
	protected bool m_bStartVelocitySet;			// clustered canopies: a heavy load gets several (cargo)
	[RplProp(onRplName: "OnLandedChanged")]
	protected bool m_bLanded;

	protected IEntity m_Load;					// server: the load itself (also when it has no RplComponent, in single player)
	protected int m_iRemoveTries;
	protected float m_fExitAskedAt = -10;

	protected RplComponent m_Rpl;
	protected float m_fOwnMass = -1;
	protected float m_fDeployedAt = -1;			// world time, s, on the machine that simulates it
	protected float m_fOpenedAt = -1;			// world time, s, on the machine that simulates it
	protected float m_fStillSince = -1;
	protected bool m_bBoarded;					// jumper's machine: they got in
	protected float m_fBoardAskedAt = -10;
	protected int m_iBoardTries;
	protected bool m_bLandSent;
	protected bool m_bMassSet;
	protected bool m_bHolding;					// gravity off until the jumper is aboard
	protected int m_iSavedLayer = -1;			// collision layers while packed (none)
	protected bool m_bPackedChecked;
	protected bool m_bAborted;
	protected float m_fCollapseStart = -1;		// world time, s, on this machine
	protected bool m_bCollapsed;
	protected vector m_vCollapseDir;			// downwind, level, local to the canopy
	protected int m_iCollapseBone = -1;
	protected vector m_aCollapseRest[4];		// the bone's rest pose in the model, or the canopy's local transform
	protected vector m_vPivotHere;				// the pivot on this machine (a jumper's: on the ground where they landed)

	// Animated canopy (a rig with the Open / Wind / Collapse graph variables): each machine drives its own copy
	static const string ANIM_VAR_OPEN = "Open";			// 0 packed .. 1 full: scrubs the opening clip
	static const string ANIM_VAR_WIND = "Wind";			// 0 calm .. 1 gusty: blends the two billow loops
	static const string ANIM_VAR_COLLAPSE = "Collapse";	// 0 flying .. 1 on the ground: scrubs the collapse clip
	protected AnimationControllerComponent m_AnimCtrl;
	protected int m_iVarOpen = -1;
	protected int m_iVarWind = -1;
	protected int m_iVarCollapse = -1;
	protected float m_fAnimOpenedAt = -1;		// world time, s, on this machine
	protected int m_iAnimBindTries;
	protected bool m_bArrivedOpen;				// it was already open / already down when it reached this machine
	protected bool m_bArrivedDown;
	protected float m_fCollapseAskedAt = -1;	// landed while the graph was not ready yet, s
	protected bool m_bCargoFell;				// the cargo has started coming down (it leaves the aircraft level)
	protected bool m_bAnimOpenSettled;			// it reached this machine already open: shown full, no opening played
	protected float m_fAnimWind;
	protected vector m_vAnimLastPos;
	protected bool m_bAnimLastPosSet;
	protected vector m_vCollapseUp;				// world: the ground's normal where the canopy comes to lie
	protected vector m_vCollapseToZ;			// world: where the canopy's Z points once it has turned for the collapse
	protected float m_fShownOpen = -1;			// last values given to the graph
	protected float m_fShownWind = -1;
	protected float m_fShownCollapse = -1;
	protected float m_fCollapseDrop;			// m the canopy is lowered so the cloth lies on the ground here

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

	//! Seconds the canopy takes to fill
	protected float OpenTime()
	{
		if (m_fLaunchOpenTime >= 0)
			return m_fLaunchOpenTime;
		return m_fOpenTime;
	}

	//! Where the jumper is simulated: still being pushed out of the aircraft
	protected bool IsLaunching()
	{
		return m_bLaunchStarted && m_fLaunched < m_fLaunchTime;
	}

	//! Launched at speed: the canopy waits until the airflow has slowed the jumper down, unless the ground is near
	protected bool MayOpen(Physics ph)
	{
		if (m_fOpenMaxSpeed <= 0)
			return true;
		if ((ph.GetVelocity() + WindVector()).Length() <= m_fOpenMaxSpeed)
			return true;
		return ph.GetVelocity()[1] < 0 && HeightAboveGround() < m_fOpenAnywayBelow;
	}

	//! kg one canopy carries (0: not set)
	float GetMaxLoad()
	{
		return m_fMaxLoad;
	}

	float GetAreaScale()
	{
		return m_fAreaScale;
	}

	//! Server: a cluster of canopies, as for a heavy load (the area times this; at least 1)
	void SetAreaScale(float scale)
	{
		if (!Replication.IsServer())
			return;
		m_fAreaScale = Math.Max(scale, 1);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	//! Server: take on the load
	protected void HangLoad(IEntity load, float openAfter, vector velocity)
	{
		IEntity canopy = GetOwner();
		m_fOpenAfter = openAfter;
		m_bOpen = openAfter == 0;
		if (m_bOpen)
			m_fOpenedAt = Now();
		ShowCanopy(m_bOpen);
		m_Load = load;
		RplComponent loadRpl = RplComponent.Cast(load.FindComponent(RplComponent));
		if (loadRpl)
			m_LoadId = loadRpl.Id();
		m_bJumper = ChimeraCharacter.Cast(load) != null;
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
			PlaceOnLoad(load);
			Physics lp = load.GetPhysics();
			if (lp)
			{
				lp.SetActive(ActiveState.ACTIVE);
				// more than one canopy carries: a cluster
				if (m_fMaxLoad > 0)
					m_fAreaScale = Math.Max(lp.GetMass() / m_fMaxLoad, 1);
			}
		}
		m_fDeployedAt = Now();
		Replication.BumpMe();
		// an AI jumper (or one with no player) boards on the server, which simulates it
		if (m_bJumper && (!m_Rpl || m_Rpl.IsOwner()))
			Board();
	}

	//! Cargo: the canopy sits on top of its load, centred. Every machine sets this itself once the canopy is attached
	//! there: the attachment replicates but kept, on each other machine, wherever the canopy happened to be against its
	//! copy of the load at that moment (the load drawn a little behind, so the canopy rode ahead of it all the way down).
	protected bool m_bPlacedOnLoad;
	protected void PlaceOnLoad(IEntity load)
	{
		IEntity canopy = GetOwner();
		vector mins, maxs;
		load.GetBounds(mins, maxs);
		vector local[4];
		Math3D.MatrixIdentity4(local);
		local[3] = Vector(0, maxs[1], 0);
		canopy.SetLocalTransform(local);
		canopy.Update();
		m_bPlacedOnLoad = true;
	}

	//------------------------------------------------------------------------------------------------
	protected float Now()
	{
		return GetOwner().GetWorld().GetWorldTime() / 1000.0;
	}

	protected IEntity GetLoad()
	{
		if (m_Load)
			return m_Load;
		if (!m_LoadId.IsValid())
			return null;
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(m_LoadId));
		if (!rpl)
			return null;
		return rpl.GetEntity();
	}

	protected bool m_bWasAboard;				// server: the jumper has been in the seat
	static const float LEAVE_SEAT_WITHIN = 3;	// s: later than this nobody is taken out of the aircraft's seat any more
	static const float BOARD_WAIT = 8;			// s the server waits for a jumper still in the aircraft (longer: a slow connection)
	static const float BOARD_WAIT_LAUNCH = 4;	// s the same for an ejection seat, which can then be used again
	static const float CALLED_OFF_WAIT = 3;		// s from telling the jumper's machine to stay seated to taking the canopy away
	[RplProp()]
	protected bool m_bCalledOff;				// nobody leaves a seat for this canopy any more
	protected float m_fCalledOffAt = -1;		// server: s
	static const float BOARD_WAIT_OUT = 25;		// s for one already out of it
	protected float m_fFirstTryAt = -1;			// jumper's machine: s, first try to get in

	//! Server: this canopy waits for its jumper no longer. One still in the aircraft's seat is first told to stay there:
	//! their machine may be about to leave it.
	protected bool HasGivenUp()
	{
		float now = Now();
		bool seated = IsInOtherSeat();
		if (m_fCalledOffAt >= 0)
		{
			if (seated)
				return now - m_fCalledOffAt > CALLED_OFF_WAIT;
			// they had left it already: falling, so the canopy goes on waiting
			m_fCalledOffAt = -1;
			m_bCalledOff = false;
			Replication.BumpMe();
			return false;
		}
		if (now - m_fDeployedAt <= BoardWait())
			return false;
		if (!seated)
			return true;
		m_fCalledOffAt = now;
		m_bCalledOff = true;
		Replication.BumpMe();
		return false;
	}

	//! The jumper sits somewhere else than in this canopy
	protected bool IsInOtherSeat()
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(GetLoad());
		return c && c.GetCompartmentAccessComponent() && c.GetCompartmentAccessComponent().GetCompartment() && !JumperAboard();
	}

	//! Server: s until the canopy of a jumper who does not get in is taken away
	protected float BoardWait()
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(GetLoad());
		if (!c || !c.GetCharacterController() || c.GetCharacterController().IsDead())
			return 4;
		if (!c.GetCompartmentAccessComponent() || !c.GetCompartmentAccessComponent().GetCompartment())
			return BOARD_WAIT_OUT;
		if (m_fLaunchTime > 0)
			return BOARD_WAIT_LAUNCH;
		return BOARD_WAIT;
	}

	//! Server: made for somebody who has not got into it yet
	bool IsWaitingForJumper()
	{
		return m_bJumper && !m_bWasAboard && !m_bCut && !m_bAborted && !JumperAboard();
	}

	//! The jumper sits in this canopy (as every machine sees the replicated seat)
	bool JumperAboard()
	{
		ChimeraCharacter c = ChimeraCharacter.Cast(GetLoad());
		if (!c || !c.GetCompartmentAccessComponent())
			return false;
		BaseCompartmentSlot seat = c.GetCompartmentAccessComponent().GetCompartment();
		return seat && seat.GetOwner() == GetOwner();
	}

	//! True while a load hangs below and it has not landed
	bool IsFlying()
	{
		return HasLoad() && !m_bLanded;
	}

	protected bool HasLoad()
	{
		return m_Load || m_LoadId.IsValid();
	}

	//! The body that falls: the canopy for a jumper, the load for cargo
	protected Physics Body()
	{
		if (m_bJumper)
			return GetOwner().GetPhysics();
		IEntity load = GetLoad();
		if (!load)
			return null;
		return load.GetPhysics();
	}

	//! This machine simulates the falling body
	protected bool Simulates()
	{
		if (m_bJumper)
			return !m_Rpl || m_Rpl.IsOwner();
		IEntity load = GetLoad();
		if (!load)
			return false;
		RplComponent loadRpl = RplComponent.Cast(load.FindComponent(RplComponent));
		return !loadRpl || loadRpl.IsOwner();
	}

	//------------------------------------------------------------------------------------------------
	//! Kilograms hanging under a jumper's canopy: the jumper and everything they carry now
	protected float JumperMass(IEntity jumper)
	{
		float mass = m_fJumperMass;
		if (!jumper)
			return mass;
		SCR_InventoryStorageManagerComponent inventory = SCR_InventoryStorageManagerComponent.Cast(jumper.FindComponent(SCR_InventoryStorageManagerComponent));
		if (inventory && inventory.GetCharacterStorage() && inventory.GetCharacterStorage().GetWeaponStorage())
			mass += Math.Max(inventory.GetTotalWeightOfAllStorages(), 0);
		return mass;
	}

	//! Where it is simulated: equipment dropped or taken on the way down counts within a second
	protected void WeighJumper(float timeSlice)
	{
		if (m_bCut)
			return;
		m_fWeighIn -= timeSlice;
		if (m_fWeighIn > 0)
			return;
		m_fWeighIn = 1;
		IEntity jumper = GetLoad();
		if (!jumper)
			return;
		float mass = JumperMass(jumper);
		if (Math.AbsFloat(mass - m_fLoadMass) < 0.1)
			return;
		m_fLoadMass = mass;
		ApplyMass();
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyMass()
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return;
		if (m_fOwnMass < 0)
			m_fOwnMass = ph.GetMass();
		ph.SetMass(m_fOwnMass + m_fLoadMass);
		m_bMassSet = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Jumper's machine: into the canopy's seat
	protected void Board()
	{
		IEntity load = GetLoad();
		if (!load)
			return;
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(load.FindComponent(SCR_CompartmentAccessComponent));
		if (!access)
			return;
		BaseCompartmentSlot current = access.GetCompartment();
		if (current && current.GetOwner() == GetOwner())
		{
			m_bBoarded = true;
			return;
		}
		// still seated in the aircraft: out of that seat at the canopy first (in the same frame, so not falling yet)
		bool inOther = current != null;
		// the character is controlled where it is owned: board only there
		RplComponent loadRpl = RplComponent.Cast(load.FindComponent(RplComponent));
		if (loadRpl && !loadRpl.IsOwner())
			return;
		BaseCompartmentManagerComponent seats = BaseCompartmentManagerComponent.Cast(GetOwner().FindComponent(BaseCompartmentManagerComponent));
		if (!seats)
			return;
		// a request is in progress (getting in takes a moment): ask again only after a second
		float now = Now();
		// too late to leave the aircraft: the server is about to take this canopy away
		if (m_fFirstTryAt < 0)
			m_fFirstTryAt = now;
		if (inOther && (m_bCalledOff || now - m_fFirstTryAt > LEAVE_SEAT_WITHIN))
			return;
		float again = 1;
		// launched out of an aircraft: the first request is lost while they are still getting out of that seat, so it is
		// repeated as soon as they are out (a whole second behind at speed leaves them far from the aircraft)
		if (m_fLaunchTime > 0 && !inOther && !access.IsGettingOut())
		{
			again = 0.1;
			if (m_bBoardFromSeat)
				again = 0;
		}
		if (access.IsGettingIn() || now - m_fBoardAskedAt < again)
			return;
		m_fBoardAskedAt = now;
		m_bBoardFromSeat = inOther;
		array<BaseCompartmentSlot> slots = {};
		seats.GetCompartments(slots);
		bool asked;
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (slot.GetOccupant())
				continue;
			if (inOther)
			{
				vector exitMat[4];
				GetOwner().GetTransform(exitMat);
				access.GetOutVehicle_NoDoor(exitMat, false, true);
			}
			// straight into the seat (no walk to a door), then the normal get-in
			asked = access.GetInVehicle(GetOwner(), slot, true, -1, ECloseDoorAfterActions.INVALID, false);
			if (!asked)
				asked = access.GetInVehicle(GetOwner(), slot, true, 0, ECloseDoorAfterActions.INVALID, false);
			if (!asked)
				asked = access.MoveInVehicle(GetOwner(), slot.GetType(), false, slot);
			break;
		}
		m_iBoardTries++;
		if (m_iBoardTries <= 3)
		{
			CharacterControllerComponent ctl = CharacterControllerComponent.Cast(load.FindComponent(CharacterControllerComponent));
			Print(string.Format("ZEL_ParachuteComponent: boarding %1 (try %2): from another vehicle %3, request %4, seated now %5, falling %6, alive %7", load, m_iBoardTries, inOther, asked, access.IsInCompartment(), ctl && ctl.IsFalling(), ctl && !ctl.IsDead()));
		}
	}

	//------------------------------------------------------------------------------------------------
	//! The ripcord: open now. Call it on the jumper's machine (or the server, which passes it on to the owner).
	void Open()
	{
		if (m_bOpen || m_bLanded)
			return;
		if (Simulates())
			OpenHere();
		else if (Replication.IsServer())
			Rpc(RpcDo_Open);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void RpcDo_Open()
	{
		OpenHere();
	}

	//! On the machine that simulates it: the canopy comes out and starts to fill; the others are told through the server
	protected void OpenHere()
	{
		if (m_fOpenedAt >= 0)
			return;
		m_fOpenedAt = Now();
		ShowCanopy(true);
		if (Replication.IsServer())
		{
			m_bOpen = true;
			Replication.BumpMe();
		}
		else
			Rpc(RpcAsk_Opened);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Opened()
	{
		if (m_bOpen || m_bLanded || m_bCut || !m_CallLimit.TakeNow())
			return;
		OpenAsked();
	}

	protected ref R3D_CallLimit m_CallLimit = new R3D_CallLimit(2, 6);	// server: calls from the jumper's machine

	//! Server: the jumper's machine opened it
	protected void OpenAsked()
	{
		if (m_bOpen || m_bLanded || m_bCut)
			return;
		// launched (an ejection seat): not while it is still being pushed out
		float wait = m_fLaunchTime - (Now() - m_fDeployedAt);
		if (m_fLaunchTime > 0 && wait > 0.2)
		{
			GetGame().GetCallqueue().Remove(OpenAsked);
			GetGame().GetCallqueue().CallLater(OpenAsked, wait * 1000);
			return;
		}
		m_bOpen = true;
		ShowCanopy(true);
		Replication.BumpMe();
	}

	protected void OnOpenChanged()
	{
		ShowCanopy(m_bOpen);
		// the owner (a new one, or one that joined late) starts filling the canopy from now
		if (m_bOpen && m_fOpenedAt < 0)
			m_fOpenedAt = Now();
	}

	bool IsOpen()
	{
		return m_bOpen || m_fOpenedAt >= 0;
	}

	//! Packed, the canopy is not drawn, and its collider (the size of the open canopy) touches nothing: it would hit
	//! the aircraft's hull and tail at the door
	protected void ShowCanopy(bool show)
	{
		// launched from an ejection seat: the jumper and the launch trail hang on this entity and are in plain view, and a
		// hidden entity hides them too, so only the cloth is put away
		if (m_fLaunchTime > 0)
		{
			m_bClothAway = !show;
			// a canopy without a rig cannot put its cloth away: hidden whole, like a jumper's
			if (ScaleCloth(show) || show)
				GetOwner().SetFlags(EntityFlags.VISIBLE, false);
			else
				GetOwner().ClearFlags(EntityFlags.VISIBLE, false);
		}
		else if (show)
			GetOwner().SetFlags(EntityFlags.VISIBLE, false);
		else
			GetOwner().ClearFlags(EntityFlags.VISIBLE, false);
		SetPackedCollision(!show);
	}

	protected bool m_bClothAway;				// the cloth is shrunk away (a launched jumper's packed canopy)

	static const string CLOTH_BONE = "canopy_root";	// root of an animated canopy's rig (others name theirs in m_sCollapseBone)

	//! The rig's root bone at its full size, or shrunk to nothing
	protected bool ScaleCloth(bool full)
	{
		Animation anim = GetOwner().GetAnimation();
		if (!anim)
			return false;
		string name = m_sCollapseBone;
		if (name.IsEmpty())
			name = CLOTH_BONE;
		TNodeId bone = anim.GetBoneIndex(name);
		if (bone == -1)	// a bone id is a hash: it can be negative
			return false;
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		if (!full)
		{
			for (int i = 0; i < 3; i++)
				mat[i] = mat[i] * 0.001;
		}
		return anim.SetBoneMatrix(GetOwner(), bone, mat);
	}

	protected void SetPackedCollision(bool packed)
	{
		Physics ph = GetOwner().GetPhysics();
		if (!ph)
			return;
		if (packed)
		{
			if (m_iSavedLayer < 0)
			{
				m_iSavedLayer = ph.GetInteractionLayer();
				ph.SetInteractionLayer(0);
			}
		}
		else if (m_iSavedLayer >= 0)
		{
			ph.SetInteractionLayer(m_iSavedLayer);
			m_iSavedLayer = -1;
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Like Core's flight model: the wind vector added to the ground velocity gives the airflow
	protected vector WindVector()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetOwner().GetWorld());
		if (!world)
			return vector.Zero;
		TimeAndWeatherManagerEntity weather = world.GetTimeAndWeatherManager();
		if (!weather)
			return vector.Zero;
		vector mat[3];
		Math3D.AnglesToMatrix(Vector(weather.GetWindDirection(), 0, 0), mat);
		return weather.GetWindSpeed() * mat[2];
	}

	//! The slope of the ground (or water) around a point: its normal, from the heights 3 m to each side
	protected vector GroundNormal(vector pos)
	{
		float span = 3;
		float dx = GroundBelow(pos + Vector(span, 0, 0)) - GroundBelow(pos - Vector(span, 0, 0));
		float dz = GroundBelow(pos + Vector(0, 0, span)) - GroundBelow(pos - Vector(0, 0, span));
		vector normal = Vector(-dx, 2 * span, -dz);
		normal.Normalize();
		// steeper than cloth would lie on: no more than 35 degrees from level
		if (normal[1] < 0.82)
			return vector.Up;
		return normal;
	}

	//! Height and slope of what the cloth comes to lie on below a point: a roof or a deck when there is one, else the
	//! ground (its slope taken 4 m out, where the cloth falls: the canopy falls toward -toZ). Not trees, people or
	//! anything that moves: the cloth goes past those to the ground.
	protected float RestSurface(vector pos, vector toZ, out vector normal)
	{
		float ground = GroundBelow(pos);
		float roof = RoofBelow(pos, ground, normal);
		if (roof > ground)
			return roof;
		normal = GroundNormal(pos - toZ * 4);
		return ground;
	}

	static const float NO_ROOF_ABOVE = 120;	// m above the ground: nothing to land on up there, so nothing is traced

	//! Height and slope of a roof or a deck below a point, above the given ground height; else that ground height
	protected float RoofBelow(vector pos, float ground, out vector normal)
	{
		normal = vector.Up;
		// (a jumper still looks below: they have no collision, and a tall bridge is no less solid for it)
		if (!m_bJumper && pos[1] - ground > NO_ROOF_ABOVE)
			return ground;
		TraceParam trace = new TraceParam();
		trace.Start = pos + Vector(0, 1, 0);
		trace.End = Vector(pos[0], Math.Clamp(ground, pos[1] - 20, pos[1]) - 0.5, pos[2]);
		trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		array<IEntity> skip = {GetOwner()};
		IEntity load = GetLoad();
		if (load)
			skip.Insert(load);
		trace.ExcludeArray = skip;
		float hit = GetOwner().GetWorld().TraceMove(trace, ClothRestsOn);
		if (hit >= 1 || !trace.TraceEnt)
			return ground;
		float y = trace.Start[1] + (trace.End[1] - trace.Start[1]) * hit;
		if (y < ground + 0.3)
			return ground;
		// too steep for cloth to lie along (a pitched roof, a railing): it still lands there, lying level
		if (trace.TraceNorm[1] >= 0.82)
			normal = trace.TraceNorm;
		return y;
	}

	//! Trace filter: what holds the cloth up (passed over: trees, people, anything that moves)
	protected bool ClothRestsOn(notnull IEntity e)
	{
		if (IsTree(e) || ChimeraCharacter.Cast(e))
			return false;
		Physics ph = e.GetPhysics();
		return !ph || !ph.IsDynamic();
	}

	protected float GroundBelow(vector pos)
	{
		BaseWorld world = GetOwner().GetWorld();
		float ground = world.GetSurfaceY(pos[0], pos[2]);
		if (world.IsOcean())
			ground = Math.Max(ground, world.GetOceanHeight(pos[0], pos[2]));
		// lakes and rivers: only looked up near the ground (the lookup is not free)
		if (pos[1] - ground < 30)
		{
			vector water, waterMat[4], extents;
			EWaterSurfaceType waterType;
			if (ChimeraWorldUtils.TryGetWaterSurface(world, Vector(pos[0], ground + 0.1, pos[2]), water, waterType, waterMat, extents))
				ground = Math.Max(ground, water[1]);
		}
		return ground;
	}

	//! Height above the ground or the sea: of the jumper's seat, or of the bottom of the cargo
	protected float HeightAboveGround()
	{
		// asked for several times a frame
		float now = GetOwner().GetWorld().GetWorldTime();
		if (now != m_fHeightAt)
		{
			m_fHeightAt = now;
			m_fHeight = WorkOutHeight();
		}
		return m_fHeight;
	}
	protected float m_fHeightAt = -1;
	protected float m_fHeight;

	protected float WorkOutHeight()
	{
		if (m_bJumper)
		{
			vector pos = GetOwner().GetOrigin();
			float ground = GroundBelow(pos);
			// the seated jumper has no collision: without this they would come down through a building
			vector normal;
			ground = RoofBelow(pos, ground, normal);
			return pos[1] - ground;
		}
		IEntity load = GetLoad();
		if (!load)
			return 0;
		vector mins, maxs;
		load.GetWorldBounds(mins, maxs);
		// a roof counts for cargo too, so its canopy collapses at once there and is not first dragged over by the load
		vector under = load.GetOrigin();
		vector slope;
		return mins[1] - RoofBelow(under, GroundBelow(under), slope);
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

	//! A jumper's canopy turns smoothly to hang against the airflow (no pendulum about the jumper): trailing back just
	//! after it opens at the aircraft's speed, then overhead; the jumper is held upright until it opens. It turns about
	//! the centre of mass (the prefab's, between jumper and canopy), so the jumper swings under the canopy.
	protected void AlignCanopy(Physics ph, IEntity body)
	{
		if (m_fAlignRate <= 0)
			return;
		vector want = vector.Up;
		if (m_fOpenedAt >= 0)
		{
			vector flow = ph.GetVelocity() + WindVector();
			if (flow.Length() > 1)
			{
				want = -flow.Normalized();
				float maxTilt = m_fMaxTilt * Math.DEG2RAD;
				if (want[1] < Math.Cos(maxTilt))
				{
					vector level = Vector(want[0], 0, want[2]);
					want = vector.Up;
					if (level.Length() > 0.001)
						want = level.Normalized() * Math.Sin(maxTilt) + vector.Up * Math.Cos(maxTilt);
				}
			}
		}
		vector up = body.GetWorldTransformAxis(1);
		vector axis = Vector(up[1] * want[2] - up[2] * want[1], up[2] * want[0] - up[0] * want[2], up[0] * want[1] - up[1] * want[0]);
		float s = axis.Length();
		float angle = Math.Atan2(s, vector.Dot(up, want));
		vector turn = vector.Zero;
		if (s > 0.0001)
			turn = axis * (angle * m_fAlignRate / s);
		// its own turn about the lines stays (damped in ApplyDrag)
		vector w = ph.GetAngularVelocity();
		ph.SetAngularVelocity(turn + up * vector.Dot(w, up));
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

	//------------------------------------------------------------------------------------------------
	static const string CUT_ACTION = "R3D_ParachuteCutAway";
	static const string CUT_CONTEXT = "R3D_ParachuteContext";
	static const float CUT_HOLD = 1;			// s the key is held
	static const float CUT_REMOVE = 20;			// s until the empty canopy goes, if it has not landed by then

	bool IsJumper(IEntity user)
	{
		return m_bJumper && user && user == GetLoad();
	}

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

	protected static bool IsTree(IEntity e)
	{
		return TreeEntity.Cast(e) || BaseTree.Cast(e);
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

	//! A player hangs under this canopy. Others are not caught by trees: they could not decide to cut away, so they come
	//! down past the branches and land.
	protected bool PlayerJumps()
	{
		IEntity jumper = GetLoad();
		return jumper && GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(jumper) > 0;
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
				SCR_HintManagerComponent.ShowCustomHint("Hold Backspace (gamepad: Y) to cut away. You will fall from here.", "CAUGHT", 10, true);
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
		StopCanopy();
		StartCollapse();
		// cleaned up shortly after the collapse has finished
		GetGame().GetCallqueue().Remove(RemoveCanopy);
		GetGame().GetCallqueue().CallLater(RemoveCanopy, (Math.Max(m_fCollapseTime, 0) + m_fRemoveDelay) * 1000);
	}

	//! Every machine: the landed canopy collapses where it is, its physics stopped (the owner would keep simulating it)
	protected void StopCanopy()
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

	protected void StopRemotePlacement()
	{
		R3D_NwkPlaneMovementComponent movement = R3D_NwkPlaneMovementComponent.Cast(GetOwner().FindComponent(R3D_NwkPlaneMovementComponent));
		if (movement)
			movement.SetRemotePlacement(false);
	}

	protected void OnLandedChanged()
	{
		if (m_bLanded)
		{
			StopCanopy();
			StartCollapse();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Every machine that draws: the empty canopy falls over downwind and crumples, over m_fCollapseTime. A canopy with
	//! a rig tips its root bone (the jumper's canopy, whose body has stopped); one without tips the whole canopy (cargo,
	//! where it rides on the load). Visual only: nothing replicates, each machine plays it from the landing.
	protected void StartCollapse()
	{
		// the collider (the open canopy's shape) would stand on in the air: off on every machine, the server's too
		SetPackedCollision(true);
		if (m_fCollapseStart >= 0 || m_fCollapseTime <= 0 || System.IsConsoleApp())
			return;
		// the graph is not ready yet: started when it is (see UpdateAnimation)
		if (AwaitsGraph())
		{
			if (m_fCollapseAskedAt < 0)
				m_fCollapseAskedAt = Now();
			return;
		}
		IEntity canopy = GetOwner();
		// downwind: where the air moves (the wind vector is the airflow it adds, so against it); calm: behind the canopy
		vector dir = -WindVector();
		dir[1] = 0;
		if (dir.Length() < 1)
			dir = -canopy.GetWorldTransformAxis(2);
		vector local = canopy.VectorToLocal(dir);
		local[1] = 0;
		if (local.Length() < 0.01)
			local = "0 0 -1";
		local.Normalize();
		m_vCollapseDir = local;
		m_vPivotHere = m_vCollapsePivot;
		// on the ground below the canopy's origin (a jumper's seat, the top of the cargo): it lies flat there
		vector origin = canopy.GetOrigin();
		vector restNormal;
		float rest = RestSurface(origin, -dir.Normalized(), restNormal);
		m_vPivotHere[1] = m_vPivotHere[1] - Math.Clamp(origin[1] - rest, 0, 5);
		if (IsAnimated())
		{
			// the clip does the crumpling and falls toward the canopy's -Z: the canopy is turned so that is downwind,
			// and lowered so the cloth ends on the ground here
			m_fCollapseDrop = Math.Clamp(origin[1] - rest, 0, 8) - m_fCollapseGround;
			// a jumper's canopy has its own movement replication, which would keep putting a remote copy back where
			// it landed: it has stopped, so that is switched off here and the collapse places it on each machine
			StopRemotePlacement();
			// placed in the world from here on (cargo may have tipped over, and may still roll): from how the canopy
			// stands now to upright with its -Z downwind
			canopy.GetWorldTransform(m_aCollapseRest);
			m_vCollapseToZ = -dir.Normalized();
			// it ends lying flat on the ground it fell on: along the slope there, never standing up from it
			m_vCollapseUp = restNormal;
		}
		else if (!m_sCollapseBone.IsEmpty())
		{
			Animation anim = canopy.GetAnimation();
			if (anim)
				m_iCollapseBone = anim.GetBoneIndex(m_sCollapseBone);
			if (m_iCollapseBone == -1)
			{
				Print("ZEL_ParachuteComponent: no bone " + m_sCollapseBone + " to collapse the canopy", LogLevel.WARNING);
				return;
			}
			anim.GetBoneMatrix(m_iCollapseBone, m_aCollapseRest);
		}
		else
			canopy.GetLocalTransform(m_aCollapseRest);
		// timed from the landing, also when the graph came later: the canopy is removed on time either way
		m_fCollapseStart = Now();
		if (m_fCollapseAskedAt >= 0)
			m_fCollapseStart = m_fCollapseAskedAt;
	}

	protected void UpdateCollapse()
	{
		if (m_fCollapseStart < 0)
			return;
		if (m_bCollapsed)
		{
			// cloth on the ground stays where it fell, also when the cargo it is attached to still slides or rolls
			if (IsAnimated() && GetOwner().GetParent())
				UpdateAnimatedCollapse(1);
			return;
		}
		float k = Math.Clamp((Now() - m_fCollapseStart) / m_fCollapseTime, 0, 1);
		if (k >= 1)
			m_bCollapsed = true;
		if (IsAnimated())
		{
			UpdateAnimatedCollapse(k);
			return;
		}
		// it leans slowly, then flops down; it crumples as it goes
		float angle = m_fCollapseTilt * Math.DEG2RAD * k * k;
		float ease = k * (2 - k);
		float scale = 1 + (m_fCollapseScale - 1) * ease;
		float flat = 1 + (m_fCollapseFlatten - 1) * ease;
		vector tip[4];
		CollapseMatrix(angle, scale, flat, tip);
		IEntity canopy = GetOwner();
		vector res[4];
		if (m_iCollapseBone != -1)
		{
			// the bone's offset from its rest pose, in its own frame: rest^-1 * tip * rest
			vector tipped[4];
			Math3D.MatrixMultiply4(tip, m_aCollapseRest, tipped);
			Math3D.MatrixInvMultiply4(m_aCollapseRest, tipped, res);
			Animation anim = canopy.GetAnimation();
			if (anim)
				anim.SetBoneMatrix(canopy, m_iCollapseBone, res);
		}
		else
		{
			Math3D.MatrixMultiply4(m_aCollapseRest, tip, res);
			canopy.SetLocalTransform(res);
		}
		canopy.Update();
	}

	//! An animated canopy: turned about its own up axis toward downwind while it is still standing (the first third),
	//! and lowered to the ground as the clip brings it down
	protected void UpdateAnimatedCollapse(float k)
	{
		float turn = Math.Clamp(k * 3, 0, 1);
		turn = turn * turn * (3 - 2 * turn);
		vector res[4];
		// turned by heading, the short way round: blending the two directions would flip it when they are opposite
		vector from = m_aCollapseRest[2];
		float heading = Math.Atan2(m_vCollapseToZ[0], m_vCollapseToZ[2]) - Math.Atan2(from[0], from[2]);
		if (heading > Math.PI)
			heading -= Math.PI2;
		else if (heading < -Math.PI)
			heading += Math.PI2;
		float c = Math.Cos(heading * turn);
		float s = Math.Sin(heading * turn);
		vector forward = Vector(from[0] * c + from[2] * s, from[1] * (1 - turn), from[2] * c - from[0] * s);
		UprightBasis(vector.Lerp(m_aCollapseRest[1], m_vCollapseUp, turn), forward, m_vCollapseToZ, res);
		res[3] = m_aCollapseRest[3] - vector.Up * (m_fCollapseDrop * k * k);
		IEntity canopy = GetOwner();
		canopy.SetWorldTransform(res);
		canopy.Update();
	}

	//! Axes with the given up and, as near as that allows, the given forward (`spare` when forward runs along up)
	protected void UprightBasis(vector up, vector forward, vector spare, out vector mat[4])
	{
		if (up.Length() < 0.001)
			up = vector.Up;
		up.Normalize();
		vector z = forward - up * vector.Dot(forward, up);
		if (z.Length() < 0.01)
			z = spare - up * vector.Dot(spare, up);
		if (z.Length() < 0.01)
			z = Vector(up[1], -up[0], 0);
		z.Normalize();
		mat[0] = Cross(up, z);
		mat[1] = up;
		mat[2] = z;
	}

	protected vector Cross(vector a, vector b)
	{
		return Vector(a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]);
	}

	//------------------------------------------------------------------------------------------------
	//! The canopy has a rig and an animation graph with the Open variable (the R3D canopies); the plain ones do not
	bool IsAnimated()
	{
		return m_iVarOpen >= 0;
	}

	//! It has an animation controller whose variables could not be bound so far, and may still be. A canopy collapsed by
	//! a bone has no such graph: nothing to wait for.
	protected bool AwaitsGraph()
	{
		return !IsAnimated() && m_AnimCtrl && m_sCollapseBone.IsEmpty() && m_iAnimBindTries < 120;
	}

	protected void BindAnimation(IEntity owner)
	{
		m_AnimCtrl = AnimationControllerComponent.Cast(owner.FindComponent(AnimationControllerComponent));
		if (!m_AnimCtrl)
			return;
		m_iVarOpen = m_AnimCtrl.BindFloatVariable(ANIM_VAR_OPEN);
		m_iVarWind = m_AnimCtrl.BindFloatVariable(ANIM_VAR_WIND);
		m_iVarCollapse = m_AnimCtrl.BindFloatVariable(ANIM_VAR_COLLAPSE);
	}

	//! Every machine that draws: opening (timed from when this machine saw it open, over m_fOpenTime like the drag),
	//! the billow's liveliness from the wind and from how fast the canopy is carried sideways, and the collapse
	protected void UpdateAnimation(float timeSlice)
	{
		if (System.IsConsoleApp())
			return;
		// timed from when it opened, also while the graph is not ready
		float now = Now();
		if (IsOpen() && m_fAnimOpenedAt < 0)
			m_fAnimOpenedAt = now;
		// a copy created by replication can have its graph ready only after the first frames: bound again until it is
		if (AwaitsGraph())
		{
			m_iAnimBindTries++;
			BindAnimation(GetOwner());
			// ready (or given up on): what it was waiting to show
			if (!AwaitsGraph())
			{
				ShowStreamedState();
				if (m_bLanded)
					StartCollapse();
			}
		}
		if (!IsAnimated())
			return;
		float open = 0;
		if (m_bAnimOpenSettled)
			open = 1;
		else if (m_fAnimOpenedAt >= 0)
		{
			open = 1;
			if (OpenTime() > 0)
				open = Math.Clamp((now - m_fAnimOpenedAt) / OpenTime(), 0, 1);
		}
		float collapse = 0;
		if (m_bCollapsed)
			collapse = 1;
		else if (m_fCollapseStart >= 0 && m_fCollapseTime > 0)
			collapse = Math.Clamp((now - m_fCollapseStart) / m_fCollapseTime, 0, 1);
		// the billow only shows on a full canopy in the air: packed, opening or coming down it costs nothing
		if (open >= 1 && collapse <= 0)
			UpdateAnimWind(timeSlice);
		ShowAnimVariable(m_iVarOpen, open, m_fShownOpen);
		ShowAnimVariable(m_iVarWind, m_fAnimWind, m_fShownWind);
		ShowAnimVariable(m_iVarCollapse, collapse, m_fShownCollapse);
	}

	//! Airflow across the canopy: the wind, and the canopy's own drift (from its movement on this machine, which a
	//! remote copy has too)
	protected void UpdateAnimWind(float timeSlice)
	{
		vector pos = GetOwner().GetOrigin();
		vector vel = vector.Zero;
		if (m_bAnimLastPosSet && timeSlice > 0.0001)
			vel = (pos - m_vAnimLastPos) * (1 / timeSlice);
		m_vAnimLastPos = pos;
		m_bAnimLastPosSet = true;
		vector wind = WindVector();
		vector across = vel + wind;
		across[1] = 0;
		float want = 0;
		if (m_fGustWind > 0)
			want = Math.Clamp((wind.Length() * 0.7 + across.Length() * 0.3) / m_fGustWind, 0, 1);
		m_fAnimWind = m_fAnimWind + (want - m_fAnimWind) * Math.Clamp(timeSlice * 0.8, 0, 1);
	}

	//! A graph variable is written only when it has changed
	protected void ShowAnimVariable(int id, float value, inout float shown)
	{
		// small steps are skipped, but never the last one onto 0 or 1 (the clip's end pose)
		if (id < 0 || value == shown || (value > 0 && value < 1 && Math.AbsFloat(value - shown) < 0.0005))
			return;
		shown = value;
		m_AnimCtrl.SetFloatVariable(id, value);
	}

	//! A canopy that reaches this machine already open or already down (streamed in, or a late joiner) is shown that
	//! way at once: the opening and the collapse are only played for a change this machine saw happen
	protected void ShowStreamedState()
	{
		if (!IsAnimated() || Simulates())
			return;
		if (m_bArrivedOpen)
			m_bAnimOpenSettled = true;
		if (m_bArrivedDown && m_fCollapseStart < 0)
		{
			StopCanopy();
			StartCollapse();
			if (m_fCollapseStart >= 0)
			{
				m_bCollapsed = true;
				UpdateAnimatedCollapse(1);
			}
		}
	}

	//! Tests: what this machine's copy is showing (0..1 each; -1 when the canopy is not animated)
	float GetAnimOpen()
	{
		if (!IsAnimated())
			return -1;
		return m_AnimCtrl.GetFloatVariable(m_iVarOpen);
	}

	float GetAnimWind()
	{
		if (m_iVarWind < 0)
			return -1;
		return m_AnimCtrl.GetFloatVariable(m_iVarWind);
	}

	float GetAnimCollapse()
	{
		if (m_iVarCollapse < 0)
			return -1;
		return m_AnimCtrl.GetFloatVariable(m_iVarCollapse);
	}

	//! In the canopy's frame: turned by angle (radians) about the level axis through the pivot that tips its top
	//! downwind, scaled about the pivot, then squashed toward the ground by flat (the tipped dome would stand on edge)
	protected void CollapseMatrix(float angle, float scale, float flat, out vector mat[4])
	{
		vector d = m_vCollapseDir;
		vector axis = Vector(d[2], 0, -d[0]);	// up x downwind: turning up about it leans it downwind
		float c = Math.Cos(angle);
		float s = Math.Sin(angle);
		mat[0] = Rodrigues(vector.Right, axis, c, s) * scale;
		mat[1] = Rodrigues(vector.Up, axis, c, s) * scale;
		mat[2] = Rodrigues(vector.Forward, axis, c, s) * scale;
		for (int i = 0; i < 3; i++)
		{
			vector a = mat[i];
			a[1] = a[1] * flat;
			mat[i] = a;
		}
		vector p = m_vPivotHere;
		mat[3] = p - (mat[0] * p[0] + mat[1] * p[1] + mat[2] * p[2]);
	}

	protected static vector Rodrigues(vector v, vector axis, float c, float s)
	{
		vector cross = Vector(axis[1] * v[2] - axis[2] * v[1], axis[2] * v[0] - axis[0] * v[2], axis[0] * v[1] - axis[1] * v[0]);
		return v * c + cross * s + axis * (vector.Dot(axis, v) * (1 - c));
	}

	//! Tests: the collapse has started / finished on this machine
	bool IsCollapsing()
	{
		return m_fCollapseStart >= 0;
	}

	bool IsCollapsed()
	{
		return m_bCollapsed;
	}

	protected void RemoveCanopy()
	{
		IEntity canopy = GetOwner();
		if (!canopy)
			return;
		// a jumper still aboard (their machine missed the landing) is let out first
		SCR_BaseCompartmentManagerComponent seats = SCR_BaseCompartmentManagerComponent.Cast(canopy.FindComponent(SCR_BaseCompartmentManagerComponent));
		if (seats)
		{
			array<IEntity> occupants = {};
			seats.GetOccupants(occupants);
			if (!occupants.IsEmpty())
			{
				// a few more seconds for the jumper's machine, then the occupants are put out on the spot
				m_iRemoveTries++;
				if (m_iRemoveTries > 3)
				{
					bool allOut;
					seats.EjectRandomOccupants(1, true, allOut, true);
				}
				GetGame().GetCallqueue().CallLater(RemoveCanopy, 2000);
				return;
			}
		}
		IEntity parent = canopy.GetParent();
		if (parent)
			parent.RemoveChild(canopy, false);
		SCR_EntityHelper.DeleteEntityAndChildren(canopy);
	}

	//------------------------------------------------------------------------------------------------
	//! The frame update runs on every machine's copy, also where the canopy is a remote proxy: there it puts a cargo
	//! canopy on top of its load, hides a packed canopy and plays the landing collapse (everything else in it acts only
	//! where the canopy or the jumper is simulated)
	override event protected bool OnTicksOnRemoteProxy() { return true; };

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
		outName = "Cut away";
		return true;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		// sent to every machine; only the jumper's own acts on it
		if (m_Chute && m_Chute.IsJumper(pUserEntity))
			m_Chute.CutAway();
	}
}
