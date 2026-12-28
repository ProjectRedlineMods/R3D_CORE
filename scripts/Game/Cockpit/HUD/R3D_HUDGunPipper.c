//------------------------------------------------------------------------------------------------
//! Gun pipper: where the rounds fired now will hit. Each frame a round is flown from the muzzle (the aircraft's
//! velocity plus the muzzle speed along the gun line, gravity, air drag) until it meets the ground or an object; the
//! pipper sits on that point as seen from the eye, so it shows the impact itself, parallax and drop included. The range
//! to it goes to the flight data (AIMRNG fields) for range scales and dials, and an arc round the pipper shows it
//! (full sweep at m_fArcRange, unwinding anticlockwise as the range closes). With no impact within m_fMaxTime the pipper
//! sits on the round's path at m_fFreeRange, without the arc.
//! Calibrate m_fDrag and m_fInherit against the game's own rounds (fire a test burst and compare).
[BaseContainerProps(), BaseContainerCustomStringTitleField("Gun pipper")]
class R3D_HUDGunPipper : R3D_HUDSymbol
{
	[Attribute("0 0 5", UIWidgets.Coords, "Muzzle, model space (where the rounds appear)")]
	vector m_vMuzzle;

	[Attribute("0 0 0", UIWidgets.Coords, "Gun line from the nose, degrees: right, up (third value unused)")]
	vector m_vGunLine;

	[Attribute("870", UIWidgets.EditBox, "Muzzle speed, m/s")]
	float m_fMuzzleSpeed;

	[Attribute("1", UIWidgets.EditBox, "Share of the aircraft's velocity the round starts with")]
	float m_fInherit;

	[Attribute("0", UIWidgets.EditBox, "Air drag: deceleration = drag x speed squared, per metre")]
	float m_fDrag;

	[Attribute("9.81", UIWidgets.EditBox, "Gravity, m/s2")]
	float m_fGravity;

	[Attribute("4", UIWidgets.EditBox, "Longest flight looked at, seconds")]
	float m_fMaxTime;

	[Attribute("0.04", UIWidgets.EditBox, "Integration step, seconds")]
	float m_fStep;

	[Attribute("4000", UIWidgets.EditBox, "The round is not followed past this range, metres")]
	float m_fMaxRange;

	[Attribute("1000", UIWidgets.EditBox, "With no impact: the pipper sits on the round's path at this range, metres")]
	float m_fFreeRange;

	[Attribute("4000", UIWidgets.EditBox, "Range of the arc's full sweep, metres")]
	float m_fArcRange;

	[Attribute("270", UIWidgets.EditBox, "Full sweep of the range arc, degrees")]
	float m_fArcSweep;

	[Attribute("1.1", UIWidgets.EditBox, "Range arc radius, degrees")]
	float m_fRadius;

	[Attribute("0.25", UIWidgets.EditBox, "Gap round the centre dot, degrees")]
	float m_fGap;

	[Attribute("0.3", UIWidgets.EditBox, "Dash length of the cross, degrees")]
	float m_fDash;

	protected vector m_vImpact;
	protected bool m_bImpact;
	protected IEntity m_TraceOwner;
	protected static const int OBJECT_STEPS = 4;		// most steps in one trace
	protected static const float OBJECT_TIME = 0.2;	// s, longest: the path bends less than 5 cm in it
	protected ref TraceParam m_Trace;

	//------------------------------------------------------------------------------------------------
	//! Last computed impact point (world) and whether there was one, for tests
	bool GetImpact(out vector impact)
	{
		impact = m_vImpact;
		return m_bImpact;
	}

	//! World direction of the gun line
	vector GunDir(IEntity owner)
	{
		float az = m_vGunLine[0] * Math.DEG2RAD;
		float el = m_vGunLine[1] * Math.DEG2RAD;
		float ce = Math.Cos(el);
		return owner.VectorToParent(Vector(Math.Sin(az) * ce, Math.Sin(el), Math.Cos(az) * ce));
	}

