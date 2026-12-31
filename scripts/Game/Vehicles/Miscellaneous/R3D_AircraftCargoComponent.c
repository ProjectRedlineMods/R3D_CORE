[ComponentEditorProps(category: "R3D/Aircraft", description: "The aircraft's load in its R3D_LoadableCargoSlot, the same on every machine (needed for cargo loading and airdrop in multiplayer)")]
class R3D_AircraftCargoComponentClass : ScriptComponentClass {}

//! The aircraft's one load, held in the R3D_LoadableCargoSlot of its SlotManagerComponent, kept the same on every machine.
//! Putting an entity in a slot only happens on the machine that does it, so the server alone loads and releases
//! (SetCargo, ReleaseCargo) and the loaded cargo's replication id goes to every machine, players who join later
//! included; each one then puts the same entity in its own copy of the slot. Read the load with GetCargo().
//! Used by R3D_LoadAircraftCargoAction and R3D_ParatroopDropComponent (airdrop). Needs an RplComponent on the aircraft.
class R3D_AircraftCargoComponent : ScriptComponent
{
	[RplProp(onRplName: "OnCargoChanged")]
	protected RplId m_CargoId = RplId.Invalid();

	protected R3D_LoadableCargoSlot m_Slot;
	protected bool m_bWatching;
	static const int CHECK_MS = 1000;	// while something is loaded: the slot is checked against the state this often

	//------------------------------------------------------------------------------------------------
	//! The cargo component of the aircraft (or of the aircraft a part belongs to), or null
	static R3D_AircraftCargoComponent Find(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		return R3D_AircraftCargoComponent.Cast(aircraft.GetRootParent().FindComponent(R3D_AircraftCargoComponent));
	}

	//! The aircraft's cargo slot (the first R3D_LoadableCargoSlot), or null
	R3D_LoadableCargoSlot GetSlot()
	{
		if (m_Slot)
			return m_Slot;
		SlotManagerComponent slots = SlotManagerComponent.Cast(GetOwner().FindComponent(SlotManagerComponent));
		if (!slots)
			return null;
		array<EntitySlotInfo> infos = {};
		slots.GetSlotInfos(infos);
		foreach (EntitySlotInfo info : infos)
		{
			m_Slot = R3D_LoadableCargoSlot.Cast(info);
			if (m_Slot)
				break;
		}
		return m_Slot;
	}

	//! What is loaded (on every machine), or null
	IEntity GetCargo()
	{
		R3D_LoadableCargoSlot slot = GetSlot();
		if (!slot)
			return null;
		return slot.GetAttachedEntity();
	}

	//------------------------------------------------------------------------------------------------
	//! Why this cargo cannot be loaded ("" when it can). Replicated cargo only (others would not be seen loaded by
	//! the other machines), and nobody inside: a vehicle with someone in it, or still simulated by a player's machine,
	//! would be moved by that machine, not by the slot.
	static string WhyNotLoadable(IEntity cargo)
	{
		if (!cargo)
			return "#R3D-UI_NothingToLoad";
		RplComponent rpl = RplComponent.Cast(cargo.FindComponent(RplComponent));
		if (!rpl || !rpl.Id().IsValid())
			return "#R3D-UI_CannotBeLoaded";
		SCR_BaseCompartmentManagerComponent seats = SCR_BaseCompartmentManagerComponent.Cast(cargo.FindComponent(SCR_BaseCompartmentManagerComponent));
		if (seats)
		{
			array<IEntity> occupants = {};
			seats.GetOccupants(occupants);
			if (!occupants.IsEmpty())
				return "#R3D-UI_EveryoneOutFirst";
		}
		// a player's machine still simulates it: the server sees that it does not own it, and that player's machine sees
		// that it does (the menu shows the reason); another player's machine cannot tell, the server still refuses
		if (Replication.IsServer() != rpl.IsOwner())
			return "#R3D-UI_EveryoneOutFirst";
		// a platform with a vehicle on it: the same for that vehicle
		R3D_PlatformCargoComponent platform = R3D_PlatformCargoComponent.On(cargo);
		if (platform && platform.GetCargo())
			return WhyNotLoadable(platform.GetCargo());
		return "";
	}

