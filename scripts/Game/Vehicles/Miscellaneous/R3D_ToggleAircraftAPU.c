class R3D_ToggleAircraftAPU : ScriptedUserAction
{
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
	}
	
	//! Why the switch does nothing now, "" when it works: it starts on the battery and can always be stopped. Asked again on
	//! the server.
	protected string WhyNotSwitch()
	{
		if (!m_AirplaneController)
			return "Not available";
		if (!m_AirplaneController.GetAPUStatus() && !m_AirplaneController.GetPowerStatus())
			return "Battery off";
		return "";
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_AirplaneController && WhyNotSwitch().IsEmpty() && m_AirplaneController.TakeAction())
		{
			m_AirplaneController.Rpc_Server_ToggleAPU();
		}
	}
	
	override bool GetActionNameScript(out string outName)
	{
		if (m_AirplaneController.GetAPUStatus())
		{
			outName = "Stop APU";
		}
		else
		{
			outName = "Start APU";
		}
		return true;
	}
	
	override bool CanBeShownScript(IEntity user)
	{
		return m_AirplaneController && (m_AirplaneController.GetPowerStatus() || m_AirplaneController.GetAPUStatus());
	}
	
	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		if (why.IsEmpty())
			why = WhyNotSwitch();
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}