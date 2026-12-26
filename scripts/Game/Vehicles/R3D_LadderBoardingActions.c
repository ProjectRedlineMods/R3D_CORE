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
		if (!access.CanGetOutVehicleViaDoor(door) && FindPlaceBeside(access.GetCompartment().GetOwner(), door, place))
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
	//! The quick way in needs no room there. The room is the last thing the game checks, so all else is in order then.
	override bool CanBePerformedScript(IEntity user)
	{
		SetCannotPerformReason("");
		if (super.CanBePerformedScript(user))
			return true;
		if (GetCannotPerformReason() != "#AR-UserAction_SeatObstructed")
			return false;
		return !R3D_LadderBoarding.CanClimb(GetCompartmentSlot().GetOwner(), GetRelevantDoorIndex(user));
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
		if (R3D_LadderBoarding.CanClimb(pOwnerEntity, door) && character.GetCompartmentAccessComponent().CanGetOutVehicleViaDoor(door))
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
