//! A player who loses connection keeps their character for a while (vanilla reconnect, about two minutes), and with it
//! the seat. In an aircraft that kept everybody else from the controls. The seat still waits for its pilot, but as soon
//! as another player is aboard, or stands at the cockpit, the character makes room: it moves to a free passenger seat,
//! or out beside the aircraft when there is none and it is parked. A pilot who reconnects gets the character back there.
class R3D_LostPilotSeat
{
	static const float NEAR = 8;			// m from the lost pilot: a player at the cockpit
	static const float PARKED_SPEED = 1;	// m/s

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
		Physics physics = aircraft.GetPhysics();
		if (!physics || physics.GetVelocity().Length() < PARKED_SPEED)
			access.GetOutVehicle(EGetOutType.TELEPORT, -1, ECloseDoorAfterActions.INVALID, false);
	}

	//! A living player is aboard, or on foot at the cockpit
	protected static bool IsWanted(IEntity lost, IEntity aircraft)
	{
		array<int> players = {};
		PlayerManager manager = GetGame().GetPlayerManager();
		manager.GetPlayers(players);
		foreach (int id : players)
		{
			ChimeraCharacter other = ChimeraCharacter.Cast(manager.GetPlayerControlledEntity(id));
			if (!other || other == lost || !other.GetCharacterController() || other.GetCharacterController().IsDead())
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
		array<BaseCompartmentSlot> slots = {};
		seats.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			// MoveInVehicle checks the rest: occupied, locked, accessible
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
