//! One "get in" entry at a door instead of one for each seat behind it (Arma Reforger): picks the first free seat of a group
//! on the aircraft's parts and boards it through that door.
class R3D_FirstFreeSeatAction : ScriptedUserAction
{
	[Attribute("Cargo", UIWidgets.EditBox, "Seats whose name (compartment unique name) starts with this, in the order of their names")]
	protected string m_sSeats;

	[Attribute("0", desc: "Allow this group of crew stations to be boarded during an AI mission")]
	protected bool m_bR3DAllowMissionBoarding;

	[Attribute("0", UIWidgets.EditBox, "Door used, as an index into the door list of the seat (on the part that holds the seat)")]
	protected int m_iDoor;

	static const float CLAIM_TIME = 6000;	// ms the door is held for someone the server has sent in
	protected IEntity m_Sent;				// server: sent in through this door, not in the seat yet
	protected float m_fSentUntil;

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
			// one at a time through a door, as with vanilla's own prompts
			if (mgr && !mgr.IsGetInAndOutBlockedByDoorUser(m_iDoor))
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
		if (!m_bR3DAllowMissionBoarding && R3D_NoBoarding.Blocks(GetOwner()))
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
	//! Runs on the server, which alone knows which seats are kept for someone: it chooses the seat and sends the user in.
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		ChimeraCharacter character = ChimeraCharacter.Cast(pUserEntity);
		if (!Replication.IsServer() || !character || SCR_ScriptedUserAction.IsUserPlayingBlockingAnimation(character))
			return;
		SCR_CompartmentAccessComponent access = SCR_CompartmentAccessComponent.Cast(character.GetCompartmentAccessComponent());
		if (!access || access.IsInCompartment() || access.IsGettingIn())
			return;
		// The one before may not have started yet on their own machine. Two sent to the same door at once leave the second
		// one stuck in the middle of getting in.
		float now = GetGame().GetWorld().GetWorldTime();
		if (m_Sent && m_Sent != pUserEntity && now < m_fSentUntil)
		{
			CompartmentAccessComponent sent = CompartmentAccessComponent.Cast(m_Sent.FindComponent(CompartmentAccessComponent));
			if (sent && !sent.IsInCompartment())
				return;
		}
		BaseCompartmentSlot seat = FindFreeSeat(pUserEntity);
		if (!seat)
			return;
		m_Sent = pUserEntity;
		m_fSentUntil = now + CLAIM_TIME;
		access.R3D_GetInThroughDoor(seat, m_iDoor);
	}

	//------------------------------------------------------------------------------------------------
	override bool HasLocalEffectOnlyScript()
	{
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBroadcastScript()
	{
		return false;
	}
}

//! Boarding through a door, asked for by the server (Arma Reforger). Vanilla's MoveInVehicle does the same without the way in.
modded class SCR_CompartmentAccessComponent
{
	//------------------------------------------------------------------------------------------------
	//! Server: the machine this character belongs to boards the seat through the door with this index
	void R3D_GetInThroughDoor(notnull BaseCompartmentSlot seat, int door)
	{
		RplComponent rpl = RplComponent.Cast(seat.GetOwner().FindComponent(RplComponent));
		if (rpl)
			Rpc(R3D_RpcDo_GetInThroughDoor, rpl.Id(), seat.GetCompartmentSlotID(), door);
	}

	//------------------------------------------------------------------------------------------------
	[RplRpc(RplChannel.Reliable, RplRcver.Owner)]
	protected void R3D_RpcDo_GetInThroughDoor(RplId part, int slotID, int door)
	{
		RplComponent rpl = RplComponent.Cast(Replication.FindItem(part));
		if (!rpl)
			return;
		BaseCompartmentManagerComponent mgr = BaseCompartmentManagerComponent.Cast(rpl.GetEntity().FindComponent(BaseCompartmentManagerComponent));
		if (!mgr)
			return;
		BaseCompartmentSlot seat = mgr.FindCompartment(slotID);
		// the door stays open for the next passenger; the door action closes it
		// taken, or the door is in use, since the server chose it: starting now would never finish
		if (seat && !seat.GetOccupant() && !mgr.IsGetInAndOutBlockedByDoorUser(door))
			GetInVehicle(seat.GetOwner(), seat, false, door, ECloseDoorAfterActions.LEAVE_OPEN, false);
	}
}
