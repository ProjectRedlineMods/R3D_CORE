[ComponentEditorProps(category: "R3D/Radar", description: "Draws the aircraft's radar (R3D_AirRadarComponent) on a page of its cockpit screens")]
class R3D_AirRadarScreenComponentClass : R3D_MFDTextComponentClass
{
}

//! Radar picture on R3D_MFDComponent screens: the aircraft at the bottom in the middle, its nose up, the search area as a
//! fan with a ring at half and full range. A square is a contact, a circle a friend, with a line the way it flies. A
//! diamond is the tracked one, filled when locked.
//! In the screen's layout: a CanvasWidget (m_sCanvas) as wide as high, shown only by the radar's page (R3D_MFDPage.m_sShow).
//! Text fields for that page: {RADARMODE} OFF, STBY, SEARCH, TRACK, LOCK; {RADARRANGE} km; {RADARCOUNT}; and for the
//! tracked one {RADARTGTBRG} degrees, {RADARTGTRNG} km, {RADARTGTALT} ft, {RADARTGTSPD} kt.
//! Visual only and local. Costs nothing while no such page is in view.
class R3D_AirRadarScreenComponent : R3D_MFDTextComponent
{
	[Attribute("", UIWidgets.EditBox, "Slots of the R3D_MFDComponent screens with a radar page, space separated")]
	protected string m_sScreens;

	[Attribute("RadarScope", UIWidgets.EditBox, "Name of the CanvasWidget to draw on")]
	protected string m_sCanvas;

	[Attribute("512", UIWidgets.EditBox, "Width and height of it in the layout", params: "1 4096")]
	protected float m_fCanvasSize;

	[Attribute("0.3 1 0.4 1", UIWidgets.ColorPicker, "Colour of contacts")]
	protected ref Color m_Color;

	[Attribute("0.2 0.5 0.3 1", UIWidgets.ColorPicker, "Colour of the rings and lines")]
	protected ref Color m_ScaleColor;

	protected static const float STEP = 0.1;	// seconds between pictures

	protected R3D_AirRadarComponent m_Radar;
	protected R3D_MFDComponent m_MFD;
	protected ref array<string> m_aScreens = {};
	protected ref array<CanvasWidget> m_aCanvases = {};
	protected ref array<ref CanvasWidgetCommand> m_aCommands = {};
	protected ref array<ref R3D_AirRadarBlip> m_aBlips = {};
	protected float m_fBlipsAt = -1;	// world time of m_aBlips, s
	protected float m_fTime;
	protected float m_fNext;
	protected float m_fSize;		// of the canvas in pixels
	protected float m_fReach;		// pixels from the aircraft to full range
	protected float m_fMidX;
	protected float m_fBottom;

	//! Drawing commands of the last picture (for tests)
	int GetCommandCount()
	{
		return m_aCommands.Count();
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		m_fTime += timeSlice;
		if (m_fTime < m_fNext)
			return;
		m_fNext = m_fTime + STEP;
		if (!m_MFD.IsDrawing())
			return;
		if (m_aCanvases.IsEmpty() && !FindCanvases())
		{
			m_fNext = m_fTime + 1;	// the screens are not set up yet
			return;
		}
		bool drawn;
		foreach (CanvasWidget canvas : m_aCanvases)
		{
			if (!canvas || !canvas.IsVisibleInHierarchy())
				continue;
			if (!drawn)
				Draw(owner);
			drawn = true;
			canvas.SetDrawCommands(m_aCommands);
		}
	}

	protected bool FindCanvases()
	{
		foreach (string slot : m_aScreens)
		{
			CanvasWidget canvas = CanvasWidget.Cast(m_MFD.GetScreenWidget(slot, m_sCanvas));
			if (!canvas)
			{
				m_aCanvases.Clear();
				return false;
			}
			m_aCanvases.Insert(canvas);
		}
		return !m_aCanvases.IsEmpty();
	}

