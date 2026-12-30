//! One "get in" entry at a door instead of one for each seat behind it (Arma Reforger): picks the first free seat of a group
//! on the aircraft's parts and boards it through that door.
class R3D_FirstFreeSeatAction : ScriptedUserAction
{
	[Attribute("Cargo", UIWidgets.EditBox, "Seats whose name (compartment unique name) starts with this, in the order of their names")]
	protected string m_sSeats;

	[Attribute("0", UIWidgets.EditBox, "Door used, as an index into the door list of the seat (on the part that holds the seat)")]
	protected int m_iDoor;

	//------------------------------------------------------------------------------------------------
	//! First free seat in the order of their names, or null
	protected BaseCompartmentSlot FindFreeSeat(IEntity user)
	{
		IEntity plane = GetOwner();
		if (!plane)
			return null;
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(user.FindComponent(CompartmentAccessComponent));
		BaseCompartmentSlot best;
		string bestName;
		IEntity part = plane.GetChildren();
		while (part)
		{
			BaseCompartmentManagerComponent mgr = BaseCompartmentManagerComponent.Cast(part.FindComponent(BaseCompartmentManagerComponent));
			if (mgr)
			{
				array<BaseCompartmentSlot> slots = {};
				mgr.GetCompartments(slots);
				foreach (BaseCompartmentSlot s : slots)
				{
					string n = s.GetCompartmentUniqueName();
					if (!n.StartsWith(m_sSeats) || s.GetOccupant() || !s.IsCompartmentAccessible())
						continue;
					// someone else is getting in there right now, or it is kept for someone (an AI on its way)
					if (s.IsGetInLockedFor(user) || (s.IsReserved() && !s.IsReservedBy(user)))
						continue;
					if (access && !access.CanGetInVehicleViaDoor(part, mgr, m_iDoor))
						continue;
					if (!best || n.Compare(bestName) < 0)
					{
						best = s;
						bestName = n;
					}
				}
			}
			part = part.GetSibling();
		}
		return best;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		CompartmentAccessComponent access = CompartmentAccessComponent.Cast(user.FindComponent(CompartmentAccessComponent));
		return access && !access.IsInCompartment();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		if (R3D_NoBoarding.Blocks(GetOwner()))
		{
			SetCannotPerformReason("#R3D-UI_AISupplyFlight");
			return false;
		}
		if (!FindFreeSeat(user))
		{
			SetCannotPerformReason("#AR-UserAction_SeatOccupied");
			return false;
		}
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!character)
			return;
		BaseCompartmentSlot seat = FindFreeSeat(pUserEntity);
		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!seat || !access || SCR_ScriptedUserAction.IsUserPlayingBlockingAnimation(character))
			return;
		// the door stays open for the next passenger; the door action closes it
		access.GetInVehicle(seat.GetOwner(), seat, false, m_iDoor, ECloseDoorAfterActions.LEAVE_OPEN, false);
	}

	//------------------------------------------------------------------------------------------------
	//! Runs on the machine that owns the character, like the vanilla Get In action
	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}
}
