//! Cockpit wiper switch (Arma Reforger, R3D): steps the replicated signal m_sSignal ("WiperMode") Off (0) -> Slow (1) -> Fast (2)
//! -> Off. The server sets it through the airplane controller; R3D_WindshieldRainComponent runs the wipers from it on
//! every machine and parks them when switched off.
class R3D_WiperModeAction : ScriptedUserAction
{
	[Attribute("WiperMode", UIWidgets.EditBox, "Signal the switch sets: the same name as m_sModeSignal on R3D_WindshieldRainComponent")]
	protected string m_sSignal;

	[Attribute("2", UIWidgets.EditBox, "Highest mode: 1 = on/off only, 2 = slow and fast")]
	protected int m_iMaxMode;

	[Attribute("1", UIWidgets.CheckBox, "Only someone in a pilot seat of this aircraft can use it")]
	protected bool m_bCrewOnly;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected SignalsManagerComponent m_Signals;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Controller = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Signals = SignalsManagerComponent.Cast(pOwnerEntity.FindComponent(SignalsManagerComponent));
	}

	//! Current mode 0..2 (0 until the switch has been used)
	static int GetMode(SignalsManagerComponent signals, string signal)
	{
		if (!signals)
			return 0;
		int idx = signals.FindSignal(signal);
		if (idx == -1)
			return 0;
		return Math.Round(signals.GetSignalValue(idx));
	}

	protected int NextMode()
	{
		int m = GetMode(m_Signals, m_sSignal) + 1;
		if (m > Math.Max(1, m_iMaxMode))
			m = 0;
		return m;
	}

	protected static string ModeName(int mode)
	{
		if (mode == 1)
			return "Slow";
		if (mode == 2)
			return "Fast";
		return "Off";
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Controller || !m_Signals)
			return;
		m_Controller.Rpc_Server_SetSignalValue(m_sSignal, NextMode());
	}

	override bool GetActionNameScript(out string outName)
	{
		int next = NextMode();
		if (m_iMaxMode <= 1)
		{
			if (next == 0)
				outName = "Wipers Off";
			else
				outName = "Wipers On";
			return true;
		}
		outName = string.Format("Wipers: %1 (now %2)", ModeName(next), ModeName(GetMode(m_Signals, m_sSignal)));
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Controller || !m_Signals)
		{
			SetCannotPerformReason("No wiper control");
			return false;
		}
		if (!m_bCrewOnly)
			return true;
		ChimeraCharacter ch = ChimeraCharacter.Cast(user);
		if (!ch || !ch.IsInVehicle())
		{
			SetCannotPerformReason("Pilot seat only");
			return false;
		}
		CompartmentAccessComponent access = ch.GetCompartmentAccessComponent();
		BaseCompartmentSlot slot;
		if (access)
			slot = access.GetCompartment();
		if (!slot || slot.GetOwner().GetRootParent() != GetOwner().GetRootParent() || !PilotCompartmentSlot.Cast(slot))
		{
			SetCannotPerformReason("Pilot seat only");
			return false;
		}
		return true;
	}
}