	//------------------------------------------------------------------------------------------------
	protected void Draw(IEntity owner)
	{
		m_aCommands.Clear();
		m_fSize = GetGame().GetWorkspace().DPIScale(m_fCanvasSize);
		m_fMidX = m_fSize * 0.5;
		float side = Math.Min(m_Radar.GetSide(), 180);
		// an all round radar has the aircraft in the middle
		m_fBottom = m_fSize * 0.95;
		m_fReach = m_fSize * 0.9;
		if (side > 90)
		{
			m_fBottom = m_fSize * 0.5;
			m_fReach = m_fSize * 0.47;
		}
		else if (side > 30)
		{
			m_fReach = Math.Min(m_fReach, m_fSize * 0.48 / Math.Sin(side * Math.DEG2RAD));
		}
		int scale = m_ScaleColor.PackToInt();
		Arc(m_fReach, side, scale);
		Arc(m_fReach * 0.5, side, scale);
		if (side < 180)
		{
			Ray(-side, 0, 1, scale);
			Ray(side, 0, 1, scale);
		}
		Ray(0, 0.96, 1.03, scale);
		if (!m_Radar.IsWorking())
			return;
		if (side < 180)
			Ray(GetSweep(side), 0, 1, scale);

		ReadBlips();
		float now = owner.GetWorld().GetWorldTime() * 0.001;
		float range = m_Radar.GetScale();
		vector nose = owner.VectorToParent(vector.Forward);
		float heading = Math.Atan2(nose[0], nose[2]);
		int color = m_Color.PackToInt();
		foreach (R3D_AirRadarBlip blip : m_aBlips)
		{
			vector to = blip.GetExpectedPosition(now) - owner.GetOrigin();
			to[1] = 0;
			float part = to.Length() / range;
			if (part > 1)
				continue;
			float a = Math.Atan2(to[0], to[2]) - heading;
			float x = m_fMidX + Math.Sin(a) * part * m_fReach;
			float y = m_fBottom - Math.Cos(a) * part * m_fReach;
			if (IsOnCanvas(x, y))	// one still remembered can lie beside or behind
				DrawBlip(blip, x, y, heading, color);
		}
	}

	//! One reading serves the picture and every text field
	protected void ReadBlips()
	{
		float now = GetOwner().GetWorld().GetWorldTime() * 0.001;
		if (Math.AbsFloat(now - m_fBlipsAt) < STEP * 0.5)
			return;
		m_fBlipsAt = now;
		m_Radar.GetBlips(m_aBlips);
	}

	//! The antenna goes to one side and back, once across for each scan
	protected float GetSweep(float side)
	{
		float across = Math.Repeat(m_fTime / Math.Max(m_Radar.GetScanTime(), 0.5), 2);
		if (across > 1)
			across = 2 - across;
		return Math.Lerp(-side, side, across);
	}

	protected bool IsOnCanvas(float x, float y)
	{
		return x >= 0 && y >= 0 && x <= m_fSize && y <= m_fSize;
	}

	protected void DrawBlip(R3D_AirRadarBlip blip, float x, float y, float heading, int color)
	{
		float s = m_fSize * 0.016;
		vector v = blip.m_vVelocity;
		if (v.LengthSq() > 100)
		{
			float course = Math.Atan2(v[0], v[2]) - heading;
			array<float> way = {x + Math.Sin(course) * s, y - Math.Cos(course) * s, x + Math.Sin(course) * s * 3, y - Math.Cos(course) * s * 3};
			if (IsOnCanvas(way[2], way[3]))
				Line(way, 3, color, false);
		}
		if (blip.m_bLocked)
			Fill(Corners(x, y, s * 1.7, 4, 0), color);
		else if (blip.m_bTracked)
			Line(Corners(x, y, s * 1.7, 4, 0), 3, color, true);
		else if (blip.m_bFriend)
			Line(Corners(x, y, s, 12, 0), 3, color, true);
		else
			Fill(Corners(x, y, s, 4, 45), color);
	}

	protected array<float> Corners(float x, float y, float r, int count, float first)
	{
		array<float> v = {};
		for (int i = 0; i < count; i++)
		{
			float a = (first + 360.0 * i / count) * Math.DEG2RAD;
			v.Insert(x + Math.Sin(a) * r);
			v.Insert(y - Math.Cos(a) * r);
		}
		return v;
	}

