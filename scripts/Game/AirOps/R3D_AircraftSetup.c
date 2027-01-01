//! What a game master sets on a placed aircraft (Arma Reforger): the stores on its hardpoints, fuel, state of repair and AI
//! crew. The choices of stores are the aircraft's own (R3D_FlightProfile.m_aLoadouts). Changes on the server only.
enum R3D_ERepairState
{
	UNDAMAGED,
	LIGHT_DAMAGE,
	HEAVY_DAMAGE
}

enum R3D_EAircraftCrew
{
	NONE,
	PILOT,
	FULL
}

class R3D_AircraftSetup
{
	//------------------------------------------------------------------------------------------------
	// Fuel. Use the same manager as the engines, excluding any tanks on attached cargo.

	//! Actual fraction remaining, or -1 for an aircraft without tanks.
	static float GetFuel(notnull IEntity aircraft)
	{
		FuelManagerComponent fuel = FuelManagerComponent.Cast(aircraft.FindComponent(FuelManagerComponent));
		if (!fuel || fuel.GetTotalMaxFuel() <= 0)
			return -1;
		return Math.Clamp(fuel.GetTotalFuel() / fuel.GetTotalMaxFuel(), 0, 1);
	}

	static bool HasFuelSetting(notnull IEntity aircraft)
	{
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(aircraft.FindComponent(R3D_AutopilotComponent));
		return ap && ap.HasGmFuelSetting();
	}

	protected static bool SetTanks(notnull IEntity aircraft, float share)
	{
		FuelManagerComponent fuel = FuelManagerComponent.Cast(aircraft.FindComponent(FuelManagerComponent));
		if (!Replication.IsServer() || !fuel || fuel.GetTotalMaxFuel() <= 0)
			return false;
		array<BaseFuelNode> nodes = {};
		fuel.GetFuelNodesList(nodes);
		foreach (BaseFuelNode node : nodes)
		{
			if (node)
				node.SetFuel(node.GetMaxFuel() * share);
		}
		return true;
	}

	//! Filling at departure is not a Game Master edit.
	static void FillTanks(notnull IEntity aircraft)
	{
		SetTanks(aircraft, 1);
	}

	//! Explicit Game Master choice, including empty tanks. "" or why not.
	static string SetFuel(notnull IEntity aircraft, float share)
	{
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(aircraft.FindComponent(R3D_AutopilotComponent));
		if (!Replication.IsServer() || !ap || !(share >= 0 && share <= 1))
			return "Invalid aircraft fuel setting";
		if (ap.IsNoBoarding() || IsBusy(aircraft))
			return "Wait until the flight has ended to change fuel";
		if (R3D_AirCrew.HasPlayerAboard(aircraft))
			return "Not with a player aboard";
		if (!SetTanks(aircraft, share))
			return "This aircraft has no fuel tanks";
		ap.MarkGmFuelSet();
		return "";
	}

	//------------------------------------------------------------------------------------------------
	// Stores

	protected static SCR_WeaponRackSlotInfo FindRackSlot(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		SlotManagerComponent slots = SlotManagerComponent.Cast(aircraft.FindComponent(SlotManagerComponent));
		if (!slots)
			return null;
		array<EntitySlotInfo> infos = {};
		slots.GetSlotInfos(infos);
		foreach (EntitySlotInfo info : infos)
		{
			SCR_WeaponRackSlotInfo rack = SCR_WeaponRackSlotInfo.Cast(info);
			if (rack)
				return rack;
		}
		return null;
	}

	//! Which of the loadouts it carries; -1: none of them
	static int GetLoadout(IEntity aircraft, notnull R3D_FlightProfile profile)
	{
		SCR_WeaponRackSlotInfo slot = FindRackSlot(aircraft);
		if (!slot || !slot.GetAttachedEntity() || !profile.m_aLoadouts)
			return -1;
		ResourceName prefab = R3D_FlightProfiles.PrefabOf(slot.GetAttachedEntity());
		foreach (int i, R3D_FlightLoadout loadout : profile.m_aLoadouts)
		{
			if (loadout.m_sRack == prefab)
				return i;
		}
		return -1;
	}

