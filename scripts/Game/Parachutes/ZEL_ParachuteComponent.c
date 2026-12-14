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
//!   for cargo; positions reach the others through NwkPlaneMovementComponent on the canopy and on the cargo prefabs
//! - the jumper boards on their own machine, from replicated state (not a one-off message, which could arrive before
//!   the canopy exists there)
//! - on landing the simulating machine lets its jumper out and tells the server, which collapses and removes the canopy
class ZEL_ParachuteComponentClass : ScriptGameComponentClass {}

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

	[Attribute("10", UIWidgets.EditBox, "Seconds the empty canopy stays after landing", category: "Landing")]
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

	[Attribute("1.2", UIWidgets.EditBox, "A jumper's canopy: how fast (1/s) it turns to hang against the airflow, overhead in still air (0: left to the drag's own torque, which swings it about the centre of mass)", category: "Canopy")]
	protected float m_fAlignRate;

	[Attribute("35", UIWidgets.EditBox, "A jumper's canopy: most it leans from overhead, degrees (it trails back while the aircraft's speed bleeds off)", category: "Canopy")]
	protected float m_fMaxTilt;

	[Attribute("0.7", UIWidgets.EditBox, "Drag area of the load falling with the canopy packed, m2 (a jumper in free fall about 0.7: about 50 m/s)", category: "Canopy")]
	protected float m_fPackedArea;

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
	static IEntity DeployAt(notnull IEntity load, ResourceName canopyPrefab, float openAfter, vector transform[4], vector velocity)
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
		chute.HangLoad(load, openAfter, velocity);
		return canopy;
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
			Physics loadPhysics = load.GetPhysics();
			if (loadPhysics)
				m_fLoadMass = loadPhysics.GetMass();
			// a character weighs in with their kit; its physics is off while seated
			if (m_fLoadMass < 1)
				m_fLoadMass = 110;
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
				lp.SetActive(ActiveState.ACTIVE);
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
		if (access.IsGettingIn() || now - m_fBoardAskedAt < 1)
			return;
		m_fBoardAskedAt = now;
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
		if (m_bOpen)
			return;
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
		if (show)
			GetOwner().SetFlags(EntityFlags.VISIBLE, false);
		else
			GetOwner().ClearFlags(EntityFlags.VISIBLE, false);
		SetPackedCollision(!show);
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
		if (m_bJumper)
		{
			vector pos = GetOwner().GetOrigin();
			return pos[1] - GroundBelow(pos);
		}
		IEntity load = GetLoad();
		if (!load)
			return 0;
		vector mins, maxs;
		load.GetWorldBounds(mins, maxs);
		return mins[1] - GroundBelow(load.GetOrigin());
	}

	//------------------------------------------------------------------------------------------------
	//! The canopy's drag on the falling body, at the canopy (above the load: it hangs, and swings back under).
	//! A jumper's canopy applies it as a force in the physics step; cargo, whose canopy has no body of its own, as an
	//! impulse per frame.
	protected void ApplyDrag(Physics ph, float timeSlice, bool asImpulse)
	{
		// the machine that simulates it times the opening (the server's spawn time is not shared)
		if (m_fDeployedAt < 0)
			m_fDeployedAt = Now();
		if (!m_bOpen && m_fOpenAfter > 0 && Now() - m_fDeployedAt >= m_fOpenAfter)
			OpenHere();
		if (m_bOpen && m_fOpenedAt < 0)
			m_fOpenedAt = Now();
		// packed: the falling body's own drag, low on the load; opening: the canopy's area grows, high above it
		float area = m_fPackedArea;
		vector centre = GetOwner().GetOrigin();
		if (m_fOpenedAt >= 0)
		{
			float open = 1;
			if (m_fOpenTime > 0)
				open = Math.Clamp((Now() - m_fOpenedAt) / m_fOpenTime, 0, 1);
			area = Math.Max(m_fPackedArea, m_fArea * m_fAreaScale * (m_fStartArea + (1 - m_fStartArea) * open * open));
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
			float drag = 0.5 * rho * speed * speed * m_fDragCoefficient * area;
			// no more than stops the flow in one step: stable at any frame time
			float dt = Math.Max(timeSlice, 0.001);
			drag = Math.Min(drag, ph.GetMass() * speed / dt);
			vector force = flow * (-drag / speed);
			if (asImpulse)
				ph.ApplyImpulseAt(centre, force * dt);
			else if (m_bJumper && m_fAlignRate > 0)
				ph.ApplyForce(force);	// AlignCanopy turns it: no lever about the centre of mass to swing it
			else
				ph.ApplyForceAt(centre, force);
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
		ApplyDrag(ph, timeSlice, false);
		AlignCanopy(ph);
	}

	//! A jumper's canopy turns smoothly to hang against the airflow (no pendulum about the jumper): trailing back just
	//! after it opens at the aircraft's speed, then overhead; the jumper is held upright until it opens. It turns about
	//! the centre of mass (the prefab's, between jumper and canopy), so the jumper swings under the canopy.
	protected void AlignCanopy(Physics ph)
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
		vector up = GetOwner().GetWorldTransformAxis(1);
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
		}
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
		// server: a jumper who never got aboard (still in the aircraft) is not left with a canopy flying off empty
		if (m_bJumper && Replication.IsServer() && !m_bAborted && Now() - m_fDeployedAt > 4 && !JumperAboard())
		{
			m_bAborted = true;
			Print(string.Format("ZEL_ParachuteComponent: %1 did not get into the canopy within 4 s; canopy removed", GetLoad()), LogLevel.WARNING);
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
		if (!m_bJumper)
			ApplyDrag(ph, timeSlice, true);

		// landed: near the ground, or (a roof, a tree) not coming down any more
		float now = Now();
		vector v = ph.GetVelocity();
		bool low = HeightAboveGround() < m_fLandHeight;
		bool still = m_fDeployedAt >= 0 && now - m_fDeployedAt > m_fOpenTime + 1 && Math.AbsFloat(v[1]) < 0.3;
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
			Rpc(RpcAsk_Landed);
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
			y = GroundBelow(pos);
		return Math.Max(y, GroundBelow(pos));
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_Landed()
	{
		Land();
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
		GetGame().GetCallqueue().CallLater(RemoveCanopy, m_fRemoveDelay * 1000);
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
		m_vPivotHere[1] = m_vPivotHere[1] - Math.Clamp(origin[1] - GroundBelow(origin), 0, 5);
		if (!m_sCollapseBone.IsEmpty())
		{
			Animation anim = canopy.GetAnimation();
			if (anim)
				m_iCollapseBone = anim.GetBoneIndex(m_sCollapseBone);
			if (m_iCollapseBone < 0)
			{
				Print("ZEL_ParachuteComponent: no bone " + m_sCollapseBone + " to collapse the canopy", LogLevel.WARNING);
				return;
			}
			anim.GetBoneMatrix(m_iCollapseBone, m_aCollapseRest);
		}
		else
			canopy.GetLocalTransform(m_aCollapseRest);
		m_fCollapseStart = Now();
	}

	protected void UpdateCollapse()
	{
		if (m_fCollapseStart < 0 || m_bCollapsed)
			return;
		float k = Math.Clamp((Now() - m_fCollapseStart) / m_fCollapseTime, 0, 1);
		if (k >= 1)
			m_bCollapsed = true;
		// it leans slowly, then flops down; it crumples as it goes
		float angle = m_fCollapseTilt * Math.DEG2RAD * k * k;
		float ease = k * (2 - k);
		float scale = 1 + (m_fCollapseScale - 1) * ease;
		float flat = 1 + (m_fCollapseFlatten - 1) * ease;
		vector tip[4];
		CollapseMatrix(angle, scale, flat, tip);
		IEntity canopy = GetOwner();
		vector res[4];
		if (m_iCollapseBone >= 0)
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
		SetEventMask(owner, EntityEvent.FRAME | EntityEvent.SIMULATE);
	}

	override void OnDelete(IEntity owner)
	{
		GetGame().GetCallqueue().Remove(RemoveCanopy);
	}
}
