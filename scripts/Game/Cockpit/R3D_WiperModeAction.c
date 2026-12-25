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

	//! The mode the server last set, the same on every machine
	protected int Mode()
	{
		int mode = GetMode(m_Signals, m_sSignal);
		if (m_Controller)
			mode = Math.Round(m_Controller.GetSetSignal(m_sSignal, mode));
		return mode;
	}

	protected int NextMode()
	{
		int m = Mode() + 1;
		if (m > Math.Max(1, m_iMaxMode))
			m = 0;
		return m;
	}

	protected static string ModeName(int mode)
	{
		if (mode == 1)
			return "#R3D-UI_Slow";
		if (mode == 2)
			return "#R3D-UI_Fast";
		return "#R3D-UI_Off";
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Controller || !m_Signals || !m_Controller.TakeAction())
			return;
		m_Controller.Rpc_Server_SetSignalValue(m_sSignal, NextMode());
	}

	override bool GetActionNameScript(out string outName)
	{
		int next = NextMode();
		if (m_iMaxMode <= 1)
		{
			if (next == 0)
				outName = "#R3D-UI_WipersOff";
			else
				outName = "#R3D-UI_WipersOn";
			return true;
		}
		outName = WidgetManager.Translate("#R3D-UI_Wipers", WidgetManager.Translate(ModeName(next)), WidgetManager.Translate(ModeName(Mode())));
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Controller || !m_Signals)
		{
			SetCannotPerformReason("#R3D-UI_NoWiperControl");
			return false;
		}
		R3D_ECrewRole who = R3D_ECrewRole.ABOARD;
		if (m_bCrewOnly)
			who = R3D_ECrewRole.PILOT;
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, who);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}
