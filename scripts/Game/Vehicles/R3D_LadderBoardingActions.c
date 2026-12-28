//! Arma Reforger: getting in and out of an aircraft by a ladder of its own. The climb is an animation that ends at a fixed
//! point on the ground beside the aircraft, so it needs an aircraft that stands still, upright and at its normal height.
//! In any other case (gear collapsed, on its side, still rolling, on fire, somebody in the way) these actions fall back to the quick way in and
//! out, as on an aircraft without a ladder. Use them in place of SCR_GetInUserAction, SCR_GetOutAction and SCR_JumpOutAction on a seat whose
//! door has GetInTeleport 0 and GetOutTeleport 0.
class R3D_LadderBoarding
{
	protected static const float MAX_SPEED = 0.5;			// m/s
	protected static const float MIN_UPRIGHT = 0.97;		// cosine of the lean, about 14 degrees
	protected static const float MAX_HEIGHT_ERROR = 0.35;	// m between the ground and the foot of the climb
	protected static const float TRACE_UP = 1.2;			// m
	protected static const float TRACE_DOWN = 2;			// m
	protected static const float IN_GROUND = 0.05;			// m the foot of the climb is below the ground before that counts
	protected static const float PERSON_RADIUS = 0.3;		// m
	protected static const float PERSON_HEIGHT = 1.8;		// m
	protected static const float FREE_PLACE_ASIDE = 3;		// m further out from the aircraft than the foot of the ladder
	protected static const float FREE_PLACE_WITHIN = 2;	// m around that point
	protected static const float FREE_PLACE_HEIGHT = 4;	// m between the foot of the ladder and that ground

	//! Somebody standing at the foot of the ladder is not the ground
	protected static bool IsNoPerson(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		return !ChimeraCharacter.Cast(SCR_EntityHelper.GetMainParent(e, true));
	}

	//! \param door index of the ladder's door in the seat owner's door list; the climb starts and ends at its entry point
	static bool CanClimb(IEntity seatOwner, int door)
	{
		IEntity aircraft = SCR_EntityHelper.GetMainParent(seatOwner, true);
		if (!aircraft)
			return false;
		Physics ph = aircraft.GetPhysics();
		if (ph && ph.GetVelocity().Length() > MAX_SPEED)
			return false;
		vector m[4];
		aircraft.GetTransform(m);
		if (m[1][1] < MIN_UPRIGHT)
			return false;
		if (SCR_AIVehicleUsability.VehicleIsOnFire(aircraft))
			return false;
		BaseCompartmentManagerComponent doors = BaseCompartmentManagerComponent.Cast(seatOwner.FindComponent(BaseCompartmentManagerComponent));
		if (!doors)
			return false;
		CompartmentDoorInfo info = doors.GetDoorInfo(Math.Max(door, 0));
		if (!info || !info.GetEntryPointInfo())
			return false;
		vector foot[4];
		info.GetEntryPointInfo().GetWorldTransform(foot);
		vector at = foot[3];
		TraceParam t = new TraceParam();
		t.Start = at + vector.Up * TRACE_UP;
		t.End = at - vector.Up * TRACE_DOWN;
		t.Flags = TraceFlags.WORLD | TraceFlags.ENTS;
		t.LayerMask = EPhysicsLayerPresets.Projectile;
		t.Exclude = aircraft;
		float way = aircraft.GetWorld().TraceMove(t, IsNoPerson);
		if (way >= 1)
			return false;
		return Math.AbsFloat(way * (TRACE_UP + TRACE_DOWN) - TRACE_UP) < MAX_HEIGHT_ERROR;
	}

	//------------------------------------------------------------------------------------------------
	//! The foot of the climb is in the ground, as with the gear collapsed
	static bool IsInGround(IEntity seatOwner, int door)
	{
		vector foot;
		return GetFoot(seatOwner, door, foot) && seatOwner.GetWorld().GetSurfaceY(foot[0], foot[2]) - foot[1] > IN_GROUND;
	}

	//------------------------------------------------------------------------------------------------
	//! A person could stand at the foot of the climb, or on the ground above it. The game itself does not notice something
	//! the size of a crate there. People don't count, they step aside.
	static bool IsPlaceClear(IEntity seatOwner, int door)
	{
		vector place;
		if (!GetFoot(seatOwner, door, place))
			return false;
		BaseWorld world = seatOwner.GetWorld();
		place[1] = Math.Max(place[1], world.GetSurfaceY(place[0], place[2]));
		TraceSphere t = new TraceSphere();
		t.Radius = PERSON_RADIUS;
		t.Start = place + vector.Up * (PERSON_RADIUS + 0.1);
		t.End = place + vector.Up * (PERSON_HEIGHT - PERSON_RADIUS);
		t.Flags = TraceFlags.ENTS;
		t.LayerMask = EPhysicsLayerPresets.Projectile;
		t.Exclude = SCR_EntityHelper.GetMainParent(seatOwner, true);
		if (world.TracePosition(t, IsNoPerson) < 0)
			return false;
		return world.TraceMove(t, IsNoPerson) >= 1;
	}

