[ComponentEditorProps(category: "R3D/Vehicles", description: "Folding seats on a vehicle seat part: the part shows its folded mesh until the seats are lowered.")]
class R3D_FoldingSeatComponentClass : R3D_AircraftFrameComponentClass
{
}

//! Folding seats (e.g. a transport's folded cargo seats). Put it on the seat part that holds the seats' compartments.
//! The seats count as lowered while the vehicle signal is set, and always while someone sits in one: getting in
//! (from a door or at the seat) lowers them, so no one ever sits on a folded seat. When someone sits, the server
//! sets the signal, so the seats stay down after they get out. The signal is replicated, so every machine shows
//! the same mesh. R3D_FoldSeatAction lowers and raises them by hand.
class R3D_FoldingSeatComponent : R3D_AircraftFrameComponent	// (a plain component gets no frames on other players' machines: they saw the seats stay folded)
{
	[Attribute("", UIWidgets.EditBox, "Vehicle signal holding the lowered state (0 folded, 1 lowered); one per seat part")]
	protected string m_sSignal;

	[Attribute("", UIWidgets.ResourceNamePicker, "Mesh of the lowered seats", "xob")]
	protected ResourceName m_LoweredMesh;

	// the loaded resources are kept: a VObject is only valid while its resource is held
	protected ref Resource m_FoldedResource;
	protected ref Resource m_LoweredResource;
	protected VObject m_FoldedObject;
	protected VObject m_LoweredObject;
	protected SignalsManagerComponent m_Signals;
	protected BaseCompartmentManagerComponent m_Compartments;
	protected int m_iSignal = -1;
	protected bool m_bLowered;
	protected bool m_bBound;
	protected bool m_bVisual;	// not on a dedicated server: the meshes are only loaded and swapped where they are seen
	protected float m_fCheckTimer;
	protected ref array<BaseCompartmentSlot> m_aSlots = {};
	protected const float CHECK_INTERVAL = 0.1;	// occupancy and signal checked 10 times a second, not every frame

	//------------------------------------------------------------------------------------------------
	string GetSignalName()
	{
		return m_sSignal;
	}

	//------------------------------------------------------------------------------------------------
	//! Lowered by the signal or by someone sitting in one of the seats
	bool IsLowered()
	{
		return SignalLowered() || IsOccupied();
	}

	//------------------------------------------------------------------------------------------------
	bool IsOccupied()
	{
		if (!m_Compartments)
			return false;
		m_aSlots.Clear();
		m_Compartments.GetCompartments(m_aSlots);
		foreach (BaseCompartmentSlot slot : m_aSlots)
		{
			// reserved: a character is getting in, so the seat comes down as they start to sit
			if (slot.IsOccupied() || slot.IsReserved())
				return true;
		}
		return false;
	}

	//------------------------------------------------------------------------------------------------
	//! Server only: lower or raise the seats. Raising is refused while someone sits in them.
	void SetLoweredServer(bool lowered)
	{
		if (!Replication.IsServer() || !m_Signals)
			return;
		if (!lowered && IsOccupied())
			return;
		float value = 0;
		if (lowered)
			value = 1;
		ADM_AirplaneControllerComponent controller = ADM_AirplaneControllerComponent.Cast(GetOwner().GetRootParent().FindComponent(ADM_AirplaneControllerComponent));
		if (controller)
		{
			controller.Rpc_Server_SetSignalValue(m_sSignal, value);
		}
		else
		{
			int idx = m_Signals.AddOrFindMPSignal(m_sSignal, 0, 30, 0, SignalCompressionFunc.None);
			m_Signals.SetSignalValue(idx, value);
		}
		m_iSignal = m_Signals.FindSignal(m_sSignal);
		Apply();
	}

	//------------------------------------------------------------------------------------------------
	protected ADM_AirplaneControllerComponent m_Controller;

	protected bool SignalLowered()
	{
		if (!m_Signals)
			return false;
		// what the server last set, the same on every machine: a machine's own copy of the signal can go back to 0
		if (!m_Controller)
			m_Controller = ADM_AirplaneControllerComponent.Cast(GetOwner().GetRootParent().FindComponent(ADM_AirplaneControllerComponent));
		if (m_Controller && m_Controller.IsSignalSet(m_sSignal))
			return m_Controller.GetSetSignal(m_sSignal, 0) > 0.5;
		if (m_iSignal < 0)
			m_iSignal = m_Signals.FindSignal(m_sSignal);
		return m_iSignal >= 0 && m_Signals.GetSignalValue(m_iSignal) > 0.5;
	}

