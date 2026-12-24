//! One seat of an aircraft that its occupant can turn in steps
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sSeat")]
class R3D_SwivelSeat
{
	[Attribute("", UIWidgets.EditBox, "The seat: its compartment unique name")]
	string m_sSeat;

	[Attribute("", UIWidgets.EditBox, "Local signal with the seat's angle, degrees, positive to the occupant's right (drives the animation graph)")]
	string m_sSignal;

	[Attribute("-90 90 0", UIWidgets.EditBox, "Furthest it turns to the left and to the right, degrees (third number unused)")]
	vector m_vLimits;

	[Attribute("90", UIWidgets.EditBox, "One turn, degrees")]
	float m_fStep;

	[Attribute("60", UIWidgets.EditBox, "Turning speed, degrees a second")]
	float m_fSpeed;

	[Attribute(desc: "What the occupant faces, for the action text: straight, one step to a side, two steps ...")]
	ref array<string> m_aFacing;

	// The reliable live message and the stream-in snapshot carry exactly the same arc (start, target, unused) and absolute
	// end time.
	vector m_vArc;
	WorldTimestamp m_End;
	int m_iSignal = -1;
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Seats that turn in steps")]
class R3D_SwivelSeatComponentClass : ScriptComponentClass
{
}

//! Seats that turn in steps (Arma Reforger), for example a loadmaster's beside a door. A step is one server decision; the
//! animation graph on each machine gets a local angle through a signal. The occupant turns it with R3D_TurnSeatAction.
class R3D_SwivelSeatComponent : ScriptComponent
{
	[Attribute(desc: "The seats that turn")]
	protected ref array<ref R3D_SwivelSeat> m_aSeats;

	protected SignalsManagerComponent m_Signals;
	protected ChimeraWorld m_World;
	protected bool m_bTurning;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (!m_aSeats)
			m_aSeats = {};
		Restore();
	}

	// A replica can receive its snapshot before the aircraft finishes binding.
	// Retry missing handles on initialization, stream-in and new requests.
	protected bool BindSignals()
	{
		if (m_World && m_Signals)
			return true;
		if (!GetGame() || !GetGame().InPlayMode() || !GetOwner())
			return false;
		m_World = ChimeraWorld.CastFrom(GetOwner().GetWorld());
		SignalsManagerComponent signals = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (!m_World || !signals)
			return false;
		// the local signals already bound by the vehicle's animation
		foreach (R3D_SwivelSeat seat : m_aSeats)
		{
			seat.m_iSignal = signals.AddOrFindSignal(seat.m_sSignal);
			if (seat.m_iSignal < 0)
				return false;	// tried again with the next request
		}
		m_Signals = signals;
		return true;
	}

	override void OnDelete(IEntity owner)
	{
		if (m_bTurning && GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Advance);

		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	// Broadcast reaches current replicas. Joining or re-streaming creates a new
	// replica, which gets the latest arcs even when the seats are empty.
	override bool RplSave(ScriptBitWriter writer)
	{
		foreach (R3D_SwivelSeat seat : m_aSeats)
		{
			writer.WriteVector(seat.m_vArc);
			writer.Write(seat.m_End, 64);
		}
		return true;
	}

	override bool RplLoad(ScriptBitReader reader)
	{
		foreach (R3D_SwivelSeat seat : m_aSeats)
		{
			reader.ReadVector(seat.m_vArc);
			reader.Read(seat.m_End, 64);
		}
		Restore();
		return true;
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Broadcast)]
	protected void RpcDo_Turn(int index, vector arc, WorldTimestamp deadline)
	{
		if (index < 0 || index >= m_aSeats.Count())
			return;
		R3D_SwivelSeat seat = m_aSeats[index];
		if (seat.m_End && !seat.m_End.Less(deadline))
			return;
		seat.m_vArc = arc;
		seat.m_End = deadline;
		if (BindSignals())
			StartTurning();
	}

	protected void Restore()
	{
		if (!BindSignals())
			return;

		// A parked snapshot must be visible immediately, without replaying the
		// last button press. The same path handles either initialization order.
		if (SampleAll(false))
			StartTurning();
	}