	//------------------------------------------------------------------------------------------------
	protected static bool GetFoot(IEntity seatOwner, int door, out vector foot)
	{
		if (!seatOwner)
			return false;
		BaseCompartmentManagerComponent doors = BaseCompartmentManagerComponent.Cast(seatOwner.FindComponent(BaseCompartmentManagerComponent));
		if (!doors)
			return false;
		CompartmentDoorInfo info = doors.GetDoorInfo(Math.Max(door, 0));
		if (!info || !info.GetEntryPointInfo())
			return false;
		vector m[4];
		info.GetEntryPointInfo().GetWorldTransform(m);
		foot = m[3];
		return true;
	}

	//------------------------------------------------------------------------------------------------
	//! An ejection has been accepted and the seat is about to leave
	static bool IsEjecting(IEntity seatOwner)
	{
		IEntity aircraft = SCR_EntityHelper.GetMainParent(seatOwner, true);
		if (!aircraft)
			return false;
		R3D_EjectionSeatComponent seats = R3D_EjectionSeatComponent.Cast(aircraft.FindComponent(R3D_EjectionSeatComponent));
		return seats && seats.IsLaunching();
	}

	//------------------------------------------------------------------------------------------------
	//! The quick way out: to the foot of the ladder, or beside the aircraft when that is taken or in the ground (the game
	//! itself would then look for room on top of the aircraft)
	static bool LeaveQuickly(notnull ChimeraCharacter character, int door)
	{
		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access || !access.GetCompartment())
			return false;
		vector place[4];
		IEntity seatOwner = access.GetCompartment().GetOwner();
		bool taken = !access.CanGetOutVehicleViaDoor(door) || !IsPlaceClear(seatOwner, door);
		if (taken && FindPlaceBeside(seatOwner, door, place))
		{
			if (access.GetOutVehicle_NoDoor(place, false, false))
				return true;
		}
		return access.GetOutVehicle(EGetOutType.TELEPORT, door, ECloseDoorAfterActions.INVALID, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Free ground a few steps out from the foot of the ladder; none while the aircraft is off the ground
	protected static bool FindPlaceBeside(notnull IEntity seatOwner, int door, out vector place[4])
	{
		IEntity aircraft = SCR_EntityHelper.GetMainParent(seatOwner, true);
		BaseCompartmentManagerComponent doors = BaseCompartmentManagerComponent.Cast(seatOwner.FindComponent(BaseCompartmentManagerComponent));
		if (!aircraft || !doors)
			return false;
		CompartmentDoorInfo info = doors.GetDoorInfo(door);
		if (!info || !info.GetEntryPointInfo())
			return false;
		vector foot[4];
		info.GetEntryPointInfo().GetWorldTransform(foot);
		vector beside = aircraft.CoordToLocal(foot[3]);
		if (beside[0] < 0)
			beside[0] = beside[0] - FREE_PLACE_ASIDE;
		else
			beside[0] = beside[0] + FREE_PLACE_ASIDE;
		beside = aircraft.CoordToParent(beside);
		vector free;
		if (!SCR_WorldTools.FindEmptyTerrainPosition(free, beside, FREE_PLACE_WITHIN))
			return false;
		if (Math.AbsFloat(free[1] - foot[3][1]) > FREE_PLACE_HEIGHT)
			return false;
		Math3D.AnglesToMatrix(Vector(aircraft.GetYawPitchRoll()[0], 0, 0), place);
		place[3] = free;
		return true;
	}
}

//! Get In by the aircraft's ladder
class R3D_LadderGetInAction : SCR_GetInUserAction
{
	//------------------------------------------------------------------------------------------------
	//! With the aircraft too low or leaning, the foot of the ladder is in the ground and the game calls the seat obstructed.
	//! The quick way in needs no room below the ground. The room is the last thing the game checks, so all else is in order
	//! then. Anything else in the way still counts.
	override bool CanBePerformedScript(IEntity user)
	{
		SetCannotPerformReason("");
		// (the vanilla action's own check gives its reason too, but the way round an obstruction below must not pass it)
		if (R3D_NoBoarding.Blocks(GetOwner()))
		{
			SetCannotPerformReason("#R3D-UI_AISupplyFlight");
			return false;
		}
		bool can = super.CanBePerformedScript(user);
		if (!can && GetCannotPerformReason() != "#AR-UserAction_SeatObstructed")
			return false;
		IEntity seatOwner = GetCompartmentSlot().GetOwner();
		int door = GetRelevantDoorIndex(user);
		if (!can && (R3D_LadderBoarding.CanClimb(seatOwner, door) || !R3D_LadderBoarding.IsInGround(seatOwner, door)))
			return false;
		if (R3D_LadderBoarding.IsPlaceClear(seatOwner, door))
			return true;
		SetCannotPerformReason("#AR-UserAction_SeatObstructed");
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!pOwnerEntity || !character || !character.GetCompartmentAccessComponent() || !GetCompartmentSlot())
			return;
		if (R3D_LadderBoarding.CanClimb(pOwnerEntity, GetRelevantDoorIndex(character)))
		{
			super.PerformAction(pOwnerEntity, pUserEntity);
			return;
		}
		if (SCR_ScriptedUserAction.IsUserPlayingBlockingAnimation(character))
			return;
		character.GetCompartmentAccessComponent().GetInVehicle(pOwnerEntity, GetCompartmentSlot(), true, -1, ECloseDoorAfterActions.INVALID, false);
	}
}