	//! Part of a circle around the aircraft, to each side of the nose
	protected void Arc(float r, float side, int color)
	{
		array<float> v = {};
		float steps = Math.Max(Math.Ceil(side / 5), 1) * 2;
		for (int i = 0; i <= steps; i++)
		{
			float a = Math.Lerp(-side, side, i / steps) * Math.DEG2RAD;
			v.Insert(m_fMidX + Math.Sin(a) * r);
			v.Insert(m_fBottom - Math.Cos(a) * r);
		}
		Line(v, 2, color, false);
	}

	//! A line away from the aircraft, from and to: parts of full range
	protected void Ray(float angle, float from, float to, int color)
	{
		float x = Math.Sin(angle * Math.DEG2RAD) * m_fReach;
		float y = Math.Cos(angle * Math.DEG2RAD) * m_fReach;
		array<float> v = {m_fMidX + x * from, m_fBottom - y * from, m_fMidX + x * to, m_fBottom - y * to};
		Line(v, 2, color, false);
	}

	protected void Line(array<float> vertices, float width, int color, bool closed)
	{
		LineDrawCommand line = new LineDrawCommand();
		line.m_iColor = color;
		line.m_fWidth = width;
		line.m_Vertices = vertices;
		line.m_bShouldEnclose = closed;
		m_aCommands.Insert(line);
	}

	protected void Fill(array<float> vertices, int color)
	{
		PolygonDrawCommand fill = new PolygonDrawCommand();
		fill.m_iColor = color;
		fill.m_Vertices = vertices;
		m_aCommands.Insert(fill);
	}

	//------------------------------------------------------------------------------------------------
	override bool TextField(string f, out string text)
	{
		if (!m_Radar || !f.StartsWith("RADAR") || (f != "RADARMODE" && f != "RADARRANGE" && f != "RADARCOUNT" && !f.StartsWith("RADARTGT")))
			return false;
		text = "";
		if (f == "RADARRANGE")
		{
			text = Math.Round(m_Radar.GetScale() / 1000).ToString();
			return true;
		}
		ReadBlips();
		R3D_AirRadarBlip tracked;
		foreach (R3D_AirRadarBlip blip : m_aBlips)
		{
			if (blip.m_bTracked)
				tracked = blip;
		}
		if (f == "RADARCOUNT")
			text = m_aBlips.Count().ToString();
		else if (f == "RADARMODE")
			text = GetMode(tracked);
		else if (tracked)
			text = GetTargetText(f, tracked);
		return true;
	}

	protected string GetMode(R3D_AirRadarBlip tracked)
	{
		if (!m_Radar.IsOn())
			return "OFF";
		if (!m_Radar.HasPower())
			return "STBY";
		if (!tracked)
			return "SEARCH";
		if (tracked.m_bLocked)
			return "LOCK";
		return "TRACK";
	}

	protected string GetTargetText(string f, R3D_AirRadarBlip tracked)
	{
		vector to = tracked.GetExpectedPosition(GetOwner().GetWorld().GetWorldTime() * 0.001) - GetOwner().GetOrigin();
		switch (f)
		{
			case "RADARTGTBRG":
				int bearing = Math.Round(Math.Repeat(Math.Atan2(to[0], to[2]) * Math.RAD2DEG, 360));
				return R3D_AircraftFlightData.Pad(bearing % 360, 3);
			case "RADARTGTRNG":
				return (Math.Round(to.Length() / 100) / 10).ToString(-1, 1);
			case "RADARTGTALT":
				return (Math.Round(tracked.m_vPosition[1] * 3.28084 / 100) * 100).ToString();
			case "RADARTGTSPD":
				return Math.Round(tracked.m_vVelocity.Length() * 1.94384).ToString();
		}
		return "";
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Radar = R3D_AirRadarComponent.Cast(owner.FindComponent(R3D_AirRadarComponent));
		m_MFD = R3D_MFDComponent.Cast(owner.FindComponent(R3D_MFDComponent));
		m_sScreens.Split(" ", m_aScreens, true);
		if (System.IsConsoleApp() || !GetGame().InPlayMode() || !m_Radar || !m_MFD || m_aScreens.IsEmpty())
			return;
		SetEventMask(owner, EntityEvent.FRAME);
	}
}
