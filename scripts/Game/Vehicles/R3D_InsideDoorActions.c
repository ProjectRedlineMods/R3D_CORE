//! Door actions for someone standing inside an aircraft (Arma Reforger).
//! The vanilla door actions know two cases: in a seat, or outside. Somebody on foot in the cabin counts as outside, and the
//! engine then moves them to the door's entry point beside the aircraft to play the outside door animation. With these
//! they stay where they are and only the door moves.
class R3D_InsideDoor
{
	//! On foot inside the box (aircraft space), or inside the aircraft's cabin when the box is empty
	static bool IsStandingInside(IEntity aircraft, IEntity user, vector mins = vector.Zero, vector maxs = vector.Zero)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!aircraft || !character)
			return false;

		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access || access.IsInCompartment())
			return false;

		if (mins == maxs)
		{
			ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(aircraft);
			return controller && controller.IsInCabin(user);
		}
		vector pos = aircraft.CoordToLocal(character.GetOrigin());
		for (int i = 0; i < 3; i++)
		{
			if (pos[i] < mins[i] || pos[i] > maxs[i])
				return false;
		}
		return true;
	}

	//! Moves only the door. The character may do it now (the check the vanilla actions make before they start)
	static void Move(IEntity aircraft, IEntity user, int door, bool open)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!character || SCR_ScriptedUserAction.IsUserPlayingBlockingAnimation(character))
			return;
		if (open)
			character.GetCompartmentAccessComponent().OpenDoor(aircraft, ECharacterDoorAnimType.NO_CHARACTER_ANIM, door);
		else
			character.GetCompartmentAccessComponent().CloseDoor(aircraft, ECharacterDoorAnimType.NO_CHARACTER_ANIM, door);
	}
}

class R3D_OpenDoorInsideAction : SCR_OpenVehicleDoorUserAction
{
	[Attribute("0 0 0", UIWidgets.Coords, "Where one stands inside: box in aircraft space, lowest corner (both 0: the cabin box of ADM_AirplaneControllerComponent)")]
	protected vector m_vInsideMin;

	[Attribute("0 0 0", UIWidgets.Coords, "Highest corner")]
	protected vector m_vInsideMax;

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (R3D_InsideDoor.IsStandingInside(pOwnerEntity, pUserEntity, m_vInsideMin, m_vInsideMax))
			R3D_InsideDoor.Move(pOwnerEntity, pUserEntity, GetDoorIndex(), true);
		else
			super.PerformAction(pOwnerEntity, pUserEntity);
	}
}

class R3D_CloseDoorInsideAction : SCR_CloseVehicleDoorUserAction
{
	[Attribute("0 0 0", UIWidgets.Coords, "Where one stands inside: box in aircraft space, lowest corner (both 0: the cabin box of ADM_AirplaneControllerComponent)")]
	protected vector m_vInsideMin;

	[Attribute("0 0 0", UIWidgets.Coords, "Highest corner")]
	protected vector m_vInsideMax;

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (R3D_InsideDoor.IsStandingInside(pOwnerEntity, pUserEntity, m_vInsideMin, m_vInsideMax))
			R3D_InsideDoor.Move(pOwnerEntity, pUserEntity, GetDoorIndex(), false);
		else
			super.PerformAction(pOwnerEntity, pUserEntity);
	}
}
