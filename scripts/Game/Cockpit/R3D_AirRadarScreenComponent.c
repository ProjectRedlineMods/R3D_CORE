[ComponentEditorProps(category: "R3D/Radar", description: "Draws the aircraft's radar (R3D_AirRadarComponent) on pages of its cockpit screens: other aircraft, weather")]
class R3D_AirRadarScreenComponentClass : R3D_ScopeScreenComponentClass
{
}

//! The radar's pictures (R3D_ScopeScreenComponent). The fan is the search area with the nose up; the range is the one chosen
//! for the page (R3D_MFDPage, Ranges).
//! Other aircraft, on every page of the canvas except m_sWeatherPage: a square is a contact, a circle a friend, with a line
//! the way it flies. A diamond is the tracked one, filled when locked.
//! Weather: the rain in the search area by its strength, black, green, yellow, red, magenta. The game has the same weather
//! everywhere on the map, so the whole fan has one colour. Heavy rain hides what is behind it: blue.
//! Text fields: {RADARMODE} OFF, STBY, SEARCH, TRACK, LOCK; {RADARCOUNT}; {RADARRAIN} mm an hour; and for the tracked one
//! {RADARTGTBRG} degrees, {RADARTGTRNG} nautical miles, {RADARTGTALT} ft, {RADARTGTSPD} kt.
class R3D_AirRadarScreenComponent : R3D_ScopeScreenComponent
{
	[Attribute("WEATHER", UIWidgets.EditBox, "Name of the page that shows rain (R3D_MFDPage)")]
	protected string m_sWeatherPage;

	[Attribute("0.3 1 0.4 1", UIWidgets.ColorPicker, "Colour of contacts")]
	protected ref Color m_Color;

	protected static const float MOST_RAIN = 60;	// mm an hour at the game's full rain

	protected R3D_AirRadarComponent m_Radar;
	protected ref array<ref R3D_AirRadarBlip> m_aBlips = {};
	protected float m_fBlipsAt = -1;	// world time of m_aBlips, s

	//------------------------------------------------------------------------------------------------
	override protected void DrawPicture(IEntity owner, string slot, string page)
	{
		float side = Math.Min(m_Radar.GetSide(), 180);
		float range = m_MFD.GetRange(slot, m_MFD.GetShownPage(slot));
		if (range <= 0)
			range = 10 * R3D_MFDPage.NAUTICAL_MILE;
		bool weather = page == m_sWeatherPage;
		PlaceFan(side);
		if (weather && m_Radar.IsWorking())
			DrawRain(side, range);
		DrawFan(side, range);
		if (!m_Radar.IsWorking())
			return;
		if (side < 180)
			Ray(GetSweep(side), 0.05, 1, m_ScaleColor.PackToInt());
		if (!weather)
			DrawBlips(owner, range);
	}

	//------------------------------------------------------------------------------------------------
	//! mm an hour, the same everywhere on the map
	protected float GetRain()
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(GetOwner().GetWorld());
		if (!world || !world.GetTimeAndWeatherManager())
			return 0;
		float rain = Math.Clamp(world.GetTimeAndWeatherManager().GetRainIntensity(), 0, 1);
		return rain * rain * MOST_RAIN;
	}

	//! 0: none worth showing
	protected static int RainColor(float rain)
	{
		if (rain < 1)
			return 0;
		if (rain < 4)
			return 0xFF00B030;
		if (rain < 12)
			return 0xFFE0D000;
		if (rain < 50)
			return 0xFFE01010;
		return 0xFFE010D0;
	}

	protected void DrawRain(float side, float range)
	{
		float rain = GetRain();
		int color = RainColor(rain);
		if (color == 0)
			return;
		// what is left of the signal after so much rain: 20 nautical miles into heavy rain, 5 into the heaviest
		float seen = Math.Clamp(240 / rain * R3D_MFDPage.NAUTICAL_MILE / range, 0, 1);
		Sector(side, 0, seen, color);
		if (seen < 1)
			Sector(side, seen, 1, 0xFF1030C0);
	}

	//------------------------------------------------------------------------------------------------
	protected void DrawBlips(IEntity owner, float range)
	{
		ReadBlips();
		float now = owner.GetWorld().GetWorldTime() * 0.001;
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
			float y = m_fMidY - Math.Cos(a) * part * m_fReach;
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

	//------------------------------------------------------------------------------------------------
	override bool TextField(string f, out string text)
	{
		if (!m_Radar || !f.StartsWith("RADAR") || (f != "RADARMODE" && f != "RADARRAIN" && f != "RADARCOUNT" && !f.StartsWith("RADARTGT")))
			return false;
		text = "";
		if (f == "RADARRAIN")
		{
			if (m_Radar.IsWorking())
				text = Math.Round(GetRain()).ToString();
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
				return (to.Length() / R3D_MFDPage.NAUTICAL_MILE).ToString(-1, 1);
			case "RADARTGTALT":
				return (Math.Round(tracked.m_vPosition[1] * 3.28084 / 100) * 100).ToString();
			case "RADARTGTSPD":
				return Math.Round(tracked.m_vVelocity.Length() * 1.94384).ToString();
		}
		return "";
	}

	//------------------------------------------------------------------------------------------------
	override protected bool CanDraw(IEntity owner)
	{
		m_Radar = R3D_AirRadarComponent.Cast(owner.FindComponent(R3D_AirRadarComponent));
		return m_Radar != null;
	}
}