	//------------------------------------------------------------------------------------------------
	protected void Bind(IEntity owner)
	{
		m_bBound = true;
		m_Signals = SignalsManagerComponent.Cast(owner.GetRootParent().FindComponent(SignalsManagerComponent));
		m_Compartments = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		m_bVisual = !System.IsConsoleApp();
		if (!m_bVisual)
			return;
		VObject folded = owner.GetVObject();
		if (folded)
		{
			m_FoldedResource = Resource.Load(folded.GetResourceName());
			if (m_FoldedResource && m_FoldedResource.IsValid())
				m_FoldedObject = m_FoldedResource.GetResource().ToVObject();
		}
		if (!m_LoweredMesh.IsEmpty())
		{
			m_LoweredResource = Resource.Load(m_LoweredMesh);
			if (m_LoweredResource && m_LoweredResource.IsValid())
				m_LoweredObject = m_LoweredResource.GetResource().ToVObject();
		}
		if (!m_LoweredObject)
			Print(string.Format("R3D_FoldingSeatComponent: lowered mesh '%1' not loaded on %2", m_LoweredMesh, owner), LogLevel.WARNING);
	}

	//------------------------------------------------------------------------------------------------
	protected void Apply()
	{
		ApplyState(IsLowered());
	}

	protected void ApplyState(bool lowered)
	{
		if (lowered == m_bLowered)
			return;
		m_bLowered = lowered;
		VObject obj = m_FoldedObject;
		if (lowered)
			obj = m_LoweredObject;
		if (obj && m_bVisual)
			GetOwner().SetObject(obj, "");
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!m_bBound)
			Bind(owner);
		m_fCheckTimer -= timeSlice;
		if (m_fCheckTimer > 0)
			return;
		m_fCheckTimer = CHECK_INTERVAL;
		bool occupied = IsOccupied();
		bool signalled = SignalLowered();
		// someone sat down: keep the seats down for everyone after they get up again
		if (occupied && !signalled && Replication.IsServer())
			SetLoweredServer(true);
		ApplyState(occupied || SignalLowered());
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		SetEventMask(owner, EntityEvent.FRAME);
	}
}

//! Lowers or raises a part's folding seats (R3D_FoldingSeatComponent with the same signal). Put it on the vehicle,
//! in the contexts at the seats. Raising is only offered while the seats are empty.
class R3D_FoldSeatAction : ScriptedUserAction
{
	[Attribute("", UIWidgets.EditBox, "Signal of the R3D_FoldingSeatComponent this action works")]
	protected string m_sSignal;

	[Attribute("Seats", UIWidgets.EditBox, "Name in the prompt, e.g. 'Lower Seats'")]
	protected string m_sSeatName;

	protected R3D_FoldingSeatComponent m_Seat;

	//------------------------------------------------------------------------------------------------
	R3D_FoldingSeatComponent GetSeat()
	{
		if (m_Seat)
			return m_Seat;
		IEntity child = GetOwner().GetChildren();
		while (child)
		{
			R3D_FoldingSeatComponent fs = R3D_FoldingSeatComponent.Cast(child.FindComponent(R3D_FoldingSeatComponent));
			if (fs && fs.GetSignalName() == m_sSignal)
			{
				m_Seat = fs;
				break;
			}
			child = child.GetSibling();
		}
		return m_Seat;
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBeShownScript(IEntity user)
	{
		R3D_FoldingSeatComponent seat = GetSeat();
		if (!seat)
			return false;
		// a raised seat can't be raised while someone sits in it
		return !seat.IsLowered() || !seat.IsOccupied();
	}

	//------------------------------------------------------------------------------------------------
	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.ANYONE);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	//------------------------------------------------------------------------------------------------
	override bool GetActionNameScript(out string outName)
	{
		R3D_FoldingSeatComponent seat = GetSeat();
		if (seat && seat.IsLowered())
			outName = WidgetManager.Translate("#R3D-UI_Raise", m_sSeatName);
		else
			outName = WidgetManager.Translate("#R3D-UI_Lower", m_sSeatName);
		return true;
	}

	//------------------------------------------------------------------------------------------------
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		R3D_FoldingSeatComponent seat = GetSeat();
		if (seat && R3D_CrewAccess.TakeAction(pOwnerEntity))
			seat.SetLoweredServer(!seat.IsLowered());
	}
}
