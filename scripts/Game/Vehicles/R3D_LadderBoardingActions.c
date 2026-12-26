//! Arma Reforger: getting in and out of an aircraft by a ladder of its own. The climb is an animation that ends at a fixed
//! point on the ground beside the aircraft, so it needs an aircraft that stands still, upright and at its normal height.
//! In any other case (gear collapsed, on its side, still rolling, on fire) these actions fall back to the quick way in and
//! out, as on an aircraft without a ladder. Use them in place of SCR_GetInUserAction and SCR_GetOutAction on a seat whose
//! door has GetInTeleport 0 and GetOutTeleport 0.
class R3D_LadderBoarding
{
	protected static const float MAX_SPEED = 0.5;			// m/s
	protected static const float MIN_UPRIGHT = 0.97;		// cosine of the lean, about 14 degrees
	protected static const float MAX_HEIGHT_ERROR = 0.35;	// m between the ground and the foot of the climb
	protected static const float TRACE_UP = 1.2;			// m
	protected static const float TRACE_DOWN = 2;			// m

	//! Somebody standing at the foot of the ladder is not the ground
	protected static bool IsNoPerson(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		return !ChimeraCharacter.Cast(SCR_EntityHelper.GetMainParent(e, true));
	}

	//! \param door index of the ladder's door in the seat owner's door list; the climb starts and ends at its entry point
	static bool CanClimb(IEntity seatOwner, int door, bool leaving)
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
		if (leaving && SCR_AIVehicleUsability.VehicleIsOnFire(aircraft))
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
}

//! Get In by the aircraft's ladder
class R3D_LadderGetInAction : SCR_GetInUserAction
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (R3D_LadderBoarding.CanClimb(pOwnerEntity, GetRelevantDoorIndex(pUserEntity), false))
		{
			super.PerformAction(pOwnerEntity, pUserEntity);
			return;
		}
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!character || !character.GetCompartmentAccessComponent() || !GetCompartmentSlot())
			return;
		if (SCR_ScriptedUserAction.IsUserPlayingBlockingAnimation(character))
			return;
		character.GetCompartmentAccessComponent().GetInVehicle(pOwnerEntity, GetCompartmentSlot(), true, -1, ECloseDoorAfterActions.INVALID, false);
	}
}

//! Get Out by the aircraft's ladder
class R3D_LadderGetOutAction : SCR_GetOutAction
{
	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (R3D_LadderBoarding.CanClimb(pOwnerEntity, GetRelevantDoorIndex(pUserEntity), true))
		{
			super.PerformAction(pOwnerEntity, pUserEntity);
			return;
		}
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!character || !character.GetCharacterController() || character.GetCharacterController().IsUnconscious())
			return;
		if (character.GetCompartmentAccessComponent())
			character.GetCompartmentAccessComponent().GetOutVehicle(EGetOutType.TELEPORT, GetRelevantDoorIndex(pUserEntity), ECloseDoorAfterActions.INVALID, false);
	}
}
