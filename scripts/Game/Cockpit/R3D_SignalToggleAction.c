//! Cockpit control that switches a vehicle signal between 0 and 1, e.g. stowing and deploying a head-up display.
//! The signal is set on the server through the airplane controller and replicated; the vehicle's anim graph can read it
//! (AnimVariables in the vehicle animation) and components such as R3D_HUDComponent react to it.
class R3D_SignalToggleAction : ScriptedUserAction
{
	[Attribute("HUDStowL", UIWidgets.EditBox, "Vehicle signal: 0 off, 1 on")]
	protected string m_sSignal;

	[Attribute("Stow HUD", UIWidgets.EditBox, "Action name when the signal is 0 (performing sets it to 1)")]
	protected string m_sOnName;

	[Attribute("Deploy HUD", UIWidgets.EditBox, "Action name when the signal is 1 (performing sets it to 0)")]
	protected string m_sOffName;

	[Attribute("0", UIWidgets.ComboBox, "Who may use it (ANYONE: only people aboard while the aircraft moves)", enums: ParamEnumArray.FromEnum(R3D_ECrewRole))]
	protected R3D_ECrewRole m_eWho;

	protected ADM_AirplaneControllerComponent m_Controller;
	protected SignalsManagerComponent m_Signals;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Controller = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Signals = SignalsManagerComponent.Cast(pOwnerEntity.FindComponent(SignalsManagerComponent));
	}

	//! True when the signal is on (above one half), the same on every machine; false when it does not exist yet
	static bool IsOn(ADM_AirplaneControllerComponent controller, SignalsManagerComponent signals, string signal)
	{
		if (!signals || signal.IsEmpty())
			return false;
		float value;
		int idx = signals.FindSignal(signal);
		if (idx != -1)
			value = signals.GetSignalValue(idx);
		if (controller)
			value = controller.GetSetSignal(signal, value);
		return value > 0.5;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!m_Controller || !m_Controller.TakeAction())
			return;
		float value = 1;
		if (IsOn(m_Controller, m_Signals, m_sSignal))
			value = 0;
		m_Controller.Rpc_Server_SetSignalValue(m_sSignal, value);
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, m_eWho);
		// from outside: an AI flight's doors stay as they are
		if (why.IsEmpty() && R3D_NoBoarding.Blocks(GetOwner()) && !R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.ABOARD).IsEmpty())
			why = "#R3D-UI_AISupplyFlight";
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	override bool GetActionNameScript(out string outName)
	{
		if (IsOn(m_Controller, m_Signals, m_sSignal))
			outName = m_sOffName;
		else
			outName = m_sOnName;
		return true;
	}
}
