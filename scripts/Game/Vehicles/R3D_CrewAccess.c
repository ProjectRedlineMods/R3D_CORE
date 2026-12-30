// Who may use what on an aircraft (Arma Reforger, R3D). One place for every cockpit switch, cargo control and remote call:
// the action asks WhyNot() in CanBePerformedScript, which the game runs again on the server before it performs the action,
// and a remote call from a player's machine asks it on the server.

//! Who may use a control
enum R3D_ECrewRole
{
	ANYONE,		//!< alive and conscious; while the aircraft moves only someone aboard
	ABOARD,		//!< in any seat of the aircraft, or standing inside it
	CREW,		//!< a pilot, someone in a crew seat (ADM_AirplaneControllerComponent, Crew Seats) or standing inside
	PILOT		//!< in a pilot or co-pilot seat
}

//! Calls taken per second on average, with a burst for those a slow connection delivers together
class R3D_CallLimit
{
	protected float m_fRate;
	protected float m_fBurst;
	protected float m_fLeft;
	protected float m_fAt;	// s

	void R3D_CallLimit(float rate, float burst)
	{
		m_fRate = rate;
		m_fBurst = burst;
		m_fLeft = burst;
	}

	//! now: seconds, any clock that runs on. False: drop the call before doing any work for it.
	bool Take(float now)
	{
		m_fLeft = Math.Clamp(m_fLeft + (now - m_fAt) * m_fRate, 0, m_fBurst);
		m_fAt = now;
		if (m_fLeft < 1)
			return false;
		m_fLeft -= 1;
		return true;
	}

	//! The same with the world's time
	bool TakeNow()
	{
		return Take(GetGame().GetWorld().GetWorldTime() * 0.001);
	}
}

class R3D_CrewAccess
{
	static const float MOVING = 1;	// m/s from which an aircraft counts as moving
	static const float AIRBORNE = 10;	// m above the ground or sea from which it counts as flying

	//! Alive and conscious
	static bool IsFit(IEntity user)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!character)
			return false;
		CharacterControllerComponent controller = character.GetCharacterController();
		return controller && !controller.IsDead() && !controller.IsUnconscious();
	}

	//! The seat of this aircraft the user sits in, or null
	static BaseCompartmentSlot SeatIn(IEntity aircraft, IEntity user)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!character || !aircraft)
			return null;
		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access)
			return null;
		BaseCompartmentSlot slot = access.GetCompartment();
		if (!slot || !slot.GetOwner() || slot.GetOwner().GetRootParent() != aircraft.GetRootParent())
			return null;
		return slot;
	}

	static bool IsPilot(IEntity aircraft, IEntity user)
	{
		PilotCompartmentSlot seat = PilotCompartmentSlot.Cast(SeatIn(aircraft, user));
		return seat && !IsCargo(seat.GetOwner());
	}

	//! A vehicle carried in the aircraft: its driver's seat is a pilot seat too
	protected static bool IsCargo(IEntity part)
	{
		return Vehicle.Cast(part) && part != part.GetRootParent();
	}

	//! Server: adds the ids of the players in its pilot and co-pilot seats
	static void GetPilotPlayers(IEntity aircraft, notnull array<int> players)
	{
		if (!aircraft)
			return;
		IEntity root = aircraft.GetRootParent();
		AddPlayerPilots(root, players);
		IEntity part = root.GetChildren();
		while (part)
		{
			if (!IsCargo(part))
				AddPlayerPilots(part, players);
			part = part.GetSibling();
		}
	}

	protected static void AddPlayerPilots(IEntity entity, notnull array<int> players)
	{
		BaseCompartmentManagerComponent manager = BaseCompartmentManagerComponent.Cast(entity.FindComponent(BaseCompartmentManagerComponent));
		if (!manager)
			return;
		array<BaseCompartmentSlot> slots = {};
		manager.GetCompartments(slots);
		foreach (BaseCompartmentSlot slot : slots)
		{
			if (!PilotCompartmentSlot.Cast(slot) || !slot.GetOccupant())
				continue;
			int player = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(slot.GetOccupant());
			if (player != 0 && !players.Contains(player))
				players.Insert(player);
		}
	}

	static ADM_AirplaneControllerComponent ControllerOf(IEntity aircraft)
	{
		if (!aircraft)
			return null;
		return ADM_AirplaneControllerComponent.Cast(aircraft.GetRootParent().FindComponent(ADM_AirplaneControllerComponent));
	}

	static bool IsMoving(IEntity aircraft)
	{
		if (!aircraft)
			return false;
		Physics ph = aircraft.GetRootParent().GetPhysics();
		return ph && ph.GetVelocity().LengthSq() > MOVING * MOVING;
	}

	//! In flight, by its height: a server does not have the wheels of an aircraft a player flies
	static bool IsAirborne(IEntity aircraft)
	{
		if (!IsMoving(aircraft))
			return false;
		vector pos = aircraft.GetRootParent().GetOrigin();
		return pos[1] - Math.Max(aircraft.GetWorld().GetSurfaceY(pos[0], pos[2]), 0) > AIRBORNE;
	}

	//! The autopilot flies it and no player sits in any pilot seat
	static bool IsFlownByAI(IEntity aircraft)
	{
		if (!aircraft)
			return false;
		IEntity root = aircraft.GetRootParent();
		R3D_AutopilotComponent autopilot = R3D_AutopilotComponent.Cast(root.FindComponent(R3D_AutopilotComponent));
		if (!autopilot || !autopilot.IsEngaged())
			return false;
		array<int> players = {};
		GetPilotPlayers(root, players);
		return players.IsEmpty();
	}

	//! Server: this aircraft takes one more switch now (ADM_AirplaneControllerComponent.TakeAction)
	static bool TakeAction(IEntity aircraft)
	{
		if (!Replication.IsServer())
			return false;
		ADM_AirplaneControllerComponent controller = ControllerOf(aircraft);
		return !controller || controller.TakeAction();
	}

	//! Why this user may not use a control of this kind now, "" when they may. The same on every machine; the server decides.
	static string WhyNot(IEntity aircraft, IEntity user, R3D_ECrewRole role)
	{
		if (!aircraft || !IsFit(user))
			return "#R3D-UI_NotAvailable";
		if (role == R3D_ECrewRole.ANYONE)
		{
			if (!IsMoving(aircraft))
				return "";
			role = R3D_ECrewRole.ABOARD;
		}
		BaseCompartmentSlot seat = SeatIn(aircraft, user);
		if (IsPilot(aircraft, user))
			return "";
		if (role == R3D_ECrewRole.PILOT)
			return "#R3D-UI_PilotsOnly";
		ADM_AirplaneControllerComponent controller = ControllerOf(aircraft);
		if (!seat)
		{
			if (controller && controller.IsInCabin(user))
				return "";
			return "#R3D-UI_OnlyFromInsideTheAircraft";
		}
		if (role == R3D_ECrewRole.ABOARD)
			return "";
		if (!IsCargo(seat.GetOwner()) && (!controller || controller.IsCrewSeat(seat)))
			return "";
		return "#R3D-UI_CrewOnly";
	}
}
