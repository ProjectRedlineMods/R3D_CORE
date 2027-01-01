//! Arma Reforger. An additional action on the existing autopilot control,
//! present only on aircraft configured with an operator station.
class R3D_SideOrbitAction : ScriptedUserAction
{
	override bool CanBeShownScript(IEntity user)
	{
		return R3D_CrewAccess.IsPilot(GetOwner(), user);
	}

	override bool CanBePerformedScript(IEntity user)
	{
		string why = R3D_CrewAccess.WhyNot(GetOwner(), user, R3D_ECrewRole.PILOT);
		R3D_AutopilotPanelComponent panel = R3D_AutopilotPanelComponent.Cast(GetOwner().FindComponent(R3D_AutopilotPanelComponent));
		if (!panel || !GetOwner().FindComponent(R3D_SideStationComponent))
			return false;
		if (why.IsEmpty())
			why = panel.WhyNotEngage();
		if (why.IsEmpty())
			return true;
		SetCannotPerformReason(why);
		return false;
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (!Replication.IsServer() || !CanBePerformedScript(pUserEntity) || !R3D_CrewAccess.TakeAction(pOwnerEntity))
			return;
		R3D_AutopilotComponent ap = R3D_AutopilotComponent.Cast(pOwnerEntity.FindComponent(R3D_AutopilotComponent));
		R3D_FlightProfile profile = R3D_FlightProfiles.For(R3D_FlightProfiles.PrefabOf(pOwnerEntity));
		if (!ap || !profile || !profile.HasSideOrbit())
			return;
		R3D_PlannedFlight flight = R3D_PlannedFlight.Find(pOwnerEntity);
		int player = GetGame().GetPlayerManager().GetPlayerIdFromControlledEntity(pUserEntity);
		if ((flight && (flight.IsUnderWay() || flight.CountTasksLeft() > 0)) || (ap.GetMode() != R3D_EAutopilotMode.OFF && ap.GetMode() != R3D_EAutopilotMode.HOLD))
		{
			R3D_AirResupplySystem.NotifyPlayer(player, "End the current order first");
			return;
		}
		float radius = profile.m_aSideRadii[0];
		vector left = -pOwnerEntity.GetTransformAxis(0);
		left[1] = 0;
		vector centre = pOwnerEntity.GetOrigin() + left.Normalized() * radius;
		if (!R3D_PlannedFlight.InFlightBounds(centre, radius))
		{
			R3D_AirResupplySystem.NotifyPlayer(player, "Orbit outside the flight area");
			return;
		}
		centre[1] = pOwnerEntity.GetWorld().GetSurfaceY(centre[0], centre[2]);
		ap.EngageOrbit(centre, radius, false, pOwnerEntity.GetOrigin()[1], profile.m_fSideSpeedKmh);
		R3D_AirResupplySystem.NotifyPlayer(player, "Left orbit engaged. Operators can move the centre.");
	}
}
