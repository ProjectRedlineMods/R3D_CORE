//! A player who loses connection keeps their character for a while (vanilla reconnect, about two minutes), and with it
//! the seat. In an aircraft that kept everybody else from the controls. The seat still waits for its pilot, but as soon
//! as a friendly player is aboard, or stands at the cockpit, the character makes room: it moves to a free passenger
//! seat, or out beside the aircraft when there is none and it is parked. A pilot who reconnects gets it back there.
class R3D_LostPilotSeat
{
	static const float NEAR = 8;			// m from the lost pilot: a player at the cockpit
	static const float PARKED_SPEED = 1;	// m/s
	static const float GROUND_HEIGHT = 6;	// m, as in R3D_AirMission

	//! Server, once a second for each character waiting for its player
	static void Update(IEntity lost)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(lost);
		if (!character)
			return;
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(character.GetCompartmentAccessComponent());
		if (!access || access.IsGettingIn() || access.IsGettingOut() || !PilotCompartmentSlot.Cast(access.GetCompartment()))
			return;
		IEntity aircraft = CompartmentAccessComponent.GetVehicleIn(character);
		if (!aircraft || !aircraft.FindComponent(ADM_AirplaneControllerComponent) || !IsWanted(character, aircraft))
			return;

		if (MoveToFreeSeat(access, aircraft))
			return;
		if (IsParked(aircraft))
			access.GetOutVehicle(EGetOutType.TELEPORT, -1, ECloseDoorAfterActions.INVALID, false);
	}

	//! Standing still on its wheels, or lying on the ground without them
	protected static bool IsParked(IEntity aircraft)
	{
		Physics physics = aircraft.GetPhysics();
		if (!physics || physics.GetVelocity().Length() > PARKED_SPEED)
			return false;
		VehicleWheeledSimulation wheels = VehicleWheeledSimulation.Cast(aircraft.FindComponent(VehicleWheeledSimulation));
		if (wheels)
		{
			for (int i = 0, n = wheels.WheelCount(); i < n; i++)
			{
				if (wheels.WheelHasContact(i))
					return true;
			}
		}
		vector pos = aircraft.GetOrigin();
		return pos[1] - aircraft.GetWorld().GetSurfaceY(pos[0], pos[2]) < GROUND_HEIGHT;
	}

	//! Enemies must not empty a seat: an aircraft without anyone aboard is free for every side to take
	protected static bool IsFriendly(IEntity lost, IEntity other)
	{
		Faction lostFaction = SCR_FactionManager.SGetFaction(lost);
		Faction otherFaction = SCR_FactionManager.SGetFaction(other);
		if (!lostFaction || !otherFaction)
			return lostFaction == otherFaction;
		return lostFaction.IsFactionFriendly(otherFaction);	// asked for the same side too: a side can be hostile to itself
	}

	//! A living friendly player is aboard, or on foot at the cockpit
	protected static bool IsWanted(IEntity lost, IEntity aircraft)
	{
		array<int> players = {};
		PlayerManager manager = GetGame().GetPlayerManager();
		manager.GetPlayers(players);
		foreach (int id : players)
		{
			ChimeraCharacter other = ChimeraCharacter.Cast(manager.GetPlayerControlledEntity(id));
			if (!other || other == lost || !other.GetCharacterController() || other.GetCharacterController().IsDead() || !IsFriendly(lost, other))
				continue;
			IEntity vehicle = CompartmentAccessComponent.GetVehicleIn(other);
			if (vehicle == aircraft)
				return true;
			if (!vehicle && vector.DistanceSq(other.GetOrigin(), lost.GetOrigin()) < NEAR * NEAR)
				return true;
		}
		return false;
	}

	protected static bool MoveToFreeSeat(SCR_CompartmentAccessComponent access, IEntity aircraft)
	{
		SCR_BaseCompartmentManagerComponent seats = SCR_BaseCompartmentManagerComponent.Cast(aircraft.FindComponent(SCR_BaseCompartmentManagerComponent));
		if (!seats)
			return false;
		SCR_BaseLockComponent lock = SCR_BaseLockComponent.Cast(aircraft.FindComponent(SCR_BaseLockComponent));
		array<BaseCompartmentSlot> slots = {};
		seats.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (lock && lock.IsLocked(access.GetOwner(), slot))
				continue;
			// MoveInVehicle checks the rest: occupied, closed, accessible
			if (slot.GetType() == ECompartmentType.CARGO && !slot.IsReserved() && access.MoveInVehicle(slot.GetOwner(), slot.GetType(), false, slot))
				return true;
		}
		return false;
	}
}

modded class SCR_ReconnectComponent
{
	//! Vanilla runs this once a second while any character waits for its player
	override protected void CheckExpiery()
	{
		super.CheckExpiery();
		foreach (UUID identity, SCR_ReconnectData data : m_mReconnectData)
		{
			if (IsDataRelevant(data))
				R3D_LostPilotSeat.Update(data.m_ReservedEntity);
		}
	}
}
