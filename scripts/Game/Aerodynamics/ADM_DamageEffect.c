//! What damage to one hit zone does to the way the aircraft flies: drag at a point (torn skin, a bent panel) and lift lost
//! on one wing. Both grow with the health the zone has lost, from a fifth of it on. The machine simulating the aircraft
//! reads the zone's replicated health, so nothing extra goes over the network.
[BaseContainerProps(), BaseContainerCustomTitleField("m_sHitzone")]
class ADM_DamageEffect : Managed
{
	[Attribute("", UIWidgets.EditBox, "Hit zone (name in the damage manager)")]
	string m_sHitzone;

	[Attribute("0 0 0", UIWidgets.EditBox, "Where the drag acts, model space: off the centreline it also yaws the aircraft", params: "inf inf 0 purpose=coords space=entity")]
	vector m_vPosition;

	[Attribute("1", UIWidgets.EditBox, "Drag area x drag coefficient with the zone destroyed, m^2")]
	float m_fDragArea;

	[Attribute("-1", UIWidgets.EditBox, "Wing (index in Wings) that loses lift, -1: none")]
	int m_iWing;

	[Attribute("0", UIWidgets.Slider, "Share of that wing's lift lost with the zone destroyed", params: "0 0.9 0.05")]
	float m_fLiftLoss;

	protected HitZone m_HitZone;
	protected int m_iTries;

	//! 0 (undamaged, or under a fifth of the health lost) .. 1 (destroyed)
	float GetAmount(SCR_DamageManagerComponent manager)
	{
		if (!m_HitZone)
		{
			if (!manager || m_iTries > 100)
				return 0;
			m_iTries++;	// the zones are not there yet in the first steps
			m_HitZone = manager.GetHitZoneByName(m_sHitzone);
			if (!m_HitZone)
			{
				if (m_iTries > 100)
					Print("ADM_DamageEffect: no hit zone named " + m_sHitzone, LogLevel.WARNING);
				return 0;
			}
		}
		return Math.Clamp((1 - m_HitZone.GetHealthScaled() - 0.2) / 0.8, 0, 1);
	}
}