	//------------------------------------------------------------------------------------------------
	//! Flies a round from the muzzle; true with the impact point when it meets the ground or an object in time,
	//! otherwise false with the point on its path at m_fFreeRange (or its last point)
	bool Solve(IEntity owner, vector velocity, out vector point)
	{
		BaseWorld world = owner.GetWorld();
		vector p = owner.CoordToParent(m_vMuzzle);
		vector start = p;
		vector v = velocity * m_fInherit + GunDir(owner) * m_fMuzzleSpeed;
		vector g = Vector(0, -m_fGravity, 0);
		float dt = Math.Max(m_fStep, 0.005);
		bool freeSet;
		point = p;
		vector from = p;	// where the last look for objects ended
		int steps;
		int most = Math.ClampInt(Math.Floor(OBJECT_TIME / dt), 1, OBJECT_STEPS);
		for (float t = 0; t < m_fMaxTime; t += dt)
		{
			vector a = g - v * (m_fDrag * v.Length());
			vector vn = v + a * dt;
			vector pn = p + (v + vn) * (0.5 * dt);
			v = vn;
			float travelled = vector.Distance(pn, start);
			// the ground is checked at every step; objects on the way (trees, buildings, vehicles) by one trace for
			// several steps, over which the path is as good as straight, and before the ground counts
			bool below = pn[1] < world.GetSurfaceY(pn[0], pn[2]);
			steps++;
			if (below || steps >= most || travelled > m_fMaxRange || t + dt >= m_fMaxTime)
			{
				float hit;
				if (below && from != p)
				{
					hit = Trace(world, owner, from, p);
					if (hit < 1)
					{
						point = from + (p - from) * hit;
						return true;
					}
					from = p;
				}
				hit = Trace(world, owner, from, pn);
				if (hit < 1)
				{
					point = from + (pn - from) * hit;
					return true;
				}
				from = pn;
				steps = 0;
			}
			if (!freeSet && travelled >= m_fFreeRange)
			{
				point = pn;
				freeSet = true;
			}
			p = pn;
			if (travelled > m_fMaxRange)
				break;
		}
		if (!freeSet)
			point = p;
		return false;
	}

	//! Fraction of the segment a-b before it hits something other than the aircraft (1: nothing)
	protected float Trace(BaseWorld world, IEntity owner, vector a, vector b)
	{
		// objects (other aircraft, buildings, trees) and water; the terrain by its height below
		float ga = world.GetSurfaceY(a[0], a[2]);
		float gb = world.GetSurfaceY(b[0], b[2]);
		if (!m_Trace)
		{
			m_Trace = new TraceParam();
			m_Trace.Flags = TraceFlags.WORLD | TraceFlags.ENTS | TraceFlags.OCEAN;
			m_Trace.LayerMask = EPhysicsLayerPresets.Projectile;
		}
		TraceParam tp = m_Trace;	// one for all the steps of the path
		tp.Start = a;
		tp.End = b;
		tp.TraceEnt = null;
		m_TraceOwner = owner;
		float f = world.TraceMove(tp, NotOwnAircraft);
		if (f < 1)
			return f;
		if (b[1] < gb)
		{
			// under the terrain at the step's end: where the segment crosses it
			float da = a[1] - ga;
			float db = b[1] - gb;
			if (da - db > 0.0001)
				return Math.Clamp(da / (da - db), 0, 1);
			return 0;
		}
		return 1;
	}

	protected bool NotOwnAircraft(notnull IEntity e, vector start = "0 0 0", vector dir = "0 0 0")
	{
		return e.GetRootParent() != m_TraceOwner;
	}