	//! Server: puts cargo in the slot, on every machine. False if not the server, no slot, already loaded, or
	//! WhyNotLoadable says no.
	bool SetCargo(IEntity cargo)
	{
		if (!Replication.IsServer() || !WhyNotLoadable(cargo).IsEmpty())
			return false;
		R3D_LoadableCargoSlot slot = GetSlot();
		if (!slot || slot.GetAttachedEntity())
			return false;
		slot.AttachEntity(cargo);
		HoldStill(cargo, true);
		m_CargoId = RplComponent.Cast(cargo.FindComponent(RplComponent)).Id();
		Replication.BumpMe();
		Watch();
		CargoChanged();
		return true;
	}

	//! Server: takes the cargo out of the slot, on every machine, and returns it (null if nothing was loaded). Where it
	//! goes next is up to the caller; its own replication carries that to the other machines.
	IEntity ReleaseCargo()
	{
		if (!Replication.IsServer())
			return null;
		R3D_LoadableCargoSlot slot = GetSlot();
		if (!slot)
			return null;
		IEntity cargo = slot.GetAttachedEntity();
		StopSlide();
		if (cargo)
		{
			slot.DetachEntity(true);
			HoldStill(cargo, false);
			GetGame().GetCallqueue().CallLater(FileResources, 200, false, cargo);
		}
		if (m_CargoId.IsValid())
		{
			m_CargoId = RplId.Invalid();
			Replication.BumpMe();
		}
		CargoChanged();
		return cargo;
	}

	//! Every machine: the load's own body rests while the slot carries it. Left on, it goes on falling by itself between
	//! two frames, ever faster, and meets the ground below at that speed.
	protected static void HoldStill(IEntity cargo, bool still)
	{
		if (!cargo || !cargo.GetPhysics())
			return;
		Physics ph = cargo.GetPhysics();
		if (still)
			ph.ChangeSimulationState(SimulationState.COLLISION);
		else if (!cargo.GetParent())	// (a vehicle may already ride on a platform again)
			ph.ChangeSimulationState(SimulationState.SIMULATION);
	}

	//! Server: arsenals and trucks find supplies by where the game has them on file, and the file does not follow a load
	//! out of a hold and down on a canopy. Called when it is let go and when it has landed.
	static void FileResources(IEntity cargo)
	{
		SCR_ResourceGrid grid = GetGame().GetResourceGrid();
		if (!cargo || !grid)
			return;
		SCR_ResourceComponent res = SCR_ResourceComponent.Cast(cargo.FindComponent(SCR_ResourceComponent));
		if (res)
		{
			grid.UnregisterResourceItem(res);
			res.FlagForProcessing();
		}
		IEntity part = cargo.GetChildren();
		while (part)
		{
			FileResources(part);
			part = part.GetSibling();
		}
	}

	//------------------------------------------------------------------------------------------------
	// The load rolling out along the floor before it is let go
	static const float RAMP_PART = 0.3;	// the last part of the way, where it goes down (or up) to the ramp's height
	[RplProp(onRplName: "OnSlideChanged")]
	protected vector m_vSlide;			// where to, from the slot (its frame)
	[RplProp(onRplName: "OnSlideChanged")]
	protected float m_fSlideTime;		// s it takes; 0: not rolling
	[RplProp(onRplName: "OnSlideChanged")]
	protected WorldTimestamp m_SlideFrom;	// server time it began: a player who joins meanwhile sees it where it is

	bool IsSliding()
	{
		return m_fSlideTime > 0;
	}

	//! Server: the load rolls out to this point (aircraft frame), gathering speed, over this many seconds, on every
	//! machine. Whoever starts it releases the load when the time is up, or stops it.
	void SlideTo(vector point, float time)
	{
		if (!Replication.IsServer() || !GetCargo() || time <= 0)
			return;
		m_vSlide = point - GetOwner().CoordToLocal(GetCargo().GetOrigin());
		m_fSlideTime = time;
		m_SlideFrom = ChimeraWorld.CastFrom(GetOwner().GetWorld()).GetServerTimestamp();
		Replication.BumpMe();
		OnSlideChanged();
	}

	protected void OnSlideChanged()
	{
		if (!GetGame() || !GetGame().GetCallqueue())
			return;
		GetGame().GetCallqueue().Remove(Slide);
		if (IsSliding())
			GetGame().GetCallqueue().CallLater(Slide, 0, true);
		else
			SlideBack();
	}

