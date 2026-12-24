class R3D_AircraftAutostart : ScriptedUserAction
{
	ADM_AirplaneControllerComponent m_AirplaneController;
	ADM_AirplaneInput m_Input;
	
	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_AirplaneController = ADM_AirplaneControllerComponent.Cast(pOwnerEntity.FindComponent(ADM_AirplaneControllerComponent));
		m_Input = ADM_AirplaneInput.Cast(pOwnerEntity.FindComponent(ADM_AirplaneInput));
	}
	
	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_AirplaneController && m_AirplaneController.TakeAction())
		{
			m_AirplaneController.Rpc_Server_TogglePower();
		}
	}
	
	override bool GetActionNameScript(out string outName)
	{
		outName = "Perform Autostart";
		return true;
	}
	
	override bool CanBePerformedScript(IEntity user)
	{
		return !m_AirplaneController.IsAirplaneEngineOn() && R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT).IsEmpty();
	}
	
	override bool CanBeShownScript(IEntity user)
	{
		return m_Input.IsControlActive();
	}
}