	//------------------------------------------------------------------------------------------------
	override void Draw(R3D_HUDDraw d)
	{
		m_bImpact = Solve(d.m_Owner, d.m_Data.GetVelocity(), m_vImpact);
		float range = -1;
		if (m_bImpact)
			range = vector.Distance(d.m_Owner.CoordToParent(m_vMuzzle), m_vImpact);
		d.m_Data.SetAimRange(range);

		vector c;
		if (!d.Proj((m_vImpact - d.m_vCamPos).Normalized(), c))
			return;

		// centre dot and a cross of short dashes round it
		d.Circle(c, 0.05, 6);
		float g = m_fGap;
		float k = m_fDash;
		d.Seg(d.Off(c, -g, 0), d.Off(c, -g - k, 0));
		d.Seg(d.Off(c, -g - k * 1.6, 0), d.Off(c, -g - k * 2.6, 0));
		d.Seg(d.Off(c, g, 0), d.Off(c, g + k, 0));
		d.Seg(d.Off(c, g + k * 1.6, 0), d.Off(c, g + k * 2.6, 0));
		d.Seg(d.Off(c, 0, g), d.Off(c, 0, g + k));
		d.Seg(d.Off(c, 0, -g), d.Off(c, 0, -g - k));

		if (range < 0)
			return;
		// range arc from the top, clockwise, as long as the range is (full sweep at m_fArcRange), with an end tick
		float sweep = Math.Clamp(range / Math.Max(m_fArcRange, 1), 0, 1) * m_fArcSweep;
		int n = Math.Max(2, Math.Ceil(sweep / 10));
		array<vector> arc = {};
		for (int i = 0; i <= n; i++)
		{
			float a = sweep * i / n * Math.DEG2RAD;
			arc.Insert(d.Off(c, Math.Sin(a) * m_fRadius, Math.Cos(a) * m_fRadius));
		}
		d.Line(arc);
		float e = sweep * Math.DEG2RAD;
		d.Seg(d.Off(c, Math.Sin(e) * m_fRadius, Math.Cos(e) * m_fRadius), d.Off(c, Math.Sin(e) * (m_fRadius - 0.3), Math.Cos(e) * (m_fRadius - 0.3)));
	}
}

//------------------------------------------------------------------------------------------------
//! Acceleration caret: a short line fixed to the glass with a tick at its middle and a small triangle on it,
//! right of the tick when the aircraft speeds up along its nose, left when it slows down
[BaseContainerProps(), BaseContainerCustomStringTitleField("Acceleration caret")]
class R3D_HUDAccelCaret : R3D_HUDSymbol
{
	[Attribute("-6.8 4.7 0", UIWidgets.Coords, "Left end of the line on the glass: degrees right of and above the boresight")]
	vector m_vPos;

	[Attribute("2.3", UIWidgets.EditBox, "Line length, degrees")]
	float m_fLength;

	[Attribute("5", UIWidgets.EditBox, "Acceleration at either end, m/s2")]
	float m_fFullScale;

	[Attribute("0.3", UIWidgets.EditBox, "Triangle size, degrees")]
	float m_fSize;

	override void Draw(R3D_HUDDraw d)
	{
		bool ok;
		float acc = d.m_Data.FieldValue("ACC", ok);
		vector a = d.Off(d.m_vBore, m_vPos[0], m_vPos[1]);
		float h = m_fLength * 0.5;
		// a raised step at the left end, then the line
		array<vector> line = {d.Off(a, 0, m_fSize * 0.8), d.Off(a, m_fLength * 0.15, m_fSize * 0.8), d.Off(a, m_fLength * 0.22, 0), d.Off(a, m_fLength, 0)};
		d.Line(line);
		vector mid = d.Off(a, h + m_fLength * 0.11, 0);
		d.Seg(mid, d.Off(mid, 0, -m_fSize * 0.6));
		vector tip = d.Off(mid, Math.Clamp(acc / Math.Max(m_fFullScale, 0.1), -1, 1) * (h - m_fLength * 0.11), 0.03);
		array<vector> tri = {tip, d.Off(tip, m_fSize * 0.55, m_fSize), d.Off(tip, -m_fSize * 0.55, m_fSize)};
		d.Line(tri, true);
	}
}

//------------------------------------------------------------------------------------------------
//! Climb arc: an arc right of a centre, climb rates in m/s along it (level at its middle, climbs above), a
//! caret at the present rate and the rate boxed beside it
[BaseContainerProps(), BaseContainerCustomStringTitleField("Climb arc")]
class R3D_HUDClimbArc : R3D_HUDSymbol
{
	[Attribute("4.3 2.5 0", UIWidgets.Coords, "Centre of the arc: degrees right of and above the boresight")]
	vector m_vCentre;

	[Attribute("2.7", UIWidgets.EditBox, "Arc radius, degrees")]
	float m_fRadius;

	[Attribute("30", UIWidgets.EditBox, "Climb rate at either end of the arc, m/s")]
	float m_fRange;

	[Attribute("55", UIWidgets.EditBox, "Arc half sweep from level, degrees of angle")]
	float m_fSweep;

	[Attribute("5", UIWidgets.EditBox, "Rate between ticks, m/s")]
	float m_fTickStep;

	[Attribute("8.6 2.4 0", UIWidgets.Coords, "Centre of the boxed readout: degrees right of and above the boresight")]
	vector m_vBox;