	//! A fresh rack with everything on it, in place of the one it has. "" or why not.
	static string SetLoadout(IEntity aircraft, notnull R3D_FlightProfile profile, int index)
	{
		if (!Replication.IsServer() || !profile.m_aLoadouts || !profile.m_aLoadouts.IsIndexValid(index))
			return "No such loadout";
		if (IsBusy(aircraft))
			return "Not while it is flying";
		if (R3D_AirCrew.HasPlayerAboard(aircraft))
			return "Not with a player aboard";
		SCR_WeaponRackSlotInfo slot = FindRackSlot(aircraft);
		Resource res = Resource.Load(profile.m_aLoadouts[index].m_sRack);
		if (!slot || !res || !res.IsValid())
			return "This loadout cannot be loaded";
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		aircraft.GetWorldTransform(sp.Transform);
		IEntity rack = GetGame().SpawnEntityPrefab(res, aircraft.GetWorld(), sp);
		if (!rack)
			return "This loadout cannot be loaded";
		// AttachEntity deletes anything still in the slot. Keep the old rack
		// detached until the new one has actually been accepted.
		IEntity old = slot.GetAttachedEntity();
		if (old)
			slot.DetachEntity(true);
		if (!slot.GetAttachedEntity())
			slot.AttachEntity(rack);
		if (!rack || slot.GetAttachedEntity() != rack)
		{
			if (rack)
				SCR_EntityHelper.DeleteEntityAndChildren(rack);
			if (old && !slot.GetAttachedEntity())
				slot.AttachEntity(old);
			if (old && slot.GetAttachedEntity() != old)
				return "The loadout failed and the old rack could not be reattached";
			return "The new rack could not be attached";
		}
		if (old)
			SCR_EntityHelper.DeleteEntityAndChildren(old);
		return "";
	}

	//------------------------------------------------------------------------------------------------
	// Repair

	static R3D_ERepairState GetRepair(notnull SCR_DamageManagerComponent damage)
	{
		float worst = 1;
		array<HitZone> zones = {};
		damage.GetAllHitZones(zones);
		foreach (HitZone zone : zones)
		{
			if (zone.GetMaxHealth() > 0)
				worst = Math.Min(worst, zone.GetHealthScaled());
		}
		if (worst > 0.95)
			return R3D_ERepairState.UNDAMAGED;
		if (worst > 0.5)
			return R3D_ERepairState.LIGHT_DAMAGE;
		return R3D_ERepairState.HEAVY_DAMAGE;
	}

	static void SetRepair(notnull SCR_DamageManagerComponent damage, R3D_ERepairState state)
	{
		if (!Replication.IsServer() || damage.GetState() == EDamageState.DESTROYED)
			return;
		float health = 1;
		if (state == R3D_ERepairState.LIGHT_DAMAGE)
			health = 0.7;
		else if (state == R3D_ERepairState.HEAVY_DAMAGE)
			health = 0.4;
		array<HitZone> zones = {};
		damage.GetAllHitZones(zones);
		foreach (HitZone zone : zones)
		{
			if (zone.GetMaxHealth() <= 0)
				continue;
			// a damaged tank would leak and burn
			if (health < 1 && SCR_FuelHitZone.Cast(zone))
				zone.SetHealthScaled(1);
			else
				zone.SetHealthScaled(health);
		}
	}

	//------------------------------------------------------------------------------------------------
	// Crew

	static bool IsBusy(IEntity aircraft)
	{
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(aircraft);
		if (flight && flight.IsUnderWay())
			return true;
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(aircraft.FindComponent(R3D_AutopilotComponent));
		return ap && ap.GetMode() != R3D_EAutopilotMode.OFF;
	}

