//------------------------------------------------------------------------------------------------
//! Aiming mark of the aircraft's laser designator (R3D_LaserDesignatorComponent). Laser off: a small open diamond where
//! the designator's boresight line meets the world, the point a laser-homing missile fired now would be sent to
//! (drawn with its corners only while nothing is in range). Laser on: the diamond with a dot rides the held spot,
//! with the range to it and m_sLabel beneath; it flashes when the spot nears the gimbal limits.
[BaseContainerProps(), BaseContainerCustomStringTitleField("Laser designator mark")]
class R3D_HUDLaserMark : R3D_HUDSymbol
{
	[Attribute("0.35", UIWidgets.EditBox, "Half size of the diamond, degrees")]
	float m_fSize;

	[Attribute("0.5", UIWidgets.EditBox, "Text size, degrees")]
	float m_fTextSize;

	[Attribute("ЛД", UIWidgets.EditBox, "Label shown while the laser is on")]
	string m_sLabel;

	protected R3D_LaserDesignatorComponent m_Laser;
	protected IEntity m_LaserOwner;

	override void Draw(R3D_HUDDraw d)
	{
		if (m_LaserOwner != d.m_Owner)
		{
			m_LaserOwner = d.m_Owner;
			m_Laser = R3D_LaserDesignatorComponent.Cast(d.m_Owner.FindComponent(R3D_LaserDesignatorComponent));
		}
		if (!m_Laser)
			return;

		vector point, vel;
		bool lasing = m_Laser.GetGuidancePoint(point, vel);
		bool inRange = lasing;
		if (!lasing)
			inRange = m_Laser.GetAimPoint(point);
		vector c;
		if (!d.Proj((point - d.m_vCamPos).Normalized(), c))
			return;
		float s = m_fSize;
		vector top = d.Off(c, 0, s);
		vector right = d.Off(c, s, 0);
		vector bottom = d.Off(c, 0, -s);
		vector left = d.Off(c, -s, 0);
		if (!inRange)
		{
			// nothing in range: the corners only
			float k = s * 0.45;
			d.Seg(d.Off(c, -k, s - k), top);
			d.Seg(top, d.Off(c, k, s - k));
			d.Seg(d.Off(c, -k, k - s), bottom);
			d.Seg(bottom, d.Off(c, k, k - s));
			return;
		}
		if (lasing && m_Laser.NearLimit(point) && Math.Mod(d.m_Owner.GetWorld().GetWorldTime(), 400) < 200)
			return;
		array<vector> pts = {top, right, bottom, left};
		d.Line(pts, true);
		if (!lasing)
			return;
		d.Circle(c, s * 0.15, 6);
		float range = vector.Distance(m_Laser.GetOriginWorld(), point);
		d.Text(m_sLabel + " " + (range / 1000).ToString(-1, 1), d.Off(c, 0, -s - m_fTextSize * 1.2), m_fTextSize, 1);
	}
}
