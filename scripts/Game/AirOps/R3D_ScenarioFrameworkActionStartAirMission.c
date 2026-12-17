// Arma Reforger (Enfusion) - Scenario Framework action: start an R3D air mission (R3D_AirMissionEntity) placed in the world
[BaseContainerProps(), SCR_ContainerActionTitle()]
class R3D_ScenarioFrameworkActionStartAirMission : SCR_ScenarioFrameworkActionBase
{
	[Attribute(desc: "The air mission entity (optional when the action is on a slot that spawns it)")]
	ref SCR_ScenarioFrameworkGet m_Getter;

	[Attribute("", UIWidgets.EditBox, "Or: the mission entity's name in the world")]
	string m_sMissionName;

	override void OnActivate(IEntity object)
	{
		if (!CanActivate())
			return;
		IEntity entity;
		if (!m_sMissionName.IsEmpty())
			entity = GetGame().GetWorld().FindEntityByName(m_sMissionName);
		else if (!ValidateInputEntity(object, m_Getter, entity))
			return;
		R3D_AirMissionEntity mission = R3D_AirMissionEntity.Cast(entity);
		if (!mission)
		{
			Print("R3D_ScenarioFrameworkActionStartAirMission: no R3D_AirMissionEntity '" + m_sMissionName + "'", LogLevel.WARNING);
			return;
		}
		string why = mission.StartMission();
		if (!why.IsEmpty())
			Print("R3D_ScenarioFrameworkActionStartAirMission: " + mission.GetName() + " not started: " + why, LogLevel.WARNING);
	}
}