	//! The crew's seats, the pilot's first: as the aircraft's air resupply entry names them, else its pilot seats
	static void GetCrewSeats(notnull IEntity aircraft, notnull array<BaseCompartmentSlot> seats)
	{
		seats.Clear();
		BaseCompartmentManagerComponent manager = BaseCompartmentManagerComponent.Cast(aircraft.FindComponent(BaseCompartmentManagerComponent));
		if (!manager)
			return;
		array<BaseCompartmentSlot> all = {};
		manager.GetCompartments(all);
		R3D_AirResupplyAircraft def = R3D_AirResupplyCatalog.FindForPrefab(R3D_FlightProfiles.PrefabOf(aircraft));
		if (def && def.m_aCrewSeats && !def.m_aCrewSeats.IsEmpty())
		{
			foreach (string name : def.m_aCrewSeats)
			{
				foreach (BaseCompartmentSlot s : all)
				{
					if (s.GetCompartmentUniqueName() == name)
						seats.Insert(s);
				}
			}
			return;
		}
		foreach (BaseCompartmentSlot p : all)
		{
			if (p.GetType() == ECompartmentType.PILOT)
				seats.Insert(p);
		}
	}

	static R3D_EAircraftCrew GetCrew(notnull IEntity aircraft)
	{
		array<BaseCompartmentSlot> seats = {};
		GetCrewSeats(aircraft, seats);
		int taken;
		foreach (BaseCompartmentSlot seat : seats)
		{
			if (seat.GetOccupant())
				taken++;
		}
		if (taken == 0)
			return R3D_EAircraftCrew.NONE;
		if (taken < seats.Count())
			return R3D_EAircraftCrew.PILOT;
		return R3D_EAircraftCrew.FULL;
	}

	//! Seats AI crew or takes them away; players stay where they are. "" or why not.
	static string SetCrew(notnull IEntity aircraft, notnull R3D_FlightProfile profile, R3D_EAircraftCrew crew, string faction = "")
	{
		if (!Replication.IsServer())
			return "";
		if (IsBusy(aircraft))
			return "Not while it is flying";
		array<BaseCompartmentSlot> seats = {};
		GetCrewSeats(aircraft, seats);
		int want = seats.Count();
		if (crew == R3D_EAircraftCrew.NONE)
			want = 0;
		else if (crew == R3D_EAircraftCrew.PILOT)
			want = 1;
		foreach (int i, BaseCompartmentSlot seat : seats)
		{
			IEntity who = seat.GetOccupant();
			if (i < want && !who)
				SeatOne(aircraft, seat, profile.m_sCrewPrefab, faction);
			else if (i >= want && who && SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(who) <= 0)
				SCR_EntityHelper.DeleteEntityAndChildren(who);
		}
		return "";
	}

	protected static void SeatOne(IEntity aircraft, BaseCompartmentSlot seat, ResourceName prefab, string faction)
	{
		Resource res = Resource.Load(prefab);
		if (!res || !res.IsValid())
			return;
		EntitySpawnParams sp = new EntitySpawnParams();
		sp.TransformMode = ETransformMode.WORLD;
		sp.Transform[3] = aircraft.GetOrigin();
		IEntity who = GetGame().SpawnEntityPrefab(res, aircraft.GetWorld(), sp);
		if (!who)
			return;
		R3D_AirCrew.Join(who, faction);
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(who.FindComponent(SCR_CompartmentAccessComponent));
		if (!access || !access.MoveInVehicle(seat.GetOwner(), seat.GetType(), false, seat))
			SCR_EntityHelper.DeleteEntityAndChildren(who);
	}

	//! AI crew that came with a group of its own (the game's "Spawn crew") would climb out by itself: it stays
	static void KeepCrewSeated(notnull IEntity aircraft)
	{
		array<BaseCompartmentSlot> seats = {};
		GetCrewSeats(aircraft, seats);
		foreach (BaseCompartmentSlot seat : seats)
		{
			IEntity who = seat.GetOccupant();
			if (!who || SCR_PossessingManagerComponent.GetPlayerIdFromControlledEntity(who) > 0)
				continue;
			AIControlComponent ai = AIControlComponent.Cast(who.FindComponent(AIControlComponent));
			if (ai && ai.IsAIActivated())
				ai.DeactivateAI();
		}
	}
}
