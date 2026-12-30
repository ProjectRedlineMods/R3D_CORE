class R3D_ParachuteStateClass : ScriptGameComponentClass
{
}

//! What a parachute knows: its settings, its state shared with the other machines, its load, and the ground below.
//! One parachute is one component, ZEL_ParachuteComponent, built up in layers, a file each: state, cloth, boarding, landing, and the
//! component itself, which opens and flies it. Put ZEL_ParachuteComponent on the canopy, never a layer.
class R3D_ParachuteState : ScriptGameComponent
{
	[Attribute("2.5", UIWidgets.EditBox, "Seconds from release to fully open (the area grows over this time)", category: "Canopy")]
	protected float m_fOpenTime;

	[Attribute("0", UIWidgets.EditBox, "Most one canopy carries, kg: heavier cargo gets a cluster (0: the aircraft's own mass per canopy)", category: "Canopy")]
	protected float m_fMaxLoad;

	[Attribute("85", UIWidgets.EditBox, "Weight of a jumper without their equipment, kg. What they carry at the time is added, so a heavier load comes down faster", category: "Canopy")]
	protected float m_fJumperMass;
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
	protected float m_fLaunchTime;				// s; 0: not launched
	[RplProp()]
	protected float m_fOpenMaxSpeed;
	[RplProp()]
	protected float m_fOpenAnywayBelow;
	[RplProp()]
	protected float m_fLaunchOpenTime = -1;
	protected float m_fLaunched;				// s of the push applied so far, where it is simulated
	[RplProp()]
	protected bool m_bCut;						// the jumper has cut away: the canopy drifts off empty
	protected bool m_bLaunchStarted;			// where it is simulated: boarded, and the push has begun
	[RplProp(onRplName: "OnLandedChanged")]
	protected bool m_bLanded;

	protected IEntity m_Load;					// server: the load itself (also when it has no RplComponent, in single player)
	protected int m_iRemoveTries;

	protected RplComponent m_Rpl;
	protected float m_fOwnMass = -1;
	protected float m_fDeployedAt = -1;			// world time, s, on the machine that simulates it
	protected float m_fOpenedAt = -1;			// world time, s, on the machine that simulates it
	protected bool m_bMassSet;
	protected int m_iSavedLayer = -1;			// collision layers while packed (none)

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

	//! Cargo: the canopy sits on top of its load, centred (one with slings: see R3D_ParachuteCloth). Every machine sets this itself once the canopy is attached
	//! there: the attachment replicates but kept, on each other machine, wherever the canopy happened to be against its
	//! copy of the load at that moment (the load drawn a little behind, so the canopy rode ahead of it all the way down).
	protected bool m_bPlacedOnLoad;
	protected void PlaceOnLoad(IEntity load)
	{
		IEntity canopy = GetOwner();
		vector local[4];
		Math3D.MatrixIdentity4(local);
		vector mins, maxs;
		load.GetBounds(mins, maxs);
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

	bool IsJumper(IEntity user)
	{
		return m_bJumper && user && user == GetLoad();
	}

	protected static bool IsTree(IEntity e)
	{
		return TreeEntity.Cast(e) || BaseTree.Cast(e);
	}

	protected void OnLandedChanged()
	{
		if (m_bLanded)
		{
			StopCanopy();
			StartCollapse();
		}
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

	//! See R3D_ParachuteCloth
	protected void ShowCanopy(bool show)
	{
	}

	//! See R3D_ParachuteLanding
	protected void StopCanopy()
	{
	}

	//! See R3D_ParachuteLanding
	protected void StopRemotePlacement()
	{
	}

	//! See R3D_ParachuteCloth
	protected void StartCollapse()
	{
	}
}
