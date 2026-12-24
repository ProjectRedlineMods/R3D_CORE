class R3D_ToggleAircraftGearAction : ScriptedUserAction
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
			m_AirplaneController.Rpc_Server_ToggleGear();
		}
	}
	
	override bool GetActionNameScript(out string outName)
	{
		bool GearDeployed = m_AirplaneController.IsGearDeployed();
		
		if (GearDeployed)
		{
			outName = "#R3D-UI_RaiseLandingGear";
		}
		else
		{
			outName = "#R3D-UI_LowerLandingGear";
		}
		return true;
	}
	
	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}
}