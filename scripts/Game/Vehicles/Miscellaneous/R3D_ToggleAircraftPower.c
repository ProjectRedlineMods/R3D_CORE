class R3D_ToggleAircraftPower : ScriptedUserAction
{
	[Attribute("0", UIWidgets.CheckBox, "Switching the battery off shuts the APU down with it")]
	protected bool m_bStopsAPU;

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
			if (m_bStopsAPU && m_AirplaneController.GetPowerStatus() && m_AirplaneController.GetAPUStatus())
				m_AirplaneController.Rpc_Server_ToggleAPU();
			m_AirplaneController.Rpc_Server_TogglePower();
		}
	}
	
	override bool GetActionNameScript(out string outName)
	{
		if (m_AirplaneController.GetPowerStatus())
		{
			outName = "#R3D-UI_BatteryOff2";
		}
		else
		{
			outName = "#R3D-UI_BatteryOn";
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