	[Attribute("0.9", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	[Attribute("1", UIWidgets.EditBox, "Scale of the symbol's own marks (ticks, carets, bars, box margins)")]
	float m_fSize;

	protected vector At(R3D_HUDDraw d, vector c, float rate, float r)
	{
		float a = Math.Clamp(rate / Math.Max(m_fRange, 0.1), -1, 1) * m_fSweep * Math.DEG2RAD;
		return d.Off(c, Math.Cos(a) * r, Math.Sin(a) * r);
	}

	override void Draw(R3D_HUDDraw d)
	{
		vector c = d.Off(d.m_vBore, m_vCentre[0], m_vCentre[1]);
		int n = Math.Max(8, Math.Ceil(m_fSweep / 6));
		array<vector> arc = {};
		for (int i = -n; i <= n; i++)
			arc.Insert(At(d, c, m_fRange * i / n, m_fRadius));
		d.Line(arc);
		int ticks = Math.Floor(m_fRange / Math.Max(m_fTickStep, 0.1));
		for (int k = -ticks; k <= ticks; k++)
		{
			float len = 0.25 * m_fSize;
			if (k == 0)
				len = 0.5 * m_fSize;
			else if (k % 2 == 0)
				len = 0.35 * m_fSize;
			float rate = k * m_fTickStep;
			d.Seg(At(d, c, rate, m_fRadius), At(d, c, rate, m_fRadius - len));
		}

		bool ok;
		float vs = d.m_Data.FieldValue("VSMS", ok);
		// caret outside the arc pointing in at the present rate
		float a = Math.Clamp(vs / Math.Max(m_fRange, 0.1), -1, 1) * m_fSweep * Math.DEG2RAD;
		vector tip = At(d, c, vs, m_fRadius + 0.08 * m_fSize);
		vector outward = d.Off(vector.Zero, Math.Cos(a) * 0.55 * m_fSize, Math.Sin(a) * 0.55 * m_fSize);
		vector side = d.Off(vector.Zero, -Math.Sin(a) * 0.25 * m_fSize, Math.Cos(a) * 0.25 * m_fSize);
		array<vector> caret = {tip + outward + side, tip, tip + outward - side, tip + outward + side};
		d.Line(caret);

		// the rate in a box with cut corners
		vector b = d.Off(d.m_vBore, m_vBox[0], m_vBox[1]);
		int shown = Math.Round(vs);
		string s = shown.ToString();
		float hw = Math.Max(3, s.Length()) * m_fTextSize * 0.3 + 0.35 * m_fSize;
		float hh = m_fTextSize * 0.75;
		float cut = hh * 0.6;
		array<vector> box = {d.Off(b, -hw + cut, hh), d.Off(b, hw - cut, hh), d.Off(b, hw, hh - cut), d.Off(b, hw, -hh + cut), d.Off(b, hw - cut, -hh), d.Off(b, -hw + cut, -hh), d.Off(b, -hw, -hh + cut), d.Off(b, -hw, hh - cut)};
		d.Line(box, true);
		d.Text(s, b, m_fTextSize);
	}
}

//------------------------------------------------------------------------------------------------
//! Pitch scale on a spine: pitch compressed onto a vertical spine fixed to the glass, labelled every
//! m_fLabelStep degrees on its left; the horizon a dashed line from the spine, and rungs (two short bars with a notch,
//! pointing to the horizon) at the labelled angles. The horizon and the rungs turn with the bank about the spine.
[BaseContainerProps(), BaseContainerCustomStringTitleField("Pitch spine")]
class R3D_HUDPitchSpine : R3D_HUDSymbol
{
	[Attribute("-2.4", UIWidgets.EditBox, "Spine, degrees right of the boresight")]
	float m_fSpineX;

	[Attribute("5.7", UIWidgets.EditBox, "Top of the spine, degrees above the boresight")]
	float m_fTop;

	[Attribute("-2.5", UIWidgets.EditBox, "Bottom of the spine, degrees above the boresight")]
	float m_fBottom;

	[Attribute("2.2", UIWidgets.EditBox, "Where the present pitch sits on the spine, degrees above the boresight")]
	float m_fDatum;

	[Attribute("0.215", UIWidgets.EditBox, "Degrees of glass per degree of pitch")]
	float m_fScale;

	[Attribute("10", UIWidgets.EditBox, "Degrees of pitch between labels and rungs")]
	float m_fLabelStep;

	[Attribute("6", UIWidgets.EditBox, "Length of the dashed horizon from the spine, degrees")]
	float m_fHorizon;

	[Attribute("0.9", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	[Attribute("1", UIWidgets.EditBox, "Scale of the symbol's own marks (ticks, carets, bars, box margins)")]
	float m_fSize;


	//! Glass point (degrees) dx along and dy across a line through (x0, y0) turned with the bank: positive roll (right
	//! wing down) raises the line toward the glass's right, as the real horizon does
	protected vector Rot(R3D_HUDDraw d, float x0, float y0, float dx, float dy, float roll)
	{
		float r = roll * Math.DEG2RAD;
		float c = Math.Cos(r);
		float s = Math.Sin(r);
		return d.Off(d.m_vBore, x0 + dx * c - dy * s, y0 + dx * s + dy * c);
	}

	override void Draw(R3D_HUDDraw d)
	{
		bool ok;
		float pitch = d.m_Data.FieldValue("PITCH", ok);
		float roll = d.m_Data.FieldValue("ROLL", ok);
		d.Seg(d.Off(d.m_vBore, m_fSpineX, m_fTop), d.Off(d.m_vBore, m_fSpineX, m_fBottom));
		float span = (m_fTop - m_fBottom) / Math.Max(m_fScale, 0.01);
		float first = Math.Ceil((pitch - span) / 5) * 5;
		for (float p = first; p <= pitch + span; p += 5)
		{
			float y = m_fDatum + (p - pitch) * m_fScale;
			if (y > m_fTop || y < m_fBottom)
				continue;
			int pi = Math.Round(p);
			int labelStep = Math.Max(Math.Round(m_fLabelStep), 1);
			bool major = pi % labelStep == 0;
			// spine tick and label
			float tick = 0.2 * m_fSize;
			if (major)
				tick = 0.35 * m_fSize;
			d.Seg(d.Off(d.m_vBore, m_fSpineX, y), d.Off(d.m_vBore, m_fSpineX - tick, y));
			if (!major)
				continue;
			d.Text(pi.ToString(), d.Off(d.m_vBore, m_fSpineX - tick - 0.25 * m_fSize, y), m_fTextSize, 2);
			if (pi == 0)
			{
				// dashed horizon
				float dz = Math.Max(m_fSize, 0.05);
				for (float x = 0.4 * dz; x < m_fHorizon; x += 0.65 * dz)
					d.Seg(Rot(d, m_fSpineX, y, x, 0, roll), Rot(d, m_fSpineX, y, Math.Min(x + 0.4 * dz, m_fHorizon), 0, roll));
				continue;
			}
			// rung: two bars with a notch toward the horizon
			float z = m_fSize;
			float notch = -0.3 * z;
			if (pi < 0)
				notch = 0.3 * z;
			for (int b = 0; b < 2; b++)
			{
				float x0 = (0.6 + b * 2.9) * z;
				array<vector> bar = {Rot(d, m_fSpineX, y, x0, 0, roll), Rot(d, m_fSpineX, y, x0 + 0.9 * z, 0, roll), Rot(d, m_fSpineX, y, x0 + 1.15 * z, notch, roll),
					Rot(d, m_fSpineX, y, x0 + 1.4 * z, 0, roll), Rot(d, m_fSpineX, y, x0 + 2.2 * z, 0, roll)};
				d.Line(bar);
			}
		}
	}
}

//------------------------------------------------------------------------------------------------
//! Vertical scale fixed to the glass (such as a range scale): numbered ticks on the left of a line, a hollow arrow on its
//! right pointing at the present value of a flight data field; nothing while the field has no value
[BaseContainerProps(), BaseContainerCustomStringTitleField("m_sField")]
class R3D_HUDVerticalScale : R3D_HUDSymbol
{
	[Attribute("AIMRNG_KM", UIWidgets.EditBox, "Flight data field")]
	string m_sField;

	[Attribute("0", UIWidgets.EditBox, "Value at the bottom")]
	float m_fMin;

	[Attribute("8", UIWidgets.EditBox, "Value at the top")]
	float m_fMax;

	[Attribute("-4.8 -8.2 0", UIWidgets.Coords, "Bottom of the line: degrees right of and above the boresight")]
	vector m_vBottom;

	[Attribute("7.3", UIWidgets.EditBox, "Line length, degrees")]
	float m_fLength;

	[Attribute("1", UIWidgets.EditBox, "Value between ticks")]
	float m_fTickStep;

	[Attribute("2", UIWidgets.EditBox, "Value between labels")]
	float m_fLabelStep;

	[Attribute("0.8", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	[Attribute("1", UIWidgets.CheckBox, "Draw the scale while the field has no value (the arrow only then hidden)")]
	bool m_bAlways;

	[Attribute("1", UIWidgets.EditBox, "Scale of the symbol's own marks (ticks, carets, bars, box margins)")]
	float m_fSize;

	override void Draw(R3D_HUDDraw d)
	{
		bool ok;
		float v = d.m_Data.FieldValue(m_sField, ok);
		if (!ok && !m_bAlways)
			return;
		float range = m_fMax - m_fMin;
		if (range <= 0)
			return;
		vector b = d.Off(d.m_vBore, m_vBottom[0], m_vBottom[1]);
		d.Seg(b, d.Off(b, 0, m_fLength));
		float step = Math.Max(m_fTickStep, range / 100);
		for (float x = m_fMin; x <= m_fMax + step * 0.01; x += step)
		{
			float y = (x - m_fMin) / range * m_fLength;
			d.Seg(d.Off(b, 0, y), d.Off(b, -0.3 * m_fSize, y));
			float lab = Math.Mod(x - m_fMin, Math.Max(m_fLabelStep, step));
			if (lab < step * 0.01 || Math.Max(m_fLabelStep, step) - lab < step * 0.01)
			{
				int shown = Math.Round(x);
				d.Text(shown.ToString(), d.Off(b, -0.55 * m_fSize, y), m_fTextSize, 2);
			}
		}
		if (!ok)
			return;
		float py = Math.Clamp((v - m_fMin) / range, 0, 1) * m_fLength;
		float z = m_fSize;
		vector tip = d.Off(b, 0.15 * z, py);
		// hollow arrow pointing left at the line
		array<vector> arrow = {tip, d.Off(tip, 0.4 * z, 0.35 * z), d.Off(tip, 0.4 * z, 0.15 * z), d.Off(tip, 0.9 * z, 0.15 * z), d.Off(tip, 0.9 * z, -0.15 * z), d.Off(tip, 0.4 * z, -0.15 * z), d.Off(tip, 0.4 * z, -0.35 * z)};
		d.Line(arrow, true);
	}
}

//------------------------------------------------------------------------------------------------
//! Altitude in metres: radar altitude with a suffix (Cyrillic Р) while it is below m_fRadarBelow, barometric
//! altitude above
[BaseContainerProps(), BaseContainerCustomStringTitleField("Altitude (m)")]
class R3D_HUDAltitudeM : R3D_HUDSymbol
{
	[Attribute("8.2 5.9 0", UIWidgets.Coords, "Position on the glass: degrees right of and above the boresight")]
	vector m_vPos;

	[Attribute("1500", UIWidgets.EditBox, "Radar altitude is shown below this height above the ground, metres (0: never)")]
	float m_fRadarBelow;

	[Attribute("Р", UIWidgets.EditBox, "Suffix of the radar altitude")]
	string m_sRadarSuffix;

	[Attribute("1", UIWidgets.ComboBox, "Alignment on the position", "", ParamEnumArray.FromEnum(R3D_EHUDAlign))]
	int m_iAlign;

	[Attribute("1.1", UIWidgets.EditBox, "Text height, degrees")]
	float m_fTextSize;

	override void Draw(R3D_HUDDraw d)
	{
		bool ok;
		float ra = d.m_Data.FieldValue("RALTM", ok);
		string s;
		if (ok && ra < m_fRadarBelow)
		{
			int r = Math.Round(Math.Max(ra, 0));
			s = r.ToString() + m_sRadarSuffix;
		}
		else
		{
			int a = Math.Round(d.m_Data.FieldValue("ALTM", ok));
			s = a.ToString();
		}
		d.Text(s, d.Off(d.m_vBore, m_vPos[0], m_vPos[1]), m_fTextSize, m_iAlign);
	}
}
