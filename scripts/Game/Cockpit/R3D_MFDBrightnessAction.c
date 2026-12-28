//! Cockpit control that steps the MFD brightness up or down (one action per direction on the panel lighting control).
//! The level is the replicated signal "MFDBrightness" (0..1), set on the server through the airplane controller;
//! R3D_MFDComponent dims every screen's text, and with it the screens' glow, by that level.
//! With another signal in m_sSignal it steps another brightness, e.g. "PanelLighting" for the glowing lettering of the panels
//! (R3D_PanelLampGroup.m_sLevelSignal), or "FloodLighting" for the cabin lights (R3D_CabinLightGroup.m_sLevelSignal). The UIInfo name is then the prompt, with the level behind it.
class R3D_MFDBrightnessAction : ScriptedUserAction
{
	static const string SIGNAL = "MFDBrightness";
	static const float DEFAULT = 0.5;	// until the control is used

	[Attribute("0.1", UIWidgets.Slider, "Brightness change per use; negative dims", "-1 1 0.05")]
	protected float m_fStep;

	[Attribute(SIGNAL, UIWidgets.EditBox, "Signal that holds the brightness, 0..1")]
	protected string m_sSignal;

	[Attribute("0.1", UIWidgets.Slider, "Lowest brightness", "0 1 0.05")]
	protected float m_fMin;

	[Attribute("0.5", UIWidgets.Slider, "Brightness until the control has been used; the same value as in what it dims (e.g. 0 for lights that start off)", "0 1 0.05")]
	protected float m_fDefault;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected SignalsManagerComponent m_Signals;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Controller = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Signals = SignalsManagerComponent.Cast(pOwnerEntity.FindComponent(SignalsManagerComponent));
	}

	//! Current brightness, DEFAULT until the control has been used. With the controller given, the level the server last
	//! set counts, which is the same on every machine; this machine's own copy of the signal may not be
	static float GetBrightness(SignalsManagerComponent signals, string signal = SIGNAL, ADM_AirplaneControllerComponent controller = null)
	{
		if (controller && controller.IsSignalSet(signal))
			return controller.GetSetSignal(signal, DEFAULT);
		if (!signals)
			return DEFAULT;
		int idx = signals.FindSignal(signal);
		if (idx == -1)
			return DEFAULT;
		return signals.GetSignalValue(idx);
	}

	//! The level the server last set, the same on every machine
	protected float Level()
	{
		if (!m_Controller)
			return GetBrightness(m_Signals, m_sSignal);
		return m_Controller.GetSetSignal(m_sSignal, m_fDefault);
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Controller || !m_Controller.TakeAction())
			return;
		float level = Math.Clamp(Level() + m_fStep, m_fMin, 1);
		// round to whole steps so repeated presses land on the same levels
		level = Math.Round(level * 20) / 20;
		m_Controller.Rpc_Server_SetSignalValue(m_sSignal, level);
	}

	override bool GetActionNameScript(out string outName)
	{
		if (m_sSignal != SIGNAL)
		{
			string shown = m_sSignal;
			if (GetUIInfo())
				shown = WidgetManager.Translate(GetUIInfo().GetName());
			outName = string.Format("%1 (%2%%)", shown, Math.Round(Level() * 100));
			return true;
		}
		string key = "#R3D-UI_MFDBrightnessUp";
		if (m_fStep < 0)
			key = "#R3D-UI_MFDBrightnessDown";
		outName = WidgetManager.Translate(key, Math.Round(Level() * 100).ToString() + "%");
		return true;
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.ABOARD);
		if (!why.IsEmpty())
		{
			SetCannotPerformReason(why);
			return false;
		}
		float level = Level();
		if (m_fStep > 0 && level >= 1)
		{
			SetCannotPerformReason("#R3D-UI_FullBrightness");
			return false;
		}
		if (m_fStep < 0 && level <= m_fMin + 0.001)
		{
			SetCannotPerformReason("#R3D-UI_MinimumBrightness");
			return false;
		}
		return true;
	}
}
