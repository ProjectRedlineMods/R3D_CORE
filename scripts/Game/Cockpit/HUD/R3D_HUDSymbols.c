//------------------------------------------------------------------------------------------------
//! One HUD symbol. Subclasses draw themselves with the R3D_HUDDraw context; sizes and positions are in degrees
//! (see R3D_HUDDraw), so a symbol keeps its angular size wherever the head is.
[BaseContainerProps(), BaseContainerCustomStringTitleField("Symbol")]
class R3D_HUDSymbol
{
	[Attribute("1", UIWidgets.CheckBox, "Drawn")]
	bool m_bEnabled;

	void Draw(R3D_HUDDraw d);
}

//------------------------------------------------------------------------------------------------
//! Boresight (waterline): where the aircraft's nose points, fixed to the glass
[BaseContainerProps(), BaseContainerCustomStringTitleField("Boresight")]
class R3D_HUDBoresight : R3D_HUDSymbol
{
	[Attribute("1.4", UIWidgets.EditBox, "Half width, degrees")]
	float m_fHalfWidth;

	[Attribute("0.5", UIWidgets.EditBox, "Depth of the W, degrees")]
	float m_fDepth;

	override void Draw(R3D_HUDDraw d)
	{
		vector c = d.m_vBore;
		float w = m_fHalfWidth;
		float h = m_fDepth;
		array<vector> pts = {d.Off(c, -w, 0), d.Off(c, -w * 0.5, 0), d.Off(c, -w * 0.25, -h), d.Off(c, 0, 0), d.Off(c, w * 0.25, -h), d.Off(c, w * 0.5, 0), d.Off(c, w, 0)};
		d.Line(pts);
	}
}

//------------------------------------------------------------------------------------------------
//! Horizon line, conformal: lies on the true horizon, with a gap in the middle
[BaseContainerProps(), BaseContainerCustomStringTitleField("Horizon")]
class R3D_HUDHorizon : R3D_HUDSymbol
{
	[Attribute("13", UIWidgets.EditBox, "Half length, degrees of heading either side (by default to just past the speed and altitude dials)")]
	float m_fHalfLength;

	[Attribute("2.5", UIWidgets.EditBox, "Half gap in the middle, degrees")]
	float m_fGap;

	override void Draw(R3D_HUDDraw d)
	{
		float span = m_fHalfLength - m_fGap;
		if (span <= 0)
			return;
		// in steps of at most 5 degrees, so a long line follows the horizon's curve at the edges of a wide field
		int n = Math.Ceil(span / 5);
		for (int side = -1; side <= 1; side += 2)
		{
			array<vector> pts = {};
			for (int i = 0; i <= n; i++)
			{
				vector p;
				if (d.Proj(d.WorldDir(side * (m_fGap + span * i / n), 0), p))
					pts.Insert(p);
			}
			d.Line(pts);
		}
	}
}

//------------------------------------------------------------------------------------------------
//! Pitch ladder, conformal: a bar every step degrees above (solid) and below (dashed) the horizon, end ticks pointing
//! to the horizon and the angle at each end
[BaseContainerProps(), BaseContainerCustomStringTitleField("Pitch ladder")]
class R3D_HUDPitchLadder : R3D_HUDSymbol
{
	[Attribute("5", UIWidgets.EditBox, "Degrees between bars")]
	float m_fStep;

	[Attribute("25", UIWidgets.EditBox, "Bars drawn this many degrees either side of the current pitch")]
	float m_fRange;

	[Attribute("2.5", UIWidgets.EditBox, "Half gap in the middle of a bar, degrees")]
	float m_fGap;

	[Attribute("6", UIWidgets.EditBox, "Half length of a bar, degrees")]
	float m_fHalfLength;

	[Attribute("0.8", UIWidgets.EditBox, "End tick, degrees")]
	float m_fTick;