	protected void Slide()
	{
		if (!GetCargo())
			return;		// not on this machine yet
		float t = ChimeraWorld.CastFrom(GetOwner().GetWorld()).GetServerTimestamp().DiffMilliseconds(m_SlideFrom) * 0.001;
		t = Math.Clamp(t / m_fSlideTime, 0, 1);
		float way = t * t;
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		mat[3] = m_vSlide * way;
		mat[3][1] = m_vSlide[1] * Math.Clamp((way - 1 + RAMP_PART) / RAMP_PART, 0, 1);
		GetSlot().SetAdditiveTransformLS(mat);
	}

	//! Server: the load is back in its place, on every machine
	void StopSlide()
	{
		if (!Replication.IsServer() || !IsSliding())
			return;
		m_fSlideTime = 0;
		Replication.BumpMe();
		OnSlideChanged();
	}

	protected void SlideBack()
	{
		vector mat[4];
		Math3D.MatrixIdentity4(mat);
		if (GetSlot())
			GetSlot().SetAdditiveTransformLS(mat);
	}

	//! Every machine: what is loaded here has changed
	protected void CargoChanged()
	{
	}

	//------------------------------------------------------------------------------------------------
	// Keeping the slot and the state together
	override void OnPostInit(IEntity owner)
	{
		// a player who joins later, or the aircraft streamed in again: the slot is filled from the state received
		if (!Replication.IsServer() && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().CallLater(OnCargoChanged, CHECK_MS, false);
	}

	protected void OnCargoChanged()
	{
		ApplyCargo();
		if (m_CargoId.IsValid())
		{
			Watch();
			if (IsSliding() && !Replication.IsServer())
				OnSlideChanged();	// received while it was already rolling out
		}
		else
			CargoChanged();	// (deleted while loaded: there was nothing left to take out)
	}

	//! While something is loaded, the slot is checked every CHECK_MS: on the server, cargo deleted while loaded clears
	//! the state; elsewhere, cargo that reaches this machine late (or leaves its streaming and comes back) goes back in
	//! the slot. Stops once nothing is loaded.
	protected void Watch()
	{
		if (m_bWatching || !GetGame() || !GetGame().GetCallqueue())
			return;
		m_bWatching = true;
		GetGame().GetCallqueue().CallLater(Check, CHECK_MS, true);
	}

	protected void Check()
	{
		if (!m_CargoId.IsValid())
		{
			m_bWatching = false;
			GetGame().GetCallqueue().Remove(Check);
			return;
		}
		if (Replication.IsServer())
		{
			if (!GetCargo())
			{
				StopSlide();
				m_CargoId = RplId.Invalid();	// deleted while loaded
				Replication.BumpMe();
				CargoChanged();
			}
			return;
		}
		ApplyCargo();
	}

	//! Puts the entity the server named in this machine's slot, or empties it. Not on the server, which changes both
	//! together. The cargo not on this machine (yet): left for the next check.
	protected void ApplyCargo()
	{
		if (Replication.IsServer() || !GetOwner())
			return;
		R3D_LoadableCargoSlot slot = GetSlot();
		if (!slot)
			return;
		IEntity want = null;
		if (m_CargoId.IsValid())
		{
			RplComponent rpl = RplComponent.Cast(Replication.FindItem(m_CargoId));
			if (rpl)
				want = rpl.GetEntity();
			if (!want)
				return;
		}
		IEntity have = slot.GetAttachedEntity();
		if (have == want)
			return;
		if (have)
		{
			SlideBack();
			slot.DetachEntity(true);
			HoldStill(have, false);
		}
		if (want)
		{
			slot.AttachEntity(want);
			HoldStill(want, true);
		}
		CargoChanged();
	}

	override void OnDelete(IEntity owner)
	{
		// a load that outlives the aircraft on a player's machine moves by itself again
		if (!Replication.IsServer() && m_Slot && m_Slot.GetAttachedEntity())
		{
			IEntity left = m_Slot.GetAttachedEntity();
			if (left.GetPhysics())
				left.GetPhysics().ChangeSimulationState(SimulationState.SIMULATION);
		}
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(OnCargoChanged);
			GetGame().GetCallqueue().Remove(Check);
			GetGame().GetCallqueue().Remove(Slide);
		}
		super.OnDelete(owner);
	}
}
