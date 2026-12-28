//! Switches the radar (R3D_RadarComponent) of the entity it is on, or of its parent. Not for the enemy's radar unless
//! m_bAnyone is set.
class R3D_RadarPowerAction : ScriptedUserAction
{
	[Attribute("0", UIWidgets.CheckBox, "Anyone may use it, the enemy too")]
	protected bool m_bAnyone;

	protected R3D_RadarComponent m_Radar;

	override void Init(IEntity pOwnerEntity, GenericComponent pManagerComponent)
	{
		m_Radar = R3D_RadarComponent.Cast(pOwnerEntity.FindComponent(R3D_RadarComponent));
		if (!m_Radar && pOwnerEntity.GetParent())
			m_Radar = R3D_RadarComponent.Cast(pOwnerEntity.GetParent().FindComponent(R3D_RadarComponent));
	}

	override void PerformAction(IEntity pOwnerEntity, IEntity pUserEntity)
	{
		if (m_Radar)
			m_Radar.SetOn(!m_Radar.IsOn());
	}

	//! The game asks this again on the server before it performs the action
	override bool CanBePerformedScript(IEntity user)
	{
		if (!m_Radar || m_Radar.IsDestroyed() || !R3D_CrewAccess.IsFit(user))
			return false;
		if (m_bAnyone)
			return true;
		Faction own = SCR_FactionManager.SGetFaction(m_Radar.GetOwner());
		Faction other = SCR_FactionManager.SGetFaction(user);
		return !own || !other || !own.IsFactionEnemy(other);
	}

	override bool CanBeShownScript(IEntity user)
	{
		return m_Radar && !m_Radar.IsDestroyed();
	}

	override bool GetActionNameScript(out string outName)
	{
		outName = "#R3D-UI_RadarOn";
		if (m_Radar && m_Radar.IsOn())
			outName = "#R3D-UI_RadarOff";
		return true;
	}
}
