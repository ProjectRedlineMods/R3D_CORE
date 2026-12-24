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
		m_CargoId = RplComponent.Cast(cargo.FindComponent(RplComponent)).Id();
		Replication.BumpMe();
		Watch();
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
		if (cargo)
			slot.DetachEntity(true);
		if (m_CargoId.IsValid())
		{
			m_CargoId = RplId.Invalid();
			Replication.BumpMe();
		}
		return cargo;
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
			Watch();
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
				m_CargoId = RplId.Invalid();	// deleted while loaded
				Replication.BumpMe();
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
			slot.DetachEntity(true);
		if (want)
			slot.AttachEntity(want);
	}

	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
		{
			GetGame().GetCallqueue().Remove(OnCargoChanged);
			GetGame().GetCallqueue().Remove(Check);
		}
		super.OnDelete(owner);
	}
}
