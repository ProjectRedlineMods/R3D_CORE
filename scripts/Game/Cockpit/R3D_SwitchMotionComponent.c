//! A switch whose position the vehicle's anim graph shows
[BaseContainerProps(), SCR_BaseContainerCustomTitleField("m_sMotionSignal")]
class R3D_SwitchMotion : R3D_SwitchState
{
	[Attribute("", UIWidgets.EditBox, "Vehicle signal that gets 1 while the switch is on and 0 while it is off. The anim graph reads it (AnimVariables) and turns the bone")]
	string m_sMotionSignal;

	[Attribute("", UIWidgets.EditBox, "Dial: signal set by the crew (e.g. MFDBrightness) whose value is passed on instead of on or off")]
	string m_sLevelSignal;

	[Attribute("0.5", UIWidgets.EditBox, "Dial: value until the crew has used it")]
	float m_fLevelDefault;

	int m_iMotionSignal = -1;

	float GetPosition(IEntity aircraft)
	{
		if (m_sLevelSignal.IsEmpty())
			return Math.Max(GetState(aircraft), 0);
		ADM_AirplaneControllerComponent controller = R3D_CrewAccess.ControllerOf(aircraft);
		if (!controller)
			return m_fLevelDefault;
		return controller.GetSetSignal(m_sLevelSignal, m_fLevelDefault);
	}
}

[ComponentEditorProps(category: "R3D/Aircraft", description: "Moves cockpit switches with what they control")]
class R3D_SwitchMotionComponentClass : ScriptComponentClass
{
}

//! Feeds the position of the cockpit switches to the vehicle's anim graph. Visual only: every machine reads the replicated
//! state for itself, and a dedicated server does nothing.
class R3D_SwitchMotionComponent : ScriptComponent
{
	[Attribute("", UIWidgets.Object, "The switches that move")]
	protected ref array<ref R3D_SwitchMotion> m_aSwitches;

	protected SignalsManagerComponent m_Signals;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_aSwitches || m_aSwitches.IsEmpty())
			return;
		m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (m_Signals)
			GetGame().GetCallqueue().CallLater(Update, 100, true);
	}

	protected void Update()
	{
		foreach (R3D_SwitchMotion s : m_aSwitches)
		{
			if (s.m_iMotionSignal == -1)
				s.m_iMotionSignal = m_Signals.AddOrFindSignal(s.m_sMotionSignal);
			m_Signals.SetSignalValue(s.m_iMotionSignal, s.GetPosition(GetOwner()));
		}
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(Update);
		super.OnDelete(owner);
	}
}
