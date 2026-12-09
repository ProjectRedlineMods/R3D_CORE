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

	protected ADM_AirplaneControllerComponent m_Controller;
	protected SignalsManagerComponent m_Signals;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Controller = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Signals = SignalsManagerComponent.Cast(pOwnerEntity.FindComponent(SignalsManagerComponent));
	}

	//! True when the signal is on (above one half); false when it does not exist yet
	static bool IsOn(SignalsManagerComponent signals, string signal)
	{
		if (!signals || signal.IsEmpty())
			return false;
		int idx = signals.FindSignal(signal);
		if (idx == -1)
			return false;
		return signals.GetSignalValue(idx) > 0.5;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !m_Controller)
			return;
		float value = 1;
		if (IsOn(m_Signals, m_sSignal))
			value = 0;
		m_Controller.Rpc_Server_SetSignalValue(m_sSignal, value);
	}

	override bool GetActionNameScript(out string outName)
	{
		if (IsOn(m_Signals, m_sSignal))
			outName = m_sOffName;
		else
			outName = m_sOnName;
		return true;
	}
}
