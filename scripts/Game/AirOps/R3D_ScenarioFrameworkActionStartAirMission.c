// Arma Reforger (Enfusion) - Scenario Framework action: start an R3D air mission (R3D_AirMissionEntity) placed in the world
[BaseContainerProps(), SCR_ContainerActionTitle()]
class R3D_ScenarioFrameworkActionStartAirMission : SCR_ScenarioFrameworkActionBase
{
	[Attribute(desc: "The air mission entity (optional when the action is on a slot that spawns it)")]
	ref SCR_ScenarioFrameworkGet m_Getter;

	[Attribute("", UIWidgets.EditBox, "Or: the mission entity's name in the world")]
	string m_sMissionName;

	[Attribute("0", UIWidgets.CheckBox, "Player request (only when the activating object is the requesting character)")]
	bool m_bPlayerRequest;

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
		// Automatic actions may pass an arbitrary group member as the object.
		string why;
		if (m_bPlayerRequest)
			why = mission.RequestMission(object);
		else
			why = mission.StartMission();
		if (!why.IsEmpty())
			Print("R3D_ScenarioFrameworkActionStartAirMission: " + mission.GetName() + " not started: " + why, LogLevel.WARNING);
	}
}

//! Optional action for a mission maker's radio or other interaction point. The caller is the user, not the radio.
class R3D_RequestAirMissionAction : ScriptedUserAction
{
	[Attribute("", UIWidgets.EditBox, "Name of the placed air mission to call in")]
	protected string m_sMissionName;

	protected ref R3D_CallLimit m_Limit = new R3D_CallLimit(1, 3);	// server

	override bool GetActionNameScript(out string outName)
	{
		outName = "Request air mission";
		return true;
	}

	override bool CanBroadcastScript()
	{
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !R3D_CrewAccess.IsFit(pUserEntity) || !m_Limit.TakeNow())
			return;
		R3D_AirMissionEntity mission = R3D_AirMissionEntity.Cast(GetGame().GetWorld().FindEntityByName(m_sMissionName));
		string why = "Air mission not found";
		if (mission)
			why = mission.RequestMission(pUserEntity);
		if (!why.IsEmpty())
		{
			int id = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(pUserEntity);
			if (id > 0)
				R3D_AirResupplySystem.NotifyPlayer(id, why);
		}
	}
}