	[Attribute("1", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	override void Draw(R3D_HUDDraw d)
	{
		// a zero step divides by zero and a negative one never reaches the loop's end (the client would hang); a tiny
		// one would draw thousands of bars
		if (m_fStep < 0.1)
			return;
		bool ok;
		float pitch = d.m_Data.FieldValue("PITCH", ok);
		float first = Math.Ceil((pitch - m_fRange) / m_fStep) * m_fStep;
		for (float p = first; p <= pitch + m_fRange; p += m_fStep)
		{
			if (Math.AbsFloat(p) < 0.01 || Math.AbsFloat(p) > 90)
				continue;
			float toHorizon = -m_fTick;
			if (p < 0)
				toHorizon = m_fTick;
			for (int side = -1; side <= 1; side += 2)
			{
				vector inner, outer, tick;
				if (!d.Proj(d.WorldDir(side * m_fGap, p), inner) || !d.Proj(d.WorldDir(side * m_fHalfLength, p), outer))
					continue;
				if (!d.Proj(d.WorldDir(side * m_fHalfLength, p + toHorizon), tick))
					continue;
				if (p > 0)
				{
					array<vector> bar = {inner, outer, tick};
					d.Line(bar);
				}
				else
				{
					// dashed below the horizon: three dashes
					for (int k = 0; k < 3; k++)
						d.Seg(inner + (outer - inner) * (k / 3.0), inner + (outer - inner) * ((k + 0.6) / 3.0));
					d.Seg(outer, tick);
				}
				vector label;
				if (d.Proj(d.WorldDir(side * (m_fHalfLength + 1.2), p), label))
				{
					int align = 0;
					if (side < 0)
						align = 2;
					int deg = Math.Round(Math.AbsFloat(p));
					d.Text(deg.ToString(), label, m_fTextSize, align);
				}
			}
		}
	}
}

//------------------------------------------------------------------------------------------------
//! Flight path vector: where the aircraft is going (its velocity), conformal; at the boresight when slow
[BaseContainerProps(), BaseContainerCustomStringTitleField("Flight path vector")]
class R3D_HUDFlightPath : R3D_HUDSymbol
{
	[Attribute("0.6", UIWidgets.EditBox, "Circle radius, degrees")]
	float m_fRadius;

	[Attribute("1.2", UIWidgets.EditBox, "Wing length, degrees")]
	float m_fWing;

	[Attribute("0.7", UIWidgets.EditBox, "Tail length, degrees")]
	float m_fTail;

	[Attribute("5", UIWidgets.EditBox, "Below this speed (m/s) the symbol sits on the boresight")]
	float m_fMinSpeed;

	override void Draw(R3D_HUDDraw d)
	{
		vector vel = d.m_Data.GetVelocity();
		vector c = d.m_vBore;
		if (vel.Length() >= m_fMinSpeed && !d.Proj(vel.Normalized(), c))
			return;
		d.Circle(c, m_fRadius, 16);
		d.Seg(d.Off(c, -m_fRadius, 0), d.Off(c, -m_fRadius - m_fWing, 0));
		d.Seg(d.Off(c, m_fRadius, 0), d.Off(c, m_fRadius + m_fWing, 0));
		d.Seg(d.Off(c, 0, m_fRadius), d.Off(c, 0, m_fRadius + m_fTail));
	}
}

//------------------------------------------------------------------------------------------------
//! Heading tape fixed to the glass above the boresight: ticks every 5 degrees of heading, two digit labels every 10
//! (30 = 300), and the current heading boxed above the middle with a pointer
[BaseContainerProps(), BaseContainerCustomStringTitleField("Heading tape")]
class R3D_HUDHeadingTape : R3D_HUDSymbol
{
	[Attribute("9", UIWidgets.EditBox, "Height of the tape above the boresight, degrees")]
	float m_fElevation;

	[Attribute("7", UIWidgets.EditBox, "Half width of the tape, degrees")]
	float m_fHalfWidth;

	[Attribute("0.25", UIWidgets.EditBox, "Degrees of glass per degree of heading")]
	float m_fScale;

	[Attribute("0.5", UIWidgets.EditBox, "Major tick (every 10 degrees), degrees")]
	float m_fMajorTick;

	[Attribute("0.25", UIWidgets.EditBox, "Minor tick (every 5 degrees), degrees")]
	float m_fMinorTick;

	[Attribute("0.9", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	[Attribute("1", UIWidgets.CheckBox, "The current heading boxed above the tape; off: only the pointer under it")]
	bool m_bBox;

	override void Draw(R3D_HUDDraw d)
	{
		bool ok;
		float hdg = d.m_Data.FieldValue("HDG", ok);
		vector mid = d.Off(d.m_vBore, 0, m_fElevation);
		float span = m_fHalfWidth / m_fScale;
		float first = Math.Ceil((hdg - span) / 5) * 5;
		for (float h = first; h <= hdg + span; h += 5)
		{
			vector base = d.Off(mid, (h - hdg) * m_fScale, 0);
			int hi = Math.Round(Math.Mod(Math.Mod(h, 360) + 360, 360));
			bool major = hi % 10 == 0;
			float len = m_fMinorTick;
			if (major)
				len = m_fMajorTick;
			d.Seg(base, d.Off(base, 0, len));
			if (major)
			{
				int label = hi / 10;
				string s = label.ToString();
				if (label < 10)
					s = "0" + s;
				d.Text(s, d.Off(base, 0, len + m_fTextSize * 0.7), m_fTextSize);
			}
		}

		// current heading: pointer under the tape and the value boxed above it
		d.Seg(mid, d.Off(mid, -0.3, -0.45));
		d.Seg(mid, d.Off(mid, 0.3, -0.45));
		if (!m_bBox)
			return;
		vector box = d.Off(mid, 0, m_fMajorTick + m_fTextSize * 2.2);
		float bw = m_fTextSize * 1.25;
		float bh = m_fTextSize * 0.75;
		array<vector> frame = {d.Off(box, -bw, -bh), d.Off(box, bw, -bh), d.Off(box, bw, bh), d.Off(box, -bw, bh)};
		d.Line(frame, true);
		int shown = Math.Round(hdg);
		d.Text(R3D_AircraftFlightData.Pad(shown % 360, 3), box, m_fTextSize);
	}
}

//------------------------------------------------------------------------------------------------
//! Round dial fixed to the glass (airspeed, altitude): a ring of ten dots, a needle that goes once
//! round per m_fPerRev of the value (from the top, clockwise), the value in the middle
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sField")]
class R3D_HUDDial : R3D_HUDSymbol
{
	[Attribute("ALT", UIWidgets.EditBox, "Flight data field (see R3D_AircraftFlightData.FieldValue): ALT feet, IAS knots, ...")]
	string m_sField;

	[Attribute("1000", UIWidgets.EditBox, "Value for one turn of the needle")]
	float m_fPerRev;

	[Attribute("10", UIWidgets.EditBox, "The middle readout is rounded to this step (altitude 10 ft); 1 for whole numbers")]
	float m_fRound;

	[Attribute("12 3.2 0", UIWidgets.Coords, "Centre on the glass: degrees right of and above the boresight")]
	vector m_vCentre;

	[Attribute("1.9", UIWidgets.EditBox, "Radius of the ring of dots, degrees")]
	float m_fRadius;

	[Attribute("1", UIWidgets.EditBox, "Text height of the readout, degrees")]
	float m_fTextSize;

	override void Draw(R3D_HUDDraw d)
	{
		bool ok;
		float v = d.m_Data.FieldValue(m_sField, ok);
		if (!ok)
			return;
		vector c = d.Off(d.m_vBore, m_vCentre[0], m_vCentre[1]);
		for (int i = 0; i < 10; i++)
		{
			float a = Math.PI2 * i / 10;
			d.Circle(d.Off(c, Math.Sin(a) * m_fRadius, Math.Cos(a) * m_fRadius), 0.07, 6);
		}
		// needle: a short bar inside the ring, from the top clockwise
		float turn = Math.Mod(Math.Mod(v, m_fPerRev) + m_fPerRev, m_fPerRev) / m_fPerRev * Math.PI2;
		float s = Math.Sin(turn);
		float k = Math.Cos(turn);
		d.Seg(d.Off(c, s * m_fRadius * 0.55, k * m_fRadius * 0.55), d.Off(c, s * m_fRadius * 0.9, k * m_fRadius * 0.9));
		float step = Math.Max(m_fRound, 1);
		int shown = Math.Round(v / step) * step;
		d.Text(shown.ToString(), c, m_fTextSize);
	}
}

//------------------------------------------------------------------------------------------------
//! Vertical speed arc beside a dial (such as left of the altimeter): marks for 0 and 1, 2, 3 thousand feet a minute
//! up and down, and a caret at the present vertical speed
[BaseContainerProps(), BaseContainerCustomStringTitleField("Vertical speed")]
class R3D_HUDVerticalSpeedArc : R3D_HUDSymbol
{
	[Attribute("12 3.2 0", UIWidgets.Coords, "Centre of the arc (the dial's centre): degrees right of and above the boresight")]
	vector m_vCentre;

	[Attribute("2.9", UIWidgets.EditBox, "Arc radius, degrees")]
	float m_fRadius;

	[Attribute("3000", UIWidgets.EditBox, "Feet a minute at either end of the arc")]
	float m_fRange;

	[Attribute("70", UIWidgets.EditBox, "Arc half sweep from level (left of the centre), degrees of angle")]
	float m_fSweep;

	[Attribute("0.7", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	//! Point on the arc for a vertical speed, at radius r: level to the left, climbs above
	protected vector At(R3D_HUDDraw d, vector c, float fpm, float r)
	{
		float a = Math.Clamp(fpm / m_fRange, -1, 1) * m_fSweep * Math.DEG2RAD;
		return d.Off(c, -Math.Cos(a) * r, Math.Sin(a) * r);
	}

	override void Draw(R3D_HUDDraw d)
	{
		vector c = d.Off(d.m_vBore, m_vCentre[0], m_vCentre[1]);
		float thousand = 1000;
		int marks = Math.Floor(m_fRange / thousand);
		for (int i = -marks; i <= marks; i++)
		{
			float fpm = i * thousand;
			float len = 0.25;
			if (i == 0)
				len = 0.45;
			d.Seg(At(d, c, fpm, m_fRadius), At(d, c, fpm, m_fRadius + len));
			if (i != 0)
				d.Text(Math.AbsInt(i).ToString(), At(d, c, fpm, m_fRadius + 0.8), m_fTextSize);
			// half marks
			if (i < marks)
				d.Seg(At(d, c, fpm + thousand * 0.5, m_fRadius), At(d, c, fpm + thousand * 0.5, m_fRadius + 0.15));
		}
		bool ok;
		float vs = d.m_Data.FieldValue("VS", ok);
		// caret just inside the arc, pointing out at the scale
		vector tip = At(d, c, vs, m_fRadius - 0.1);
		float a = Math.Clamp(vs / m_fRange, -1, 1) * m_fSweep * Math.DEG2RAD;
		vector inward = d.Off(vector.Zero, Math.Cos(a) * 0.5, -Math.Sin(a) * 0.5);
		vector side = d.Off(vector.Zero, Math.Sin(a) * 0.25, Math.Cos(a) * 0.25);
		array<vector> caret = {tip + inward + side, tip, tip + inward - side};
		d.Line(caret);
	}
}

//------------------------------------------------------------------------------------------------
//! One line of text fixed to the glass: a prefix, a flight data field and a suffix ("G 279", "1.0g")
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sField")]
class R3D_HUDReadout : R3D_HUDSymbol
{
	[Attribute("GS", UIWidgets.EditBox, "Flight data field (see R3D_AircraftFlightData.FieldValue); empty: the prefix and suffix only (a fixed label)")]
	string m_sField;

	[Attribute("0", UIWidgets.EditBox, "Decimals")]
	int m_iDecimals;

	[Attribute("", UIWidgets.EditBox, "Text before the value")]
	string m_sPrefix;

	[Attribute("", UIWidgets.EditBox, "Text after the value")]
	string m_sSuffix;

	[Attribute("-12 -5 0", UIWidgets.Coords, "Position on the glass: degrees right of and above the boresight")]
	vector m_vPos;

	[Attribute("0", UIWidgets.ComboBox, "Alignment on the position", "", ParamEnumArray.FromEnum(R3D_EHUDAlign))]
	int m_iAlign;

	[Attribute("1", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	override void Draw(R3D_HUDDraw d)
	{
		string s = m_sPrefix + m_sSuffix;
		if (!m_sField.IsEmpty())
			s = m_sPrefix + d.m_Data.Field(m_sField, m_iDecimals) + m_sSuffix;
		d.Text(s, d.Off(d.m_vBore, m_vPos[0], m_vPos[1]), m_fTextSize, m_iAlign);
	}
}

//------------------------------------------------------------------------------------------------
//! Terrain warning from R3D_TerrainAwarenessComponent (vehicle signal TAWSState): PULL UP blinking under a large X
//! across the boresight (the break-away cue), FLY UP the same while the automatic fly-up flies, TERRAIN or SINK RATE as
//! a steady caution. Nothing when the aircraft has no terrain awareness system.
[BaseContainerProps(), BaseContainerCustomStringTitleField("Terrain warning")]
class R3D_HUDTerrainWarning : R3D_HUDSymbol
{
	[Attribute("0 -3.5 0", UIWidgets.Coords, "Position of the text on the glass: degrees right of and above the boresight")]
	vector m_vPos;

	[Attribute("1.6", UIWidgets.EditBox, "Warning text height, degrees")]
	float m_fTextSize;

	[Attribute("1.1", UIWidgets.EditBox, "Caution text height, degrees")]
	float m_fCautionSize;

	[Attribute("5", UIWidgets.EditBox, "Half size of the break-away X, degrees (0: none)")]
	float m_fCross;

	[Attribute("2", UIWidgets.EditBox, "Blinks a second")]
	float m_fBlinkRate;

	override void Draw(R3D_HUDDraw d)
	{
		if (!d.m_Data.HasSignal("TAWSState"))
			return;
		R3D_ETAWSState state = Math.Round(d.m_Data.SignalValue("TAWSState"));
		string text = R3D_TerrainAwarenessComponent.StateText(state);
		if (text.IsEmpty())
			return;
		vector at = d.Off(d.m_vBore, m_vPos[0], m_vPos[1]);
		if (state == R3D_ETAWSState.TERRAIN || state == R3D_ETAWSState.SINK_RATE)
		{
			d.Text(text, at, m_fCautionSize);
			return;
		}
		if (m_fCross > 0)
		{
			vector c = d.m_vBore;
			d.Seg(d.Off(c, -m_fCross, -m_fCross), d.Off(c, m_fCross, m_fCross));
			d.Seg(d.Off(c, -m_fCross, m_fCross), d.Off(c, m_fCross, -m_fCross));
		}
		float t = d.m_World.GetWorldTime() / 1000.0;
		if (state == R3D_ETAWSState.PULL_UP && Math.Mod(t * m_fBlinkRate, 1) > 0.6)
			return;
		d.Text(text, at, m_fTextSize);
	}
}

enum R3D_EHUDAlign
{
	LEFT,
	CENTRE,
	RIGHT
}

//------------------------------------------------------------------------------------------------
//! Wind: an arrow showing which way the wind blows relative to the nose (up: tailwind, right: from the left) and its
//! speed in knots under it
[BaseContainerProps(), BaseContainerCustomStringTitleField("Wind")]
class R3D_HUDWind : R3D_HUDSymbol
{
	[Attribute("-12 -2.6 0", UIWidgets.Coords, "Centre of the arrow on the glass: degrees right of and above the boresight")]
	vector m_vPos;

	[Attribute("0.8", UIWidgets.EditBox, "Arrow half length, degrees")]
	float m_fHalfLength;

	[Attribute("0.9", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	override void Draw(R3D_HUDDraw d)
	{
		ChimeraWorld world = ChimeraWorld.CastFrom(d.m_World);
		if (!world)
			return;
		TimeAndWeatherManagerEntity weather = world.GetTimeAndWeatherManager();
		if (!weather)
			return;
		float kt = weather.GetWindSpeed() * R3D_FlightModel.GetFaded(R3D_EFlightOption.WIND) * 1.943844;	// the wind the aircraft flies in
		bool ok;
		// the weather gives the direction the wind comes from (the flight model takes it so too): the arrow points away from it
		float rel = (weather.GetWindDirection() + 180 - d.m_Data.FieldValue("HDG", ok)) * Math.DEG2RAD;
		vector c = d.Off(d.m_vBore, m_vPos[0], m_vPos[1]);
		float sx = Math.Sin(rel);
		float sy = Math.Cos(rel);
		vector head = d.Off(c, sx * m_fHalfLength, sy * m_fHalfLength);
		d.Seg(d.Off(c, -sx * m_fHalfLength, -sy * m_fHalfLength), head);
		// arrowhead: two short strokes back from the head
		float h = 0.35;
		d.Seg(head, d.Off(head, (-sx + sy * 0.6) * h, (-sy - sx * 0.6) * h));
		d.Seg(head, d.Off(head, (-sx - sy * 0.6) * h, (-sy + sx * 0.6) * h));
		int shown = Math.Round(kt);
		d.Text(shown.ToString(), d.Off(c, 0, -m_fHalfLength - m_fTextSize * 0.9), m_fTextSize);
	}
}