//! Get Out by the aircraft's ladder
class R3D_LadderGetOutAction : SCR_GetOutAction
{
	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		return super.CanBePerformedScript(user) && !R3D_LadderBoarding.IsEjecting(GetOwner());
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!pOwnerEntity || !character || !character.GetCompartmentAccessComponent() || !GetCompartmentSlot())
			return;
		if (!character.GetCharacterController() || character.GetCharacterController().IsUnconscious() || R3D_LadderBoarding.IsEjecting(pOwnerEntity))
			return;
		int door = Math.Max(GetRelevantDoorIndex(character), 0);
		if (R3D_LadderBoarding.CanClimb(pOwnerEntity, door) && R3D_LadderBoarding.IsPlaceClear(pOwnerEntity, door) && character.GetCompartmentAccessComponent().CanGetOutVehicleViaDoor(door))
			super.PerformAction(pOwnerEntity, pUserEntity);
		else
			R3D_LadderBoarding.LeaveQuickly(character, door);
	}
}

//! Jump Out of an aircraft with a ladder: always the quick way, the ladder and the canopy stay as they are
class R3D_LadderJumpOutAction : SCR_JumpOutAction
{
	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		return super.CanBePerformedScript(user) && !R3D_LadderBoarding.IsEjecting(GetOwner());
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!character || !GetCompartmentSlot() || !CanBePerformedScript(character))
			return;
		R3D_LadderBoarding.LeaveQuickly(character, Math.Max(GetRelevantDoorIndex(character), 0));
	}
}

//! Open the canopy of an aircraft whose canopy and ladder are one door, from the seat or from beside the aircraft. Only the
//! door moves, nobody climbs. The ladder comes out with it, so the aircraft has to stand as for a climb.
//! Use it as the OpenDoorAction of that door, with R3D_CloseCanopyAction as its CloseDoorAction.
class R3D_OpenCanopyAction : SCR_OpenVehicleDoorUserAction
{
	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		return super.CanBeShownScript(user) && !R3D_LadderBoarding.IsEjecting(GetOwner()) && R3D_LadderBoarding.CanClimb(GetOwner(), GetDoorIndex());
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		SetCannotPerformReason("");
		if (!super.CanBePerformedScript(user))
			return false;
		if (R3D_LadderBoarding.IsPlaceClear(GetOwner(), GetDoorIndex()))
			return true;
		SetCannotPerformReason("#AR-UserAction_SeatObstructed");
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		R3D_InsideDoor.Move(pOwnerEntity, pUserEntity, GetDoorIndex(), true);
	}
}

//! Close that canopy again, which also stows the ladder. Works standing, rolling and in flight.
class R3D_CloseCanopyAction : SCR_CloseVehicleDoorUserAction
{
	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		return super.CanBeShownScript(user) && !R3D_LadderBoarding.IsEjecting(GetOwner());
	}

	//------------------------------------------------------------------------------------------------
	//! Something at the foot of the ladder doesn't matter for closing. The game checks that last, so all else is in order.
	override bool CanBePerformedScript(IEntity user)
	{
		SetCannotPerformReason("");
		return super.CanBePerformedScript(user) || GetCannotPerformReason() == "#AR-UserAction_SeatObstructed";
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		R3D_InsideDoor.Move(pOwnerEntity, pUserEntity, GetDoorIndex(), false);
	}
}