	protected void StartTurning()
	{
		if (m_bTurning)
			return;
		m_bTurning = true;
		// A remote aircraft may have no entity frame events. Run one game
		// queue callback for all seats, only while there is travel remaining.
		GetGame().GetCallqueue().CallLater(Advance, 0, true);
	}

	//! True while a seat still turns
	protected bool SampleAll(bool smooth)
	{
		WorldTimestamp now = m_World.GetServerTimestamp();
		bool moving = false;
		foreach (R3D_SwivelSeat seat : m_aSeats)
		{
			if (Sample(seat, now, smooth))
				moving = true;
		}
		return moving;
	}

	protected bool Sample(R3D_SwivelSeat seat, WorldTimestamp now, bool smooth)
	{
		if (seat.m_iSignal < 0)
			return false;

		float yaw = seat.m_vArc[1];
		bool moving = seat.m_End && now.Less(seat.m_End);
		if (moving)
		{
			float remaining = seat.m_fSpeed * seat.m_End.DiffSeconds(now);
			yaw += Math.Clamp(seat.m_vArc[0] - yaw, -remaining, remaining);
		}

		float last = m_Signals.GetSignalValue(seat.m_iSignal);
		if (smooth)
		{
			// Limit catch-up even if several reliable messages arrived together.
			float travel = seat.m_fSpeed * 1.15 * m_World.GetTimeSlice();
			if (Math.AbsFloat(yaw - last) > travel)
			{
				yaw = last + Math.Clamp(yaw - last, -travel, travel);
				moving = true;
			}
		}
		if (yaw != last)
			m_Signals.SetSignalValue(seat.m_iSignal, yaw);
		return moving;
	}

	protected void Advance()
	{
		if (SampleAll(!Replication.IsServer()))
			return;

		m_bTurning = false;
		GetGame().GetCallqueue().Remove(Advance);
	}

	//------------------------------------------------------------------------------------------------
	//! The turning seat with this compartment name, -1 for none
	int FindSeat(string name)
	{
		foreach (int i, R3D_SwivelSeat seat : m_aSeats)
		{
			if (seat.m_sSeat == name)
				return i;
		}
		return -1;
	}

	//! What the occupant would face after a turn from where the seat stands or is going, "" when nothing is set for it
	string GetTurnName(int index, bool turnRight)
	{
		if (index < 0 || index >= m_aSeats.Count())
			return "";
		R3D_SwivelSeat seat = m_aSeats[index];
		if (!seat.m_aFacing || seat.m_aFacing.IsEmpty() || seat.m_fStep <= 0)
			return "";
		float target = seat.m_vArc[1] - seat.m_fStep;
		if (turnRight)
			target = seat.m_vArc[1] + seat.m_fStep;
		float turned = Math.AbsFloat(Math.Clamp(target, seat.m_vLimits[0], seat.m_vLimits[1]));
		int steps = Math.Round(turned / seat.m_fStep);
		return seat.m_aFacing[Math.Min(steps, seat.m_aFacing.Count() - 1)];
	}

	//------------------------------------------------------------------------------------------------
	//! May this occupant turn the seat, and with execute (server) do it. Both use the seat the user sits in, never an index
	//! or angle that a client sent.
	bool Step(BaseCompartmentSlot slot, IEntity user, bool turnRight, bool execute)
	{
		if (!slot || slot.GetOwner() != GetOwner() || !user || slot.GetOccupant() != user)
			return false;
		if (!BindSignals())
			return false;

		ChimeraCharacter character = ChimeraCharacter.Cast(user);
		if (!character || !character.GetCharacterController() || character.GetCharacterController().GetLifeState() != ECharacterLifeState.ALIVE)
			return false;
		CompartmentAccessComponent access = character.GetCompartmentAccessComponent();
		if (!access || access.GetCompartment() != slot || access.IsGettingIn() || access.IsGettingOut() || access.IsSwitchingSeatsAnim())
			return false;
		if (execute && (!Replication.IsServer() || GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(user) <= 0))
			return false;

		int index = FindSeat(slot.GetCompartmentUniqueName());
		if (index < 0)
			return false;
		R3D_SwivelSeat seat = m_aSeats[index];
		WorldTimestamp now = m_World.GetServerTimestamp();
		if (seat.m_fSpeed <= 0 || (seat.m_End && now.Less(seat.m_End)))
			return false;
		float start = seat.m_vArc[1];
		float delta = seat.m_fStep;
		if (!turnRight)
			delta = -delta;
		float target = Math.Clamp(start + delta, seat.m_vLimits[0], seat.m_vLimits[1]);
		if (target == start)
			return false;
		if (!execute)
			return true;

		WorldTimestamp deadline = now.PlusSeconds(Math.AbsFloat(target - start) / seat.m_fSpeed);
		vector arc = Vector(start, target, 0);
		RpcDo_Turn(index, arc, deadline);
		if (Replication.IsRunning())
			Rpc(RpcDo_Turn, index, arc, deadline);
		return true;
	}
}

//! Turns the seat the user sits in one step. The action is local; only a validated server step moves the seat.
class R3D_TurnSeatAction : CompartmentUserAction
{
	[Attribute("0", desc: "Turn right instead of left")]
	protected bool m_bRight;

	protected R3D_SwivelSeatComponent GetSwivel()
	{
		BaseCompartmentSlot seat = GetCompartmentSlot();
		if (!seat || !seat.GetOwner())
			return null;
		return R3D_SwivelSeatComponent.Cast(seat.GetOwner().FindComponent(R3D_SwivelSeatComponent));
	}

	override bool CanBeShownScript(IEntity user)
	{
		BaseCompartmentSlot seat = GetCompartmentSlot();
		return user && seat && seat.GetOccupant() == user;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		R3D_SwivelSeatComponent swivel = GetSwivel();
		return swivel && swivel.Step(GetCompartmentSlot(), user, m_bRight, false);
	}

	override bool GetActionNameScript(out string outName)
	{
		R3D_SwivelSeatComponent swivel = GetSwivel();
		if (!swivel)
			return false;
		string facing = swivel.GetTurnName(swivel.FindSeat(GetCompartmentSlot().GetCompartmentUniqueName()), m_bRight);
		if (facing.IsEmpty())
			return false;
		outName = WidgetManager.Translate("#R3D-UI_TurnSeatToFace", facing);
		return true;
	}

	override bool HasLocalEffectOnlyScript()
	{
		return true;
	}

	override bool CanBroadcastScript()
	{
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		SCR_PlayerController pc = SCR_PlayerController.Cast(GetGame().GetPlayerController());
		if (!pc || pc.GetControlledEntity() != pUserEntity || !CanBePerformedScript(pUserEntity))
			return;

		if (Replication.IsServer())
			GetSwivel().Step(GetCompartmentSlot(), pUserEntity, m_bRight, true);
		else
		{
			R3D_SwivelSeatComponent swivel = GetSwivel();
			pc.R3D_RequestSeatTurn(Replication.FindId(swivel), swivel.FindSeat(GetCompartmentSlot().GetCompartmentUniqueName()), m_bRight);
		}
	}
}

modded class SCR_PlayerController
{
	protected ref R3D_CallLimit m_R3DSeatTurnLimit;	// server

	// Turn requests run on the player's controller: a passenger can own the character while the server or the pilot owns the
	// aircraft. The client says which way, and which seat it means: one that arrives after the player has changed seats
	// turns nothing.
	void R3D_RequestSeatTurn(RplId swivel, int seat, bool turnRight)
	{
		Rpc(RpcAsk_R3DSeatTurn, swivel, seat, turnRight);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_R3DSeatTurn(RplId swivelId, int seatIndex, bool turnRight)
	{
		if (!m_R3DSeatTurnLimit)
			m_R3DSeatTurnLimit = new R3D_CallLimit(3, 5);
		ChimeraCharacter user = ChimeraCharacter.Cast(GetControlledEntity());
		if (!m_R3DSeatTurnLimit.TakeNow() || !R3D_CrewAccess.IsFit(user) || !user.GetCompartmentAccessComponent())
			return;
		BaseCompartmentSlot seat = user.GetCompartmentAccessComponent().GetCompartment();
		if (!seat || !seat.GetOwner())
			return;
		R3D_SwivelSeatComponent swivel = R3D_SwivelSeatComponent.Cast(seat.GetOwner().FindComponent(R3D_SwivelSeatComponent));
		if (swivel && swivel == Replication.FindItem(swivelId) && seatIndex == swivel.FindSeat(seat.GetCompartmentUniqueName()))
			swivel.Step(seat, user, turnRight, true);
	}
